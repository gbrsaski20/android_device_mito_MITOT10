# CWM port — MITO T10 (MT6582)

Image: `prebuilt/cwm_MITO_T10.img` — 4,937,728 bytes, md5 `152dabb5de0744a2e3db5d865b4e61af`
Source: `C:\Users\Administrator\Downloads\recovery\recovery.img`
("CWM automade 14.01.2014", vendor MTK, Android 4.0.4 base, kernel 3.4.39)

## Method: minimal diff, no ramdisk repack

The first build rebuilt the whole ramdisk from an extracted tree. That was wrong — it
re-packaged 227 entries through my own writer and lost fidelity. The working approach is the
one that was proven on this device before: **replace the kernel, leave the ramdisk alone.**

This build touches exactly two things:

1. **Kernel** — stock MITO T10 3.4.67 zImage replaces the 3.4.39 vendor kernel.
   The CWM boot header already used `0x10008000` / `0x11000000` / tags `0x10f00000`,
   so no address retargeting was needed.
2. **Four partition numbers inside the original cpio** — patched in place, same byte length,
   nothing else re-serialised.

| fstab entry | CWM original | MITO T10 |
|---|---|---|
| /system | `mmcblk0p6` | `mmcblk0p5` |
| /cache | `mmcblk0p7` | `mmcblk0p6` |
| /data | `mmcblk0p8` | `mmcblk0p7` |
| /emmc (fat) | `mmcblk0p9` | `mmcblk0p8` |

Numbers come from `/proc/dumchar_info` read off the live device.

Renumbering had to be done in two passes (via placeholders) because p6→p5, p7→p6, p8→p7
chain, and a naive sequential replace corrupts the result.

## Verified

- Ramdisk cpio: **227 entries, same as the original, 0 byte size difference**
- Only the four partition numbers differ inside the cpio
- Header: pagesize 2048, kernel 0x10008000, ramdisk 0x11000000, tags 0x10f00000
- 4,937,728 bytes, fits the 0x600000 recovery partition
- Kernel payload is the stock MITO zImage (MTK `KERNEL` header re-added by the packer)

## Why earlier attempts failed

Not the compression, not the partition table, not a locked partition.

`fastboot flash recovery` returns `partition 'recovery' not support flash` because fastboot
routes through LK, which whitelists writable partitions — `boot` is allowed, `recovery` is
not. **SP Flash Tool bypasses LK entirely** (BROM/DA path) and can write recovery fine.
So the earlier conclusion that recovery was "locked" was wrong for the SPFT path.

Also note: the stock `boot.img` and `recovery.img` contain a **byte-identical kernel**
(`sha256 2e1fdfde13ad64d0f10bfd4123e764914a75c963065c42ac3ce9a1d14c09d9db`). The stock
recovery is not special-cased at the kernel level.

## Flashing

SP Flash Tool, MITO scatter, Download Only, **RECOVERY only**. Do not tick PRELOADER.
Then power on with **Volume UP held** — LK only enters recovery on the key combo or a valid
`boot-recovery` BCB in `misc`, and the key combo is the reliable path on MTK 4.4.2.

## Still unverified

Never booted on hardware yet. Touch, display orientation and mount behaviour are untested.
