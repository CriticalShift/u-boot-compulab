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
  - the env in eMMC boot0 with watchdog and bootcount;
  - the FEC PHY reset on GPIO4_21;
  - LAN and WAN MACs from the SoM EEPROM (`CONFIG_SHIELD_MAC`; shield-ubuntu
    decision 0004).
- "System Recovery Mode" (web failsafe), from OWRT's u-boot-kform patches:
  `failsafe/`, `net/ucm_httpd.c` and `net/ucm_tcp.c`, enabled by
  `CONFIG_WEBUI_FAILSAFE` and `CONFIG_UCM_HTTPD`. U-Boot takes the static
  address 192.168.4.2 and serves upload pages on the WAN port (EQOS).
- OpenWrt's A/B slots and boot menu, ported to the `plat/imx8mp` layout behind
  `CONFIG_SHIELD_AB_SLOTS`. Only the OpenWrt build enables it.

`git log 4c9fce9..shield` lists them, one commit per change.

## Building

### Ubuntu

```sh
make ucm-imx8m-plus_defconfig d4.config shield-ubuntu.config   # or d1d8.config
```

- `configs/shield-ubuntu.config` sets the Ubuntu boot policy
  (`CONFIG_SHIELD_UBUNTU`): extlinux, the redundant env in eMMC boot0,
  bootcount, and the recovery entry.
- To reach recovery, press `m` during the autoboot countdown, or type
  `bootmenu` at the prompt. Any other key gives the prompt as usual.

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
