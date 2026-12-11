// SPDX-License-Identifier: GPL-2.0+
/*
 * Shield: user button, recovery boot and eMMC write protection.
 *
 * last_stage_init runs once per boot after the env is loaded and before
 * main_loop, so before any env text (bootcmd, preboot) runs. See
 * shield-ubuntu docs/decisions/0005-recovery-partition.md and
 * docs/work/uboot-user-button/plan.md (D-1..D-7).
 *
 * Recovery FIT contract (README-shield.md): a raw FIT at offset 0 of
 * CONFIG_SHIELD_RECOVERY_PART with the images embedded, read to 0x50000000.
 */
#include <common.h>
#include <blk.h>
#include <button.h>
#include <command.h>
#include <env.h>
#include <errno.h>
#include <image.h>
#include <init.h>
#include <led.h>
#include <log.h>
#include <malloc.h>
#include <mapmem.h>
#include <mmc.h>
#include <part.h>
#include <asm/io.h>
#include <asm/arch/sys_proto.h>
#include <linux/delay.h>
#include <linux/libfdt.h>
#include <linux/kernel.h>
#include <memalign.h>
#include "shield_recovery.h"

#define SHIELD_MMC_DEV		2
#define SHIELD_RECOVERY_ADDR	0x50000000UL
#define SHIELD_RECOVERY_MAX	(96UL << 20)
#define SHIELD_RECOVERY_FLAG	"shield_recovery_once"
#define SHIELD_MAXPARTS		32

/* ---- eMMC ---- */

static struct mmc *shield_mmc(void)
{
	struct mmc *mmc = find_mmc_device(SHIELD_MMC_DEV);

	if (!mmc || mmc_init(mmc))
		return NULL;
	return mmc;
}

static int shield_select_user_area(void)
{
	return blk_select_hwpart_devnum(UCLASS_MMC, SHIELD_MMC_DEV, 0);
}

static int shield_boot0_wp_active(struct mmc *mmc)
{
	ALLOC_CACHE_ALIGN_BUFFER(u8, ext_csd, MMC_MAX_BLOCK_LEN);

	if (!mmc || mmc_send_ext_csd(mmc, ext_csd))
		return 0;
	return (ext_csd[EXT_CSD_BOOT_WP_STATUS] & 3) == 1;
}

/* The GPT's partitions, for the range (names are copied: info is reused). */
static int shield_read_parts(struct blk_desc *bd, struct shield_part *parts,
			     char names[][PART_NAME_LEN + 1])
{
	struct disk_partition info;
	int i, n = 0;

	for (i = 1; i <= SHIELD_MAXPARTS && n < SHIELD_MAXPARTS; i++) {
		if (part_get_info(bd, i, &info))
			continue;
		strlcpy(names[n], (char *)info.name, PART_NAME_LEN + 1);
		parts[n].name = names[n];
		parts[n].start = info.start;
		parts[n].size = info.size;
		n++;
	}
	return n;
}

/*
 * Set the protection (D-5). Every failure is printed and the boot goes on.
 * Returns nothing: the boot never stops here.
 */
