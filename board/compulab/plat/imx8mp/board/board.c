// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2019 NXP
 */

#include <common.h>
#include <env.h>
#include <errno.h>
#include <init.h>
#include <miiphy.h>
#include <netdev.h>
#include <linux/delay.h>
#include <asm/global_data.h>
#include <asm/io.h>
#include <asm/mach-imx/iomux-v3.h>
#include <asm-generic/gpio.h>
#include <asm/arch/imx8mp_pins.h>
#include <asm/arch/clock.h>
#include <asm/arch/sys_proto.h>
#include <asm/mach-imx/gpio.h>
#include <asm/mach-imx/mxc_i2c.h>
#include <spl.h>
#include <led.h>
#include <pwm.h>
#include <asm/mach-imx/dma.h>
#include <power/pmic.h>
#include "common/tcpc.h"
#include "common/fdt.h"
#include <usb.h>
#include <dwc3-uboot.h>
#include <imx_sip.h>
#include <linux/arm-smccc.h>
#include "ddr/ddr.h"
#include "common/eeprom.h"
#include "cmd.h"
#if defined(CONFIG_SHIELD_AB_SLOTS) && !defined(CONFIG_SPL_BUILD)
#include "boot_menu.h"
#include "partitions.h"
#endif
#ifdef CONFIG_SHIELD_MAC
#include <dm.h>
#include <i2c.h>
#include <net.h>
#include "shield_mac.h"
#endif
#ifdef CONFIG_SHIELD_MACHINE_ID
#include <blk.h>
#include <fs.h>
#include <fuse.h>
#include <mapmem.h>
#include <mmc.h>
#include <part.h>
#include <u-boot/sha256.h>
#include "shield_machine_id.h"
#endif

DECLARE_GLOBAL_DATA_PTR;

int board_phys_sdram_size(phys_size_t *size)
{
	size_t dramsize;
	if (!size)
		return -EINVAL;

	dramsize = lppdr4_get_ramsize();

	*size = ((1L << 20) * dramsize );

	return 0;
}


#ifdef CONFIG_OF_BOARD_SETUP
__weak int fdt_board_vendor_setup(void *blob) {
	return 0;
}

__weak void board_save_phyaddr(int phy_addr) {
	return;
}

__weak int fdt_set_soc_info(void *blob) {
	char tmp[128];
	u32 cpurev = get_cpu_rev();
	u32 max_freq = get_cpu_speed_grade_hz() / 1000000;

	int nodeoff = fdt_add_subnode(blob, 0, "soc.info");
	if(0 > nodeoff)
		return nodeoff;

	fdt_setprop(blob, nodeoff, "imx.type", tmp,
		    sprintf(tmp, "i.MX%s", get_imx_type((cpurev & 0x1FF000) >> 12)));
	fdt_setprop(blob, nodeoff, "imx.rev", tmp,
		    sprintf(tmp, "%d.%d", (cpurev & 0x000F0) >> 4, (cpurev & 0x0000F) >> 0));
	fdt_setprop(blob, nodeoff, "imx.freq", tmp,
		    sprintf(tmp, "%d",  max_freq));

	return 0;
}

extern char version_string[];
static  int fdt_set_som_info(void *blob) {
	char tmp[128];
	char dram_name[16];
	size_t dram_size = lppdr4_get_ramsize();
	unsigned int dram_id = lpddr4_get_mr();

	int nodeoff = fdt_add_subnode(blob, 0, "som.info");
	if(0 > nodeoff)
		return nodeoff;

	fdt_setprop(blob, nodeoff, "uboot.version", tmp,
			sprintf(tmp, "%s",  version_string));

	fdt_setprop(blob, nodeoff, "board.name", tmp,
			sprintf(tmp, "%s",  CONFIG_SYS_BOARD));

	fdt_setprop(blob, nodeoff, "dram.size", tmp,
		    sprintf(tmp, "%ld",  dram_size));

	fdt_setprop(blob, nodeoff, "dram.id", tmp,
		    sprintf(tmp, "0x%x",  dram_id));

	if (lppdr4_get_ram_name(dram_name) == 0) {
		fdt_setprop(blob, nodeoff, "dram.name", tmp,
			sprintf(tmp, "%s",  dram_name));
	}

	return 0;
}

