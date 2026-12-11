#include <common.h>
#include <malloc.h>
#include <errno.h>
#include <hang.h>
#include <asm/io.h>
#include <asm/setup.h>
#include <mmc.h>
#include <env.h>
#include "mmc.h"

static int env_dev = -1;
static int env_part= -1;

int get_env_dev() {
	return env_dev;
}

int get_env_part() {
	return env_part;
}

static int _board_mmc_get_env_dev(int devno)
{
	const ulong user_env_devno = env_get_hex("env_dev", ULONG_MAX);
	if (user_env_devno != ULONG_MAX) {
		printf("User Environment dev# is (%lu)\n", user_env_devno);
		return (int)user_env_devno;
	}
	return devno;
}

int board_mmc_get_env_dev(int devno)
{
	env_dev = _board_mmc_get_env_dev(devno);
	return env_dev;
}

#if IS_ENABLED(CONFIG_SHIELD_UBUNTU) || IS_ENABLED(CONFIG_SHIELD_AB_SLOTS)
/* Shield (both products): the env lives in the eMMC boot partition
 * CONFIG_SYS_MMC_ENV_PART (2: boot1; boot0 holds the bootloader and is
 * write protected on a normal boot). No capability test and no env override: a
 * card without that partition makes mmc_select_hwpart() fail and env load/save
 * abort. */
uint mmc_get_env_part(struct mmc *mmc)
{
	env_part = CONFIG_SYS_MMC_ENV_PART;
	return CONFIG_SYS_MMC_ENV_PART;
}
#else
/* CompuLab's selection: the eMMC boot partition the board boots from, unless
 * the env variable env_part overrides it. Not used by the Shield products. */
static int _mmc_get_env_part(struct mmc *mmc)
{
	const ulong user_env_part = env_get_hex("env_part", ULONG_MAX);
	if (user_env_part != ULONG_MAX) {
		printf("User Environment part# is (%lu)\n", user_env_part);
		return (int)user_env_part;
	}

	return EXT_CSD_EXTRACT_BOOT_PART(mmc->part_config);
}

uint mmc_get_env_part(struct mmc *mmc)
{
	if (mmc->part_support && mmc->part_config != MMCPART_NOAVAILABLE) {
		uint partno = _mmc_get_env_part(mmc);
		env_part = partno;
		return partno;
	}
	return 0;
}
#endif
