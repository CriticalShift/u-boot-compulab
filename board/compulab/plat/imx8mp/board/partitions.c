// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2019-2020 NXP
 */

#include "partitions.h"
#include <stdint.h>
#include <asm/arch/sys_proto.h>
#include <asm/mach-imx/hab.h>
#include <asm/mach-imx/boot_mode.h>

int fs_update_id = 3;


/*-----------------------------------------------------*/
uint32_t big_to_little_endian(uint32_t big_endian_val) {
    // Mask off each byte and shift it to its new position
    return ((big_endian_val >> 24) & 0x000000FF) |
           ((big_endian_val >> 8)  & 0x0000FF00) |
           ((big_endian_val << 8)  & 0x00FF0000) |
           ((big_endian_val << 24) & 0xFF000000);
}

/*-----------------------------------------------------*/
struct part_case partbox[] = {
    {
        .p_id = 2, .p_name = "rescue",
        .p_short_label = "Rescue",
        .p_address = PART_R_ADDRESS
    },
    {
        .p_id = 4,
        .p_name = "parta",
        .p_short_label = "A",
        .p_address = PART_A_ADDRESS
    },
    {
        .p_id = 6,
        .p_name = "partb",
        .p_short_label = "B",
        .p_address = PART_B_ADDRESS
    },
};

B_P_TABLE b_parttable = {
    .active_id = 0,
    .b_p_cases = partbox,
};

/*-----------------------------------------------------*/
/*
 * Remove spaces from string
 */
void removeSpaces(char *str) {
    int i = 0;
    int j = 0;
    while (str[i] != '\0') {
        if (str[i] != ' ') {
            str[j] = str[i];
            j++;
        }
        i++;
    }
    str[j] = '\0';
}


/*-----------------------------------------------------*/
/*
 * Write partition table
 */
void board_partition_write_table(void)
{
    env_set("uuid_gpt_disk", "6ebec8fb-04af-42e5-8366-51997b0dfbee");
    env_set("uuid_gpt_rescue", "637bfc9b-e276-41f9-85ee-63f05fe9a5c2");
    env_set("uuid_gpt_parta", "9ff121b6-ad31-4e6f-bdc5-a962ed08b84e");
    env_set("uuid_gpt_partb", "7c6ca6f7-511d-4511-8ce2-c4aed9986e6d");
    env_set("partitions", "uuid_disk=${uuid_gpt_disk};\
        name=rescue,start=0,size=256M,uuid=${uuid_gpt_rescue};\
        name=parta,size=4G,uuid=${uuid_gpt_parta};\
        name=partb,size=4G,uuid=${uuid_gpt_partb};");
    removeSpaces(env_get("partitions"));
    run_command("gpt write mmc 2 ${partitions}",0);

}

/*-----------------------------------------------------*/
/*
 * Check single partition
 */
int board_partition_check(struct blk_desc *dev_desc, int id)
{
    int res = -1;
    struct disk_partition pinfo;
    res = part_get_info(dev_desc,partbox[id].p_id,&pinfo);
    if(!res)
    {
        res = strcmp(partbox[id].p_name, pinfo.name);
        if(!res)
        {
            printf("----- %s, size: %ld\n", partbox[id].p_name, pinfo.size);
            return 0;
        }
        else
        {
            board_partition_write_table();
            return 1;
        }
    }
    return -1;
}

/*-----------------------------------------------------*/
/*
 * Write partition table
 */
void board_partitions_check(void)
{
    struct mmc *mmcdev;
    struct blk_desc *mmcblk;
    int devnum = 2;
    int i = 0;
    int res = -1;

    mmcdev = find_mmc_device(devnum);
    if(mmcdev)
    {
        mmcblk = mmc_get_blk_desc(mmcdev);
        if(mmcblk)
        {
            printf("Partitions list:\n");
            for(i=0;i<3;i++)
            {
                res = board_partition_check(mmcblk,i);
                if(res) break;
            }
        }
    }
}



int partition_erase_single(uint8_t partid)
{
    int res = -1;
    char blk_devname[24];
    struct mmc *mmcdev;
    struct disk_partition pinfo;
    struct blk_desc *mmcblk;
    struct udevice *blk_dev;
    struct udevice *part_dev;
    int devnum = 2;
    sprintf(blk_devname,"mmc@30b60000.blk:%d",partid);
    mmcdev = find_mmc_device(devnum);
    if(mmcdev)
    {
        mmcblk = mmc_get_blk_desc(mmcdev);
        if(mmcblk)
        {
            printf("Will be written in part %d\n", partid);
            res = part_get_info(mmcblk,partid,&pinfo);
            if(!res)
            {
                res = mmc_get_blk(mmcdev->dev,&blk_dev);
                if(res) {printf("Error get blk\n"); return -1;}
                part_create_block_devices(blk_dev);
                res = device_find_child_by_name(blk_dev,&blk_devname[0],&part_dev);
                if(res) {printf("Error find partition\n"); return -1;}
                res = disk_blk_erase(part_dev,0,pinfo.size);
                if(res<0) {printf("Error blk erase\n"); return -1;}
            }        
        }
    }
    return 0;
}