int ft_board_setup(void *blob, struct bd_info *bd)
{

	fdt_set_env_addr(blob);
	fdt_set_sn(blob);
	fdt_set_soc_info(blob);
	fdt_set_som_info(blob);
	fdt_board_vendor_setup(blob);
	return 0;
}
#endif

static void setup_fec(void)
{
	struct iomuxc_gpr_base_regs *gpr =
		(struct iomuxc_gpr_base_regs *)IOMUXC_GPR_BASE_ADDR;

	/* Enable RGMII TX clk output */
	setbits_le32(&gpr->gpr[1], BIT(22));
}

static int setup_eqos(void)
{
	struct iomuxc_gpr_base_regs *gpr =
		(struct iomuxc_gpr_base_regs *)IOMUXC_GPR_BASE_ADDR;

	/* set INTF as RGMII, enable RGMII TXC clock */
	clrsetbits_le32(&gpr->gpr[1],
			IOMUXC_GPR_GPR1_GPR_ENET_QOS_INTF_SEL_MASK, BIT(16));
	setbits_le32(&gpr->gpr[1], BIT(19) | BIT(21));

	return set_clk_eqos(ENET_125MHZ);
}

#if defined(CONFIG_FEC_MXC) || defined(CONFIG_DWC_ETH_QOS)
static int mx8_rgmii_rework(struct phy_device *phydev);
int board_phy_config(struct phy_device *phydev)
{
	mx8_rgmii_rework(phydev);

	if (phydev->drv->config)
		phydev->drv->config(phydev);
	return 0;
}
#endif

#ifdef CONFIG_USB_DWC3

#define USB_PHY_CTRL0			0xF0040
#define USB_PHY_CTRL0_REF_SSP_EN	BIT(2)

#define USB_PHY_CTRL1			0xF0044
#define USB_PHY_CTRL1_RESET		BIT(0)
#define USB_PHY_CTRL1_COMMONONN		BIT(1)
#define USB_PHY_CTRL1_ATERESET		BIT(3)
#define USB_PHY_CTRL1_VDATSRCENB0	BIT(19)
#define USB_PHY_CTRL1_VDATDETENB0	BIT(20)

#define USB_PHY_CTRL2			0xF0048
#define USB_PHY_CTRL2_TXENABLEN0	BIT(8)

#define USB_PHY_CTRL6			0xF0058

#define HSIO_GPR_BASE                               (0x32F10000U)
#define HSIO_GPR_REG_0                              (HSIO_GPR_BASE)
#define HSIO_GPR_REG_0_USB_CLOCK_MODULE_EN_SHIFT    (1)
#define HSIO_GPR_REG_0_USB_CLOCK_MODULE_EN          (0x1U << HSIO_GPR_REG_0_USB_CLOCK_MODULE_EN_SHIFT)


static struct dwc3_device dwc3_device_data = {
#ifdef CONFIG_SPL_BUILD
	.maximum_speed = USB_SPEED_HIGH,
#else
	.maximum_speed = USB_SPEED_SUPER,
#endif
	.base = USB1_BASE_ADDR,
	.dr_mode = USB_DR_MODE_PERIPHERAL,
	.index = 0,
	.power_down_scale = 2,
};

int usb_gadget_handle_interrupts(int index)
{
	dwc3_uboot_handle_interrupt(index);
	return 0;
}

static void dwc3_nxp_usb_phy_init(struct dwc3_device *dwc3)
{
	u32 RegData;

	/* enable usb clock via hsio gpr */
	RegData = readl(HSIO_GPR_REG_0);
	RegData |= HSIO_GPR_REG_0_USB_CLOCK_MODULE_EN;
	writel(RegData, HSIO_GPR_REG_0);

	/* USB3.0 PHY signal fsel for 100M ref */
	RegData = readl(dwc3->base + USB_PHY_CTRL0);
	RegData = (RegData & 0xfffff81f) | (0x2a<<5);
	writel(RegData, dwc3->base + USB_PHY_CTRL0);

	RegData = readl(dwc3->base + USB_PHY_CTRL6);
	RegData &=~0x1;
	writel(RegData, dwc3->base + USB_PHY_CTRL6);

	RegData = readl(dwc3->base + USB_PHY_CTRL1);
	RegData &= ~(USB_PHY_CTRL1_VDATSRCENB0 | USB_PHY_CTRL1_VDATDETENB0 |
			USB_PHY_CTRL1_COMMONONN);
	RegData |= USB_PHY_CTRL1_RESET | USB_PHY_CTRL1_ATERESET;
	writel(RegData, dwc3->base + USB_PHY_CTRL1);

	RegData = readl(dwc3->base + USB_PHY_CTRL0);
	RegData |= USB_PHY_CTRL0_REF_SSP_EN;
	writel(RegData, dwc3->base + USB_PHY_CTRL0);

	RegData = readl(dwc3->base + USB_PHY_CTRL2);
	RegData |= USB_PHY_CTRL2_TXENABLEN0;
	writel(RegData, dwc3->base + USB_PHY_CTRL2);

	RegData = readl(dwc3->base + USB_PHY_CTRL1);
	RegData &= ~(USB_PHY_CTRL1_RESET | USB_PHY_CTRL1_ATERESET);
	writel(RegData, dwc3->base + USB_PHY_CTRL1);
}
#endif

