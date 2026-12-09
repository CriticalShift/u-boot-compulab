// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2017 NXP
 *
 * Peng Fan <peng.fan@nxp.com>
 */

#include <common.h>
#include <command.h>
#include <log.h>
#include <imx_sip.h>
#include <linux/arm-smccc.h>
#include <asm/mach-imx/ahab.h>
#include <asm/global_data.h>
#include "boot_menu.h"
#include "partitions.h"

extern B_P_TABLE b_parttable;

/*--------------------------------------------------------------------*/
/*
 * Print (Active) mark within corresponded item
 */
static char *ucm_bm_print_selector(int active_id, int id)
{
	char *sel = "(Active)";
	char *nonsel = "";
	if(active_id == id)
	{
		return sel;
	}
	return nonsel;
}


/*--------------------------------------------------------------------*/
/*
 * This func sets needed environment to load the 
 * needed partition group
 */
static int ucm_bm_set_boot_env(void)
{
	char cBootPartId[2] = { 0 };

	if (!env_get("distro_bootpart"))
	{
		sprintf(cBootPartId,"%d", b_parttable.b_p_cases[b_parttable.active_id - 1].p_id);
		env_set("distro_bootpart", cBootPartId);
	}

	env_set("devtype", "mmc");
	env_set("devnum", "2");
	env_set("ext4load", "ext4load mmc 2:${distro_bootpart} 0x43000000 boot.scr");
	env_set("bootcmd","run ext4load; source 0x43000000");
	return 0;
}

/*--------------------------------------------------------------------*/
/*
 *  Get active partition group ID (1-Rescue,2-A group,3-B group)
 */
static int ucm_bm_get_active_partition(void)
{
	int id = 2;
	char *active_partition = NULL;
	char part_id;
	int str_size = 0;
	active_partition = env_get("bootpart");
	str_size = strlen(active_partition);
	part_id = active_partition[str_size-1];
	//printf("part_id------------: %c\n", part_id);
	if(part_id)
	{
		if(part_id=='1') id = 1;
		else if(part_id=='2') id = 2;
		else if(part_id=='3') id = 3;
		else id = 2;
	}
	else
	{
		//env_set("bootpart","2");
	}
	env_save();
	b_parttable.active_id = id;
	return id;
}

/*--------------------------------------------------------------------*/
/*
 *  Show boot menu
 */
void ucm_bootmenu_show(void)
{
	int res = 0;
	char bm_item0[64];
	char bm_item1[128];
	char bm_item2[128];
	int id = 0;

	id = ucm_bm_get_active_partition();

	//printf("ID: %d\n", id);

	res = sprintf(bm_item0, "Boot Default. Slot: %s=boota img", \
				b_parttable.b_p_cases[id-1].p_short_label);
	res = sprintf(bm_item1, "   Slot A %s=setenv bootpart 2; \
							setenv distro_bootpart %d;\
							saveenv;", \
				ucm_bm_print_selector(id,2),
				b_parttable.b_p_cases[1].p_id);
	res = sprintf(bm_item2, "   Slot B %s=setenv bootpart 3; \
							setenv distro_bootpart %d;\
							saveenv;", \
				ucm_bm_print_selector(id,3),
				b_parttable.b_p_cases[2].p_id);
			
	env_set("bootmenu_0", bm_item0);
	env_set("bootmenu_1", bm_item1);
	env_set("bootmenu_2", bm_item2);
	env_set("bootmenu_3", "Enter Failsafe Mode=httpd; env delete bootcmd;");
	env_set("bootmenu_4", "Reset board=reset");

	ucm_bm_set_boot_env();
}
