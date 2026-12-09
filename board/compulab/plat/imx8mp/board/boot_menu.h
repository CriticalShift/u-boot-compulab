#ifndef __BOOT_MENU_H__
#define __BOOT_MENU_H__

#include <asm/arch/imx-regs.h>
#include <asm/io.h>
#include <asm/arch/sys_proto.h>
#include <errno.h>
#include <linux/delay.h>
#include <linux/iopoll.h>
#include <menu.h>
#include <linux/string.h>


void ucm_bootmenu_show(void);

#endif /* __BOOT_MENU_H__ */
