# The `shield` branch

`shield` is the U-Boot for the Kform Shield v1.5 (CompuLab UCM-iMX8M-Plus SoM).
Both Shield products build their bootloader from it:

- **Shield Ubuntu** ([CriticalShift/shield-ubuntu](https://github.com/CriticalShift/shield-ubuntu)):
  `boot/Taskfile.yml` fetches the commit named by `UBOOT_SHA` from this fork.
- **Shield OpenWrt** ([CriticalShift/OWRT-BuildSystem](https://github.com/CriticalShift/OWRT-BuildSystem)):
  `criticalshift/v25/packages/u-boot-kform/Makefile`. Until OWRT adopts
  `shield`, it still builds `u-boot-compulab_v2023.04` with its own patches.
  The change to adopt it is proposed in shield-ubuntu
  `docs/work/uboot-unify/owrt-proposal.md`.

Each product pins a commit, not the branch. Move a pin only to a commit that
was tested on a Shield on a MIMICK station.

## What is on it

The base is CompuLab's `u-boot-compulab_v2023.04` at `4c9fce9`
(compulab-yokneam/u-boot-compulab). The Shield commits on top are:

- Shield board support that both products share. These were shield-ubuntu's
  `boot/patches/0001`-`0006`:
  - no display;
  - a larger SPL for the d1d8 DRAM set;
  - extlinux boot;
  - the env in eMMC boot1 with watchdog and bootcount;
  - the FEC PHY reset on GPIO4_21;
  - LAN and WAN MACs from the SoM EEPROM (`CONFIG_SHIELD_MAC`; shield-ubuntu
    decision 0004).
- The user button, a recovery boot and eMMC write protection
  (`CONFIG_SHIELD_RECOVERY`, shield-ubuntu #246 and decision 0005); see
  "Recovery and write protection" below. The web failsafe ("System Recovery
  Mode", `failsafe/`, `net/ucm_httpd.c`, `net/ucm_tcp.c`) is no longer
  enabled by either product: no `CONFIG_WEBUI_FAILSAFE`, and no static
  192.168.4.2.
- OpenWrt's A/B slots and boot menu, ported to the `plat/imx8mp` layout behind
  `CONFIG_SHIELD_AB_SLOTS`. Only the OpenWrt build enables it.

`git log 4c9fce9..shield` lists them, one commit per change.

## Building

### Ubuntu

```sh
make ucm-imx8m-plus_defconfig d4.config shield-ubuntu.config   # or d1d8.config
```

- `configs/shield-ubuntu.config` sets the Ubuntu boot policy
  (`CONFIG_SHIELD_UBUNTU`): extlinux, the redundant env in eMMC boot1,
  bootcount, and the recovery entry.
- To reach recovery from the console, press `m` during the autoboot
  countdown, or type `bootmenu`, and choose "Boot recovery". Any other key
  gives the prompt as usual.

### OpenWrt

```sh
make kform-shield-v1r5_defconfig
scripts/config --disable DRAM_D2 --enable DRAM_D4   # one DRAM set per image
make olddefconfig
```

- `configs/kform-shield-v1r5_defconfig` sets the A/B slots, the boot menu and
  the env in the eMMC partition the board boots from.

### Both

- The DRAM sets are the upstream choices `DRAM_D2`, `DRAM_D4` and `DRAM_D1D8`.
- The full build, including the firmware that `flash.bin` needs, is in
  shield-ubuntu `boot/Taskfile.yml`.

## Recovery and write protection

`CONFIG_SHIELD_RECOVERY` adds `last_stage_init`
(`board/compulab/plat/imx8mp/board/shield_recovery.c`), which runs once per
boot, after the env is loaded and before `main_loop`, so before any env text
(`bootcmd`) runs. It does nothing on a USB/SDP boot.

- **Button.** `user_button` is `gpio-keys` on GPIO5_IO04 (active low) in
  `arch/arm/dts/ucm-imx8m-plus-u-boot.dtsi`. Held at power-on, U-Boot prints
  `Shield: user button held`, lights every LED it can drive (`status` and the
  six `shield-*` LEDs, the string `CONFIG_SHIELD_HOLD_LEDS`) and boots the
  recovery FIT. The console menu entry "Boot recovery" (`shieldrecovery`) saves
  the env flag `shield_recovery_once=1` and resets; the next boot takes the same
  path with `shield.recovery=menu`.
- **Recovery FIT contract** (for the recovery system, #256). A raw FIT at
  offset 0 of the partition `CONFIG_SHIELD_RECOVERY_PART` (`recovery` on
  Ubuntu, `boot_rescu` on OpenWrt), images embedded (not `mkimage -E`): a
  default configuration with kernel (gzip, load 0x40400000), fdt (load
  0x4C000000) and ramdisk (load 0x4C400000, at most 60 MiB), each with a
  sha256 hash. U-Boot reads the blob to 0x50000000 (at most 96 MiB and the
  partition size), checks the FDT header and `fit_check_format`, scrubs the
  env in RAM only (`verify=y`, `bootargs=console=ttymxc1,115200
  shield.recovery=<button|menu>`, and deletes `fdt_high`, `initrd_high`,
  `bootm_low`, `bootm_size`, `bootm_mapsize`, `silent_linux`,
  `skip_board_fixup`) and runs `bootm 0x50000000`. The watchdog is armed (60 s)
  at the hand-over. A blank or bad FIT, or a `bootm` that returns, prints
  `Shield: no recovery image in <part>` or `Shield: recovery boot failed,
  booting normally` and takes the normal path.
- **Write protection** (normal path only). Before any env text runs: boot0
  (BOOT_WP 0x81, boot1 stays writable), the user area from LBA 0 through the
  last partition of `CONFIG_SHIELD_WP_PARTS` rounded up to the write-protect
  group (`mmc_user_pwr_wp()`, CMD28 under USER_WP.US_PWR_WP_EN, power-on only),
  and PWR_BOOT_CONFIG_PROT. All clear on every reset. The permanent bits are
  never written. A failure prints `Shield: write protection failed: <what>` and
  the boot goes on.
- **Env** is in eMMC boot1 (`CONFIG_SYS_MMC_ENV_PART=2`, offsets 0x3F0000 and
  0x3F4000) for both products; `CONFIG_SYS_BOOTM_LEN` is 0x6000000.
- `shield_recovery.h` holds the decision and the range as pure functions;
  shield-ubuntu `boot/tests/shield-recovery-test.c` is their host test.

## Changing it

- Commit to `shield` and never force-push it, because product pins refer to
  its commits.
- Test each change on both products before moving their pins.
- To take a newer CompuLab upstream, rebase `shield` onto it on a new branch,
  test it, and fast-forward `shield` only once both products build and boot.
- The OpenWrt patches as OpenWrt ships them today are on branch
  `shield-openwrt`: OWRT's patches 001 (split into commits), 002 and 003 on
  `e7be1c5`.

The history of this branch's design is in shield-ubuntu issue #245 and
`docs/work/uboot-unify/`.