static void shield_apply_wp(struct mmc *mmc)
{
	ALLOC_CACHE_ALIGN_BUFFER(u8, ext_csd, MMC_MAX_BLOCK_LEN);
	struct shield_part parts[SHIELD_MAXPARTS];
	char names[SHIELD_MAXPARTS][PART_NAME_LEN + 1];
	u64 g, end = 0, groups = 0, newly = 0;
	int boot0_new = 0, cfg_new = 0, failed = 0, nparts, rc;
	struct blk_desc *bd;
	u8 v;

	if (!mmc) {
		puts("Shield: write protection failed: no eMMC\n");
		return;
	}
	if (mmc_send_ext_csd(mmc, ext_csd)) {
		puts("Shield: write protection failed: cannot read EXT_CSD\n");
		return;
	}

	/* boot0 (BOOT_WP 0x81: power-on, boot0 only; boot1 keeps the env) */
	if ((ext_csd[EXT_CSD_BOOT_WP_STATUS] & 3) != 1) {
		v = (ext_csd[EXT_CSD_BOOT_WP] & EXT_CSD_BOOT_WP_B_PERM_WP_DIS) |
		    EXT_CSD_BOOT_WP_B_SEC_WP_SEL | EXT_CSD_BOOT_WP_B_PWR_WP_EN;
		if (mmc_switch(mmc, EXT_CSD_CMD_SET_NORMAL, EXT_CSD_BOOT_WP, v) ||
		    mmc_send_ext_csd(mmc, ext_csd) ||
		    (ext_csd[EXT_CSD_BOOT_WP_STATUS] & 3) != 1) {
			puts("Shield: write protection failed: boot0\n");
			failed = 1;
		} else {
			boot0_new = 1;
		}
	}

	/* user area from LBA 0 through the last SHIELD_WP_PARTS partition */
	if (shield_select_user_area()) {
		puts("Shield: write protection failed: cannot select the user area\n");
		failed = 1;
	} else if (mmc_wp_group_sectors(mmc, &g)) {
		puts("Shield: write protection failed: write-protect group size\n");
		failed = 1;
	} else {
		bd = mmc_get_blk_desc(mmc);
		nparts = shield_read_parts(bd, parts, names);
		rc = shield_wp_range(parts, nparts, CONFIG_SHIELD_WP_PARTS, g, &end);
		if (rc == SHIELD_RANGE_NO_NAME || rc == SHIELD_RANGE_BAD) {
			printf("Shield: write protection failed: partitions \"%s\" not all in the GPT\n",
			       CONFIG_SHIELD_WP_PARTS);
			failed = 1;
		} else {
			if (rc == SHIELD_RANGE_OVERLAP)
				printf("Shield: warning: a partition starts inside the last protected group, range rounded down to LBA %llu\n",
				       (unsigned long long)end);
			rc = end ? mmc_user_pwr_wp(mmc, end, &groups, &newly) : -EINVAL;
			if (rc) {
				printf("Shield: write protection failed: user area (%d)\n", rc);
				failed = 1;
			}
		}
	}

	/* PWR_BOOT_CONFIG_PROT, keeping the other bits; last (freezes boot config) */
	if (mmc_send_ext_csd(mmc, ext_csd)) {
		puts("Shield: write protection failed: cannot read EXT_CSD\n");
		failed = 1;
	} else if (!(ext_csd[EXT_CSD_BOOT_CONFIG_PROT] & EXT_CSD_BOOT_CONFIG_PROT_PWR)) {
		v = ext_csd[EXT_CSD_BOOT_CONFIG_PROT] | EXT_CSD_BOOT_CONFIG_PROT_PWR;
		if (mmc_switch(mmc, EXT_CSD_CMD_SET_NORMAL, EXT_CSD_BOOT_CONFIG_PROT, v) ||
		    mmc_send_ext_csd(mmc, ext_csd) ||
		    !(ext_csd[EXT_CSD_BOOT_CONFIG_PROT] & EXT_CSD_BOOT_CONFIG_PROT_PWR)) {
			puts("Shield: write protection failed: boot config\n");
			failed = 1;
		} else {
			cfg_new = 1;
		}
	}

	if (failed)
		return;
	if (boot0_new || cfg_new || newly)
		printf("Shield: write protection set (boot0, user 0-%llu in %llu groups, boot config)\n",
		       (unsigned long long)(end - 1), (unsigned long long)groups);
	else
		printf("Shield: write protection already active (boot0, user 0-%llu in %llu groups)\n",
		       (unsigned long long)(end - 1), (unsigned long long)groups);
}

/* ---- button and LEDs ---- */

static int shield_button_held(void)
{
	struct udevice *dev;
	int ret;

	ret = button_get_by_label("user_button", &dev);
	if (!ret)
		ret = button_get_state(dev);
	if (ret < 0) {
		printf("Shield: user button unreadable (%d)\n", ret);
		return 0;
	}
	return ret == BUTTON_ON;
}