int partition_write_single(uint8_t partid, const void *data, uint32_t updsize)
{
    int res = -1;
    const char *buf = (const char *)data;
    char blk_devname[24];
    struct mmc *mmcdev;
    struct disk_partition pinfo;
    struct blk_desc *mmcblk;
    struct udevice *blk_dev;
    struct udevice *part_dev;
    int devnum = 2;
    int blocks = 0;
    sprintf(blk_devname,"mmc@30b60000.blk:%d",partid);
    printf("P: Data Size: %d\n", updsize);
    mmcdev = find_mmc_device(devnum);
    if(mmcdev)
    {
        mmcblk = mmc_get_blk_desc(mmcdev);
        if(mmcblk)
        {
            printf("Will be written in part %d\n", partid);
            res = part_get_info(mmcblk,partid,&pinfo);
            if(!res)
            {
                blocks = updsize/pinfo.blksz;
                if(updsize%pinfo.blksz) blocks += 1;
                res = mmc_get_blk(mmcdev->dev,&blk_dev);
                if(res) {printf("Error get blk\n"); return -1;}
                part_create_block_devices(blk_dev);
                res = device_find_child_by_name(blk_dev,&blk_devname[0],&part_dev);
                if(res) {printf("Error find partition\n"); return -1;}
                res = disk_blk_write(part_dev,0,blocks,&buf[0]);
                if(res<0) {printf("Error blk write\n"); return -1;}
            }        
        }
    }
    return 0;
}


int partition_write_img(int partid, const void *data, size_t upd_size)
{
    uint32_t kern_size = 0;
    uint32_t rootfs_size = 0;
    const char *buf = data;
    memcpy((uint8_t*)&kern_size,(buf+8),4);
    memcpy((uint8_t*)&rootfs_size,(buf+12),4);
    kern_size = big_to_little_endian(kern_size);
    rootfs_size = big_to_little_endian(rootfs_size);
    printf("Kernel size: %08x\n", kern_size);
    printf("Rootfs size: %08x\n", rootfs_size);
    partition_erase_single(partid);
    partition_erase_single(partid+1);
    partition_write_single(partid,&buf[16],kern_size);
    partition_write_single((partid+1),&buf[16+kern_size],rootfs_size);
    return 0;
}

/*
int partition_write_data(const void *data, size_t upd_size)
{
    int res = -1;
    struct mmc *mmcdev;
    struct disk_partition pinfo;
    struct blk_desc *mmcblk;
    struct udevice *blk_dev;
    struct udevice *part_dev;
    int devnum = 2;
    int blocks = 0;
    int stat = -1;
    printf("P: Data Size: %d\n", upd_size);

    mmcdev = find_mmc_device(devnum);
    if(mmcdev)
    {
        mmcblk = mmc_get_blk_desc(mmcdev);
        if(mmcblk)
        {
            printf("Will be written in part %d\n", fs_update_id);
            res = part_get_info(mmcblk,partbox[fs_update_id].p_id,&pinfo);
            if(!res)
            {
                blocks = upd_size / pinfo.blksz;
                mmc_get_blk(mmcdev->dev,&blk_dev);
                part_create_block_devices(blk_dev);
                device_find_first_child_by_uclass(blk_dev, UCLASS_PARTITION, &part_dev);
                stat = disk_blk_write(part_dev,pinfo.start,blocks,data);
            }
            
        }
    }
    return 0;
}



int partition_write_test(void)
{
    int res = -1;
    struct mmc *mmcdev;
    struct disk_partition pinfo;
    struct blk_desc *mmcblk;
    const struct blk_ops *ops;
    int devnum = 2;
    int blocks = 0;
    struct udevice *blk_dev;
    struct udevice *dev2;
    uint8_t data[256];
    int stat = -1;
    int i = 0;
    int p_id = 2;
    for(i=0;i<256;i++)
    {
        data[i] = i;
    }
    mmcdev = find_mmc_device(devnum);
    if(mmcdev)
    {
        mmcblk = mmc_get_blk_desc(mmcdev);
        if(mmcblk)
        {
            printf("Will be written in part %d\n", p_id);
            res = part_get_info(mmcblk,p_id,&pinfo);
            if(!res)
            {
                blocks = 1;
                printf("P: Blocks: %d\n", blocks);
                printf("P: Block Size: %d\n", pinfo.blksz);
                printf("P: LBA START: %08x\n", pinfo.start);

                mmc_get_blk(mmcdev->dev,&blk_dev);
                printf("CLASS ID 1: %d\n", device_get_uclass_id(blk_dev));
                
                part_create_block_devices(blk_dev);
                stat = device_find_child_by_name(blk_dev,"mmc@30b60000.blk:2\0",&dev2);
                //stat = device_find_first_child_by_uclass(blk_dev, UCLASS_PARTITION, &dev2);
                printf("STATUS0: %d\n", stat);
                printf("CLASS ID 2: %d\n", device_get_uclass_id(dev2));
                stat = disk_blk_write(dev2,0,blocks,&data[0]);
                printf("STATUS1: %d\n", stat);
                //stat = disk_blk_write(dev2,2,blocks,&data[0]);
                //printf("STATUS2: %d\n", stat);
            }
        }
    }
    return 0;
}
*/