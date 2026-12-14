# CWM 6.x port — MITO T10 (MT6582)

Ported from `C:\Users\Administrator\Downloads\recovery\recovery.img`
("CWM automade 14.01.2014", vendor generic MTK build, Android 4.0.4 base, kernel 3.4.39).
Flashable image: `cwm_MITO_T10.img` — 4,939,776 bytes, md5 `406e9dd9759a67dd466023b2f6f2d0bb`.

**Why CWM and not TWRP:** the source CWM is a 2014 MTK build aimed at Android 4.x, the same
era as this device's kernel 3.4.67. The TWRP 3.1.1 base is Android 7.1 and its binary expects
newer init/fs_mgr behaviour.

## What was changed

| Item | Source | Ported |
|---|---|---|
| Kernel | 3.4.39 vendor generic | stock MITO T10 3.4.67 zImage |
| Boot addresses | 0x10008000 / 0x11000000 / tags 0x10000100 | unchanged (already correct) |
| Pagesize | 2048 | unchanged |
| Ramdisk compression | gzip | gzip |
| fstab system/cache/data | `mmcblk0p6/p7/p8` | `mmcblk0p5/p6/p7` |
| fstab internal SD | `mmcblk0p9` | `mmcblk0p8` (fat partition) |
| ro.product.device/model | MTK / Full Android on Emulator | MITO_T10 / MITO T10 |
| ro.board.platform | unknown | mt6582 |
| Android release | 4.0.4 | 4.4.2 |

Partition numbers taken from `/proc/dumchar_info` read off the live device, not from a
scatter file or another device.

## Why the fstab uses raw block nodes

CWM has no `fs_mgr`, so the MTK by-name aliases `/emmc@android`, `/emmc@cache`,
`/emmc@usrdata` are meaningless to it. Those are resolved by Android's `fs_mgr` only.
CWM mounts `/dev/block/mmcblk0pN` directly. The by-name aliases in the stock fstab are for
Android, not for recovery.

## Verified

- Header: pagesize 2048, kernel 0x10008000, ramdisk 0x11000000, tags 0x10f00000, tags_offset 0x10000100
- 4,939,776 bytes, fits the 0x600000 recovery partition
- Kernel payload byte-identical to the stock MITO zImage
- Ramdisk gzip -> cpio round-trip, `/dev/block/mmcblk0p5/p6/p7`, `/dev/bootimg`, `MITO_T10` all present
- Zero `/emmc@` references left in the packed fstab

## Not verified — and one hard blocker

**The bootloader refuses to write the recovery partition.** Measured on the actual device:

```
fastboot flash recovery recovery.img
  FAILED (remote: 'partition 'recovery' not support flash')

fastboot flash boot boot.img
  Writing 'boot'  OKAY

fastboot flash logo logo.bin
  FAILED (remote: 'partition 'logo' not support flash')
```

`boot` is writable; `recovery` and `logo` are locked. This is a bootloader policy, not a bad
image. No image of any kind will flash to `recovery` until that policy changes.

The device also runs MediaTek Secure Boot: the stock recovery ships `sbchk`, `sec_chk.sh`
and `insmod /sec.ko`, and `sbchk` hashes `boot`, `recovery`, `system`, `uboot`, `logo` and
`SEC_RO` and writes `seccfg`.

To proceed you need to unlock `seccfg` (mtkclient: `python mtk.py da seccfg unlock`) before
any recovery can be installed.

## Recovery of a bricked boot partition

`fastboot flash boot` with the stock `boot.img` from the firmware dump restores it. Verified
working on this unit. Worst case, SP Flash Tool with the MITO scatter file.