#if defined(CONFIG_USB_DWC3) || defined(CONFIG_USB_XHCI_IMX8M)
#define USB2_PWR_EN IMX_GPIO_NR(1, 14)
int board_usb_init(int index, enum usb_init_type init)
{
	int ret = 0;
	imx8m_usb_power(index, true);

	if (index == 0 && init == USB_INIT_DEVICE) {
		dwc3_nxp_usb_phy_init(&dwc3_device_data);
		return dwc3_uboot_init(&dwc3_device_data);
	} else if (index == 0 && init == USB_INIT_HOST) {
		return ret;
	} else if (index == 1 && init == USB_INIT_HOST) {
		return ret;
	}

	return 0;
}

int board_usb_cleanup(int index, enum usb_init_type init)
{
	int ret = 0;
	if (index == 0 && init == USB_INIT_DEVICE) {
		dwc3_uboot_exit(index);
	}

	imx8m_usb_power(index, false);

	return ret;
}
#endif

#define FSL_SIP_GPC			0xC2000000
#define FSL_SIP_CONFIG_GPC_PM_DOMAIN	0x3
#define DISPMIX				13
#define MIPI				15

__weak void board_vendor_init(void) {
	return;
}

__weak void board_vendor_late_init(void) {
	return;
}

void static board_pm_init(void)
{
	struct arm_smccc_res res;
	/* enable the dispmix & mipi phy power domain */
	arm_smccc_smc(IMX_SIP_GPC, IMX_SIP_GPC_PM_DOMAIN,
		      DISPMIX, true, 0, 0, 0, 0, &res);
	arm_smccc_smc(IMX_SIP_GPC, IMX_SIP_GPC_PM_DOMAIN,
		      MIPI, true, 0, 0, 0, 0, &res);
}

int board_init(void)
{
	board_pm_init();

	board_vendor_init();

	if (IS_ENABLED(CONFIG_FEC_MXC)) {
		setup_fec();
	}

	if (IS_ENABLED(CONFIG_DWC_ETH_QOS)) {
		setup_eqos();
	}

#if defined(CONFIG_USB_DWC3) || defined(CONFIG_USB_XHCI_IMX8M)
	init_usb_clk();
#endif

	return 0;
}

#ifdef CONFIG_SHIELD_MAC
/*
 * Read EEPROM bytes MAC_ADDR_OFFSET..+11 (MAC0 at 4, MAC1 at 10) directly:
 * cl_eeprom_read_n_mac_addr() would replace a blank field with a random
 * address. Returns 0 or a negative errno; mac0/mac1 are valid only on 0.
 */
static int shield_eeprom_read_macs(unsigned char *mac0, unsigned char *mac1)
{
	struct udevice *dev;
	unsigned char buf[12];
	int ret;

	ret = i2c_get_chip_for_busnum(CONFIG_SYS_I2C_EEPROM_BUS,
				      CONFIG_SYS_I2C_EEPROM_ADDR, 1, &dev);
	if (ret)
		return ret;
	ret = dm_i2c_read(dev, MAC_ADDR_OFFSET, buf, sizeof(buf));
	if (ret)
		return ret;
	shield_mac_copy(mac0, buf);
	shield_mac_copy(mac1, buf + 6);
#ifdef CONFIG_SHIELD_MAC_TEST_IGNORE_MAC0
	/* test only: a fresh SoM has an erased field */
	memset(mac0, 0xff, 6);
#endif
	return 0;
}

