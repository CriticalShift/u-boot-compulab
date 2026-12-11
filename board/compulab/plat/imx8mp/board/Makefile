ccflags-y += -I$(srctree)/board/compulab/
ccflags-y += -I$(srctree)/board/compulab/plat/imx8mp/
ccflags-y += -I$(srctree)/board/freescale/

obj-y += board.o
obj-y += efi_capsule.o
ifndef CONFIG_SPL_BUILD
obj-y += cmd.o
endif

# Shield OpenWrt A/B slots and boot menu; U-Boot proper only.
ifndef CONFIG_SPL_BUILD
obj-$(CONFIG_SHIELD_AB_SLOTS) += boot_menu.o
obj-$(CONFIG_SHIELD_AB_SLOTS) += partitions.o
endif

# Shield user button, recovery boot and eMMC write protection; U-Boot proper only.
ifndef CONFIG_SPL_BUILD
obj-$(CONFIG_SHIELD_RECOVERY) += shield_recovery.o
endif