/* Pad of each LED, to read the level back from the GPIO bank's PSR. */
static const struct {
	const char *label;
	int bank, bit, active_low;
} shield_led_pad[] = {
	{ "status",		1, 12, 1 },
	{ "shield-user",	4, 30, 0 },
	{ "shield-wan",		5,  0, 0 },
	{ "shield-wifi",	4, 31, 0 },
	{ "shield-eth",		1,  1, 0 },
	{ "shield-battery",	4, 22, 0 },
	{ "shield-system",	5,  3, 1 },
};

/* GPIOn base 0x30200000 + (n - 1) * 0x10000; PSR at +0x08 is the pad level */
static int shield_led_pad_level(const char *label, int *want_on_level)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(shield_led_pad); i++) {
		if (strcmp(label, shield_led_pad[i].label))
			continue;
		*want_on_level = !shield_led_pad[i].active_low;
		return (readl(0x30200000UL +
			      (shield_led_pad[i].bank - 1) * 0x10000UL + 0x08) >>
			shield_led_pad[i].bit) & 1;
	}
	return -1;
}

/* Walk SHIELD_HOLD_LEDS; on: set each on and check; off: set each off. */
static int shield_hold_leds(int on, int *total)
{
	const char *p = CONFIG_SHIELD_HOLD_LEDS;
	int ok = 0;

	*total = 0;
	while (*p) {
		char label[32];
		struct udevice *dev;
		unsigned int n = 0;
		int ret, lvl, want;

		while (*p == ' ')
			p++;
		if (!*p)
			break;
		while (*p && *p != ' ' && n < sizeof(label) - 1)
			label[n++] = *p++;
		label[n] = '\0';
		while (*p && *p != ' ')
			p++;
		(*total)++;

		ret = led_get_by_label(label, &dev);
		if (!ret)
			ret = led_set_state(dev, on ? LEDST_ON : LEDST_OFF);
		if (ret) {
			if (on)
				printf("Shield: hold LED %s failed (%d)\n", label, ret);
			continue;
		}
		if (on) {
			lvl = shield_led_pad_level(label, &want);
			if (lvl >= 0 && lvl != want) {
				printf("Shield: hold LED %s failed (pad reads %d)\n",
				       label, lvl);
				continue;
			}
		}
		ok++;
	}
	return ok;
}

static void shield_hold_leds_off(void)
{
	struct udevice *dev;
	int total;

	shield_hold_leds(0, &total);
	/* status goes back to its DT default (on) */
	if (!led_get_by_label("status", &dev))
		led_set_state(dev, LEDST_ON);
	puts("Shield: hold LEDs off\n");
}

/* ---- recovery boot (D-4) ---- */

static const char * const shield_scrub[] = {
	"verify", "bootargs", "fdt_high", "initrd_high", "bootm_low",
	"bootm_size", "bootm_mapsize", "silent_linux", "skip_board_fixup",
};