/* Computed once in board_late_init; imx_get_mac_from_fuse returns the same. */
static unsigned char shield_lan[6], shield_wan[6];
static int shield_mac_ready;

static void shield_mac_late_init(void)
{
	unsigned char mac0[6], mac1[6], rnd[6];
	unsigned char lan_shown[6], wan_shown[6];
	unsigned char env_lan[6], env_wan[6];
	enum shield_mac_src lan_src, wan_src, lan_shown_src, wan_shown_src;
	int ret, set_lan, set_wan;

	ret = shield_eeprom_read_macs(mac0, mac1);
	if (ret) {
		printf("Shield MAC: EEPROM read failed (%d), env not set\n", ret);
		return;
	}

	net_random_ethaddr(rnd);
	shield_mac_select(1, mac0, mac1, rnd, shield_lan, shield_wan,
			  &lan_src, &wan_src);
	shield_mac_ready = 1;

	if (lan_src == SHIELD_MAC_RANDOM)
		printf("Shield MAC: EEPROM MACs blank, using random addresses\n");

	set_lan = shield_mac_keep_or_set(shield_lan, lan_src,
			eth_env_get_enetaddr("ethaddr", env_lan) ? env_lan : NULL,
			lan_shown, &lan_shown_src);
	set_wan = shield_mac_keep_or_set(shield_wan, wan_src,
			eth_env_get_enetaddr("eth1addr", env_wan) ? env_wan : NULL,
			wan_shown, &wan_shown_src);
	if (set_lan)
		eth_env_set_enetaddr("ethaddr", shield_lan);
	if (set_wan)
		eth_env_set_enetaddr("eth1addr", shield_wan);

	printf("Shield MAC: eth0 %pM (%s), eth1 %pM (%s)\n",
	       lan_shown, shield_mac_src_name(lan_shown_src),
	       wan_shown, shield_mac_src_name(wan_shown_src));
}
#endif /* CONFIG_SHIELD_MAC */

#ifdef CONFIG_SHIELD_MACHINE_ID
#define SHIELD_MID_MMC_DEV	2
#define SHIELD_MID_PART		"cidata"
#define SHIELD_MID_FILE		"/serial"
#define SHIELD_MID_VAR		"shield_machine_id_arg"

/*
 * Read the provisioned serial from the "serial" file on the GPT partition
 * "cidata" (a FAT image written by shield-ubuntu-first-boot build-cidata).
 * Returns 1 and sets *slen when a valid serial is in buf; 0 when there is none
 * (*present says whether the file was there, so an invalid one is reported).
 */
static int shield_mid_read_serial(unsigned char *buf, unsigned int *slen,
				  int *present)
{
	struct disk_partition info;
	struct blk_desc *bd;
	struct mmc *mmc;
	loff_t actread = 0;
	int part;

	*present = 0;
	mmc = find_mmc_device(SHIELD_MID_MMC_DEV);
	if (!mmc || mmc_init(mmc))
		return 0;
	if (blk_select_hwpart_devnum(UCLASS_MMC, SHIELD_MID_MMC_DEV, 0))
		return 0;
	bd = mmc_get_blk_desc(mmc);
	part = part_get_info_by_name(bd, SHIELD_MID_PART, &info);
	if (part < 0)
		return 0;
	if (fs_set_blk_dev_with_part(bd, part))
		return 0;
	/* one byte more than a valid file, so a longer one is seen as invalid */
	if (fs_read(SHIELD_MID_FILE, map_to_sysmem(buf), 0,
		    SHIELD_MID_FILE_MAX + 1, &actread))
		return 0;
	*present = 1;
	return shield_mid_serial_valid(buf, actread, slen);
}

/*
 * Derive the machine-id and hand it to the OS as systemd.machine_id= in the
 * runtime variable shield_machine_id_arg (extlinux appends it). Recomputed on
 * every boot and never saved. On a failed fuse read or an all-zero UID the
 * variable is cleared and the OS keeps its own id.
 */
