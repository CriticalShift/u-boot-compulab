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

/* Shield: the env lives in the eMMC boot partition CONFIG_SYS_MMC_ENV_PART
 * (boot0). No capability test and no env override: a card without that
 * partition makes mmc_select_hwpart() fail and env load/save abort. */
uint mmc_get_env_part(struct mmc *mmc)
{
	env_part = CONFIG_SYS_MMC_ENV_PART;
	return CONFIG_SYS_MMC_ENV_PART;
}