/* Returns only when the image is missing or bootm returned. */
static void shield_boot_recovery(const char *how)
{
	const char *part = CONFIG_SHIELD_RECOVERY_PART;
	struct disk_partition info;
	struct blk_desc *bd;
	struct mmc *mmc;
	void *buf = map_sysmem(SHIELD_RECOVERY_ADDR, 0);
	char *old[ARRAY_SIZE(shield_scrub)] = { };
	char bootargs[80];
	unsigned long size, cnt;
	unsigned int i;
	int ret;

	mmc = shield_mmc();
	if (!mmc || shield_select_user_area())
		goto none;
	bd = mmc_get_blk_desc(mmc);
	if (part_get_info_by_name(bd, part, &info) < 0)
		goto none;
	if (blk_dread(bd, info.start, 1, buf) != 1)
		goto none;
	if (fdt_magic(buf) != FDT_MAGIC)
		goto none;
	size = fdt_totalsize(buf);
	if (size < 64 || size > SHIELD_RECOVERY_MAX ||
	    size > (unsigned long)info.size * info.blksz)
		goto none;
	cnt = DIV_ROUND_UP(size, info.blksz);
	if (blk_dread(bd, info.start, cnt, buf) != cnt)
		goto none;
	if (fdt_check_header(buf) || fit_check_format(buf, size))
		goto none;

	printf("Shield: booting recovery from %s\n", part);

	/* RAM only, never saved; restored if bootm returns */
	for (i = 0; i < ARRAY_SIZE(shield_scrub); i++) {
		const char *v = env_get(shield_scrub[i]);

		old[i] = v ? strdup(v) : NULL;
	}
	snprintf(bootargs, sizeof(bootargs),
		 "console=ttymxc1,115200 shield.recovery=%s", how);
	for (i = 0; i < ARRAY_SIZE(shield_scrub); i++)
		env_set(shield_scrub[i], NULL);
	env_set("verify", "y");
	env_set("bootargs", bootargs);

	ret = run_command("bootm 0x50000000", 0);
	(void)ret;

	for (i = 0; i < ARRAY_SIZE(shield_scrub); i++) {
		env_set(shield_scrub[i], old[i]);
		free(old[i]);
	}
	puts("Shield: recovery boot failed, booting normally\n");
	return;
none:
	printf("Shield: no recovery image in %s\n", part);
}

/* ---- last_stage_init ---- */

int last_stage_init(void)
{
	struct shield_choice c;
	struct mmc *mmc = NULL;
	int button, flag, wp_active = 0, leds_on = 0, total;

	if (is_usb_boot()) {
		puts("Shield: USB boot, recovery and write protection skipped\n");
		mmc = shield_mmc();
		if (shield_boot0_wp_active(mmc))
			puts("Shield: USB boot with write protection active\n");
		return 0;
	}

	mmc = shield_mmc();
	wp_active = shield_boot0_wp_active(mmc);

	button = shield_button_held();
	if (button) {
		int ok;

		puts("Shield: user button held\n");
		ok = shield_hold_leds(1, &total);
		printf("Shield: hold LEDs on (%d/%d)\n", ok, total);
		leds_on = 1;
	} else {
		puts("Shield: user button not held\n");
	}

	flag = env_get_yesno(SHIELD_RECOVERY_FLAG) > 0;
	c = shield_boot_choice(button, flag, wp_active, 1);
	if (c.clear_flag) {
		int save_ok;

		env_set(SHIELD_RECOVERY_FLAG, NULL);
		save_ok = !env_save();
		if (!save_ok)
			c = shield_boot_choice(button, flag, wp_active, 0);
	}

	if (c.why == SHIELD_WHY_WP_ACTIVE)
		puts("Shield: protection still active after reset, booting normally\n");
	else if (c.why == SHIELD_WHY_SAVE_FAILED)
		puts("Shield: cannot clear recovery flag, booting normally\n");

	if (c.action == SHIELD_ACT_RECOVERY) {
		shield_boot_recovery(button ? "button" : "menu");
		/* back here: nothing booted */
	}
	if (leds_on)
		shield_hold_leds_off();

	shield_apply_wp(mmc);
	return 0;
}

/* ---- console entry (D-6) ---- */

static int do_shieldrecovery(struct cmd_tbl *cmdtp, int flag, int argc,
			     char *const argv[])
{
	env_set(SHIELD_RECOVERY_FLAG, "1");
	if (env_save()) {
		env_set(SHIELD_RECOVERY_FLAG, NULL);
		puts("Shield: cannot save the recovery flag\n");
		return CMD_RET_FAILURE;
	}
	puts("Shield: reset for recovery\n");
	return do_reset(cmdtp, flag, argc, argv);
}

U_BOOT_CMD(shieldrecovery, 1, 0, do_shieldrecovery,
	   "reset into the recovery image",
	   "- save shield_recovery_once=1 and reset; the next boot starts recovery");