static void shield_machine_id_late_init(void)
{
	static const struct { u32 bank, word; } uid_word[4] = {
		{ 40, 1 }, { 40, 0 }, { 0, 3 }, { 0, 2 },
	};
	unsigned char sbuf[SHIELD_MID_FILE_MAX + 2];
	unsigned char uid[SHIELD_MID_UID_LEN];
	unsigned char in[SHIELD_MID_INPUT_MAX];
	unsigned char digest[SHA256_SUM_LEN];
	unsigned int words[4], slen = 0, n;
	char hex[33], arg[SHIELD_MID_ARG_SIZE];
	int i, ret = 0, present, have;

	for (i = 0; i < 4 && !ret; i++) {
		u32 val = 0;

		ret = fuse_read(uid_word[i].bank, uid_word[i].word, &val);
		words[i] = val;
	}
	if (ret || shield_mid_uid_zero(words)) {
		env_set(SHIELD_MID_VAR, NULL);
		puts("Shield: no SoC UID, machine-id left to the OS\n");
		return;
	}
	shield_mid_uid_bytes(words, uid);

	have = shield_mid_read_serial(sbuf, &slen, &present);
	if (present && !have)
		puts("Shield: cidata serial missing or invalid\n");
	n = shield_mid_input(uid, have ? sbuf : NULL, slen, in);
	sha256_csum_wd(in, n, digest, CHUNKSZ_SHA256);
	shield_mid_hex(digest, hex);
	if (shield_mid_arg(hex, arg, sizeof(arg)) < 0) {
		env_set(SHIELD_MID_VAR, NULL);
		puts("Shield: machine-id argument does not fit, left to the OS\n");
		return;
	}
	env_set(SHIELD_MID_VAR, arg);
	puts(have ? "Shield: machine-id from SoC UID and serial\n" :
		    "Shield: machine-id from SoC UID only\n");
}
#endif /* CONFIG_SHIELD_MACHINE_ID */

int board_late_init(void)
{
#ifdef CONFIG_ENV_IS_IN_MMC
	board_late_mmc_env_init();
#endif
#ifdef CONFIG_ENV_VARS_UBOOT_RUNTIME_CONFIG
	env_set("board_name", CONFIG_SYS_BOARD);
	env_set("board_rev", "iMX8MP");
#endif

#ifdef CONFIG_DRAM_D2
	env_set("dram_subset", "d2");
#endif
#ifdef CONFIG_DRAM_D4
	env_set("dram_subset", "d4");
#endif
#ifdef CONFIG_DRAM_D1D8
	env_set("dram_subset", "d1d8");
#endif
	board_vendor_late_init();

#ifdef CONFIG_SHIELD_MAC
	shield_mac_late_init();
#endif

#ifdef CONFIG_SHIELD_MACHINE_ID
	shield_machine_id_late_init();
#endif

	do_pbb_restore();

#if defined(CONFIG_SHIELD_AB_SLOTS) && !defined(CONFIG_SPL_BUILD)
	/* Shield OpenWrt: slot A/B boot menu; sets bootcmd. */
	ucm_bootmenu_show();
#endif
	return 0;
}

#ifdef CONFIG_FSL_FASTBOOT
#ifdef CONFIG_ANDROID_RECOVERY
int is_recovery_key_pressing(void)
{
	return 0; /*TODO*/
}
#endif /*CONFIG_ANDROID_RECOVERY*/
#endif /*CONFIG_FSL_FASTBOOT*/

#ifdef CONFIG_ANDROID_SUPPORT
bool is_power_key_pressed(void) {
	return (bool)(!!(readl(SNVS_HPSR) & (0x1 << 6)));
}
#endif

#ifdef CONFIG_SPL_MMC_SUPPORT

#define UBOOT_RAW_SECTOR_OFFSET 0x40
unsigned long spl_mmc_get_uboot_raw_sector(struct mmc *mmc)
{
	u32 boot_dev = spl_boot_device();
	switch (boot_dev) {
		case BOOT_DEVICE_MMC2:
			return CONFIG_SYS_MMCSD_RAW_MODE_U_BOOT_SECTOR - UBOOT_RAW_SECTOR_OFFSET;
		default:
			return CONFIG_SYS_MMCSD_RAW_MODE_U_BOOT_SECTOR;
	}
}
#endif

#define PHY_VENDOR_ID_MASK (( 1<<5 ) - 1 )
#define PHY_ATEROS_ID  0x7
#define PHY_REALTEK_ID 0x11

