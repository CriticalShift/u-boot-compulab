#ifndef __PARTITIONS_H__
#define __PARTITIONS_H__

#include <command.h>
#include <asm/arch/imx-regs.h>
#include <asm/io.h>
#include <asm/arch/sys_proto.h>
#include <errno.h>
#include <linux/delay.h>
#include <linux/iopoll.h>
#include <fb_fsl.h>
#include <blk.h>
#include <dm/device.h>
#include <mmc.h>
#include <part.h>
#include <linux/string.h>
#include <net/ucm_httpd.h>

#define PART_R_ADDRESS  0x40400022
#define PART_A_ADDRESS  0x40480022
#define PART_B_ADDRESS  0x40C80022 ////880022 40c80022

struct part_case {
    int p_id;
    char *p_name;
    char *p_short_label;
    uint32_t p_address;
};

typedef struct b_part_table_t {
    int active_id;
    uint32_t part_address;
    struct part_case *b_p_cases;
}B_P_TABLE;


void board_partitions_check(void);
int partition_write_img(int partid, const void *data, size_t upd_size);

/*
int partition_write_data(const void *data,
                        size_t upd_size);

int partition_write_test(void);
*/

#endif /* __BOOT_MENU_H__ */