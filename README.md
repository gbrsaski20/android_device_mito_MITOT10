# TWRP 3.1.1 port — MITO T10 (MT6582)

Ported from `TWRP311_Lenovo_A3500.img` (Lenovo A3500FL, **MT6582**, TWRP 3.1.1).
Flashable image: `prebuilt/twrp_MITO_T10.img` (md5 in `prebuilt/twrp_MITO_T10.img.md5`).

## Flashing

SP Flash Tool: load `MT6582_Android_scatter.txt`, **Download Only**, tick **RECOVERY** only,
point it at this image, download. Do not tick PRELOADER or UBOOT.

```
fastboot flash recovery twrp_MITO_T10.img
```

## Why the first attempt failed

The first port was built from `twrp-2.8.6.0-thunder_q45.img` (Qualcomm msm8960). It did not
boot. Two independent reasons:

1. **Kernel was wrong.** msm8960 cannot boot on MT6582. Fixed by using the stock MITO zImage.
2. **Ramdisk compression was wrong.** The MTK 3.4.67 kernel has no `CONFIG_RD_LZMA`, so an
   LZMA ramdisk (what that image used, and what the first port kept) fails to decompress.
   Stock MITO ramdisks and the A3500 TWRP are both **gzip**. This port uses gzip.

## What was changed from the A3500 image

| Item | Source (A3500FL) | Ported |
|---|---|---|
| Kernel | 3.4.67 MT6582 (no MT8193) | stock MITO 3.4.67 zImage (has MT8193) |
| Kernel/ramdisk addresses | 0x80008000 / 0x84000000 | 0x10008000 / 0x11000000 |
| tags_addr | 0x80000100 | 0x10000100 |
| Ramdisk compression | gzip | gzip (unchanged) |
| fstab | already `/emmc@*` | kept, plus `/internal_sd` at `/data/media`, dropped `/nvram` |
| ro.product.device | A3500FL | MITO_T10 |
| ro.product.model | A3500FL | MITO T10 |
| ro.product.brand/manufacturer | Lenovo | alps |
| ro.board.platform | mt6582 | mt6582 (unchanged) |
| Android release | 4.4.4 | 4.4.2 |

Ramdisk contents, TWRP 3.1.1 binary (`sbin/recovery`, 447,992 B), busybox and theme come from
the A3500 image.

## Verified

- Header: pagesize 2048, kernel 0x10008000, ramdisk 0x11000000, tags 0x10f00000, tags_offset 0x10000100
- Image 6,137,856 bytes, fits the 0x600000 (6,291,456 B) RECOVERY partition
- Kernel payload byte-identical to the stock MITO zImage
- Ramdisk: gzip -> cpio, 390 entries, full round-trip unpacked, `/emmc@android` and `MITO_T10` present
- MTK 512-byte `KERNEL` / `RECOVERY` headers intact

## Not verified

- **Never flashed on hardware.** Boot, touch, display rotation and USB/MTP are all untested.
- Theme is 480x800 portrait; panel is 1280x800 landscape. TWRP 3.1.1 scales via its resolution
  tag, but the layout may look stretched.
- `/emmc@*` nodes depend on the MTK kernel creating them (`/emmc@%s` exists in the stock kernel).

Recovery: reflash the stock `recovery.img` from the firmware dump with SP Flash Tool.