int get_phy_id(struct mii_dev *bus, int addr, int devad, u32 *phy_id)
{
	int phy_reg;

	/*
	 * Grab the bits from PHYIR1, and put them
	 * in the upper half
	 */
	phy_reg = bus->read(bus, addr, devad, MII_PHYSID1);

	if (phy_reg < 0)
		return -EIO;

	*phy_id = (phy_reg & 0xffff) << 16;

	/* Grab the bits from PHYIR2, and put them in the lower half */
	phy_reg = bus->read(bus, addr, devad, MII_PHYSID2);

	if (phy_reg < 0)
		return -EIO;

	*phy_id |= (phy_reg & 0xffff);

#ifdef CONFIG_TARGET_SOM_IMX8M_PLUS
	/* Specical case for REALTEK */
	phy_reg = (( phy_reg >> 4 ) & PHY_VENDOR_ID_MASK);
	if ((addr ==  0) &&  (phy_reg == PHY_REALTEK_ID)) {
		return -ENODEV;
	}
#endif
	return 0;
}

static int mx8_rgmii_rework_realtek(struct phy_device *phydev)
{
#define TXDLY_MASK ((1 << 13) | (1 << 12))
#define RXDLY_MASK ((1 << 13) | (1 << 11))

	unsigned short val;

	/* introduce tx clock delay */
	phy_write(phydev, MDIO_DEVAD_NONE, 0x1f, 0x7);
	phy_write(phydev, MDIO_DEVAD_NONE, 0x1e, 0xa4);

	val = phy_read(phydev, MDIO_DEVAD_NONE, 0x1c);
	val |= TXDLY_MASK;
	phy_write(phydev, MDIO_DEVAD_NONE, 0x1c, val);

	/* introduce rx clock delay */
	val = phy_read(phydev, MDIO_DEVAD_NONE, 0x1c);
	val |= RXDLY_MASK;
	phy_write(phydev, MDIO_DEVAD_NONE, 0x1c, val);

	phy_write(phydev, MDIO_DEVAD_NONE, 0x1f, 0x0);

	/*LEDs:*/
	/* set to extension page */
	phy_write(phydev, MDIO_DEVAD_NONE, 0x1f, 0x0007);
	/* extension Page44 */
	phy_write(phydev, MDIO_DEVAD_NONE, 0x1e, 0x002c);
	phy_write(phydev, MDIO_DEVAD_NONE, 0x1c, 0x0430);
	phy_write(phydev, MDIO_DEVAD_NONE, 0x1a, 0x0010);
	/* To disable EEE LED mode (blinking .4s/2s) */
	/* extension Page5 */
	phy_write(phydev, MDIO_DEVAD_NONE, 0x1f, 0x0005);
	phy_write(phydev, MDIO_DEVAD_NONE, 0x05, 0x8b82);
	phy_write(phydev, MDIO_DEVAD_NONE, 0x06, 0x052b);

	phy_write(phydev, MDIO_DEVAD_NONE, 0x1f, 0x00);
	return 0;
}

static int mx8_rgmii_rework(struct phy_device *phydev)
{
	unsigned short val = phy_read(phydev, MDIO_DEVAD_NONE, 0x3);

	val = (( val >> 4 ) & PHY_VENDOR_ID_MASK);

	switch (val) {
	case PHY_ATEROS_ID:
		break;
	case PHY_REALTEK_ID:
		mx8_rgmii_rework_realtek(phydev);
		break;
	default:
		break;
	}

	board_save_phyaddr(phydev->addr);
	return 0;
}

#if defined(CONFIG_FEC_MXC) || defined(CONFIG_DWC_ETH_QOS)
#include "../../common/eeprom.h"
void imx_get_mac_from_fuse(int dev_id, unsigned char *mac)
{
#ifdef CONFIG_SHIELD_MAC
	if (shield_mac_ready) {
		/* same values board_late_init chose (no mismatch warning) */
		shield_mac_copy(mac, dev_id == 0 ? shield_lan : shield_wan);
		return;
	}
	/*
	 * The EEPROM read failed in board_late_init: keep today's behaviour,
	 * and give nothing random (which would be saved) if that fails too.
	 */
	if (cl_eeprom_read_n_mac_addr(mac, dev_id, CONFIG_SYS_I2C_EEPROM_BUS))
		memset(mac, 0, 6);
	return;
#endif
	cl_eeprom_read_n_mac_addr(mac, dev_id, CONFIG_SYS_I2C_EEPROM_BUS);
	debug("%s: MAC%d: %02x.%02x.%02x.%02x.%02x.%02x\n",
	      __func__, dev_id, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
	return;
}
#endif
