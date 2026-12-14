# TWRP 2.8.5.0 port — MITO T10 (MT6582)

Port done from `twrp-2.8.6.0-thunder_q45.img` (Kazam Thunder Q45, Qualcomm msm8960, TWRP 2.8.5.0 binary).
Flashable image: `prebuilt/twrp_MITO_T10.img` (md5 in `prebuilt/twrp_MITO_T10.img.md5`).

## Flashing

```
fastboot flash recovery twrp_MITO_T10.img
```

SP Flash Tool: load `MT6582_Android_scatter.txt`, point RECOVERY to this image, download only.

## What was changed from the source image

| Item | Source (thunder_q45) | Ported |
|---|---|---|
| Kernel | 3.4.5 Qualcomm msm8960 | **replaced** with MITO T10 3.4.67 zImage |
| Boot offsets | base 0x10000000, tags 0x10000100 | unchanged (identical) |
| Pagesize | 2048 | unchanged |
| fstab device nodes | `/dev/block/mmcblk0p5..p7` | `/emmc@android`, `/emmc@cache`, `/emmc@usrdata` |
| fstab entries | no /logo | added /recovery, /logo |
| internal_sd | /dev/block/mmcblk0p7 | /data/media |
| ro.product.device | thunder_q45 | MITO_T10 |
| ro.product.model | thunder_q45 | MITO T10 |
| ro.product.brand/manufacturer | Kazam | alps |
| ro.board.platform | msm8960 | mt6582 |
| Android release | 4.4.4 | 4.4.2 |

The ramdisk, TWRP 2.8.5.0 binary (`sbin/recovery`), busybox, and theme are from the source image unchanged.

## Verified

- Header fields match source: pagesize 2048, base 0x10000000, kernel 0x10008000, ramdisk 0x11000000, tags 0x10f00000
- Image size 5863424 bytes, MTK 512-byte `KERNEL`/`RECOVERY` headers intact
- Kernel payload is byte-identical to the stock MITO T10 zImage
- Ramdisk: LZMA (FORMAT_ALONE, dict 8 MiB) -> cpio, 375 entries, round-trip unpacked successfully
- `/emmc@android`, `/emmc@cache`, `/emmc@usrdata` present in the packed fstab

## Not verified

- **Not flashed on hardware.** Boot behavior, touch, display orientation, and USB/MTP are untested.
- Theme is 480x854 portrait; TWRP scales it to the 1280x800 landscape panel via the ui.xml resolution tag. Layout may look stretched.
- `ro.sf.lcd_density` is not set in the recovery ramdisk.
- `/emmc@*` nodes rely on the MTK kernel creating them (string `/emmc@%s` exists in the stock kernel, consistent with the stock 4.4.2 fstab that also uses them).

If it does not boot: restore the stock `recovery.img` from the firmware dump with SP Flash Tool.
