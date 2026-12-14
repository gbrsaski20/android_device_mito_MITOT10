# TWRP 3.1.1 — MITO T10 (MT6582) — WORKING

> **Kernel source port:** [`kernel-3.10/`](kernel-3.10/) contains a buildable
> Linux 3.10.57 port (CI workflow included), plus studied notes from two XDA
> MT6582 porting guides. The stock 3.4.67 prebuilt kernel described below is
> still the one used by the working TWRP/recovery images.

Flashable image: `prebuilt/twrp_MITO_T10.img`
MD5: `ab49b8ea1b68410f71e460d566e97575`
Size: `6,137,856` bytes (fits the `0x600000` RECOVERY partition)

**Confirmed booting on real hardware** — displays upright portrait, touch accurate, partitions mount.

## Flashing

SP Flash Tool: load `MT6582_Android_scatter.txt`, **Download Only**, tick **RECOVERY** only,
point it at this image, download. Do **not** tick PRELOADER or UBOOT.

Entering recovery on this device: hold **Volume Up** at power on, or pick `[Recovery Mode]`
from the LK `Select Boot Mode` menu.

## Base image and what was changed

Base: `TWRP311_Lenovo_A3500.img` (Lenovo A3500FL — **MT6582**, TWRP 3.1.1, gzip ramdisk).

| Item | Source (A3500FL) | Ported |
|---|---|---|
| Kernel | 3.4.67 MT6582, no MT8193 | stock MITO 3.4.67 zImage (has MT8193) |
| Kernel / ramdisk addresses | 0x80008000 / 0x84000000 | 0x10008000 / 0x11000000 |
| tags_addr | 0x80000100 | 0x10000100 |
| Ramdisk compression | gzip | gzip (unchanged) |
| fstab | `/emmc@*` aliases | raw `mmcblk0pN`, see table below |
| ro.product.device / model | A3500FL | MITO_T10 / MITO T10 |

Kernel payload is byte-identical to the stock MITO zImage (`extracted/kernel_mito_zimage_only`).
The MTK 512-byte `KERNEL` and `RECOVERY` headers are intact.

### Why the first attempt failed

The very first port was built from `twrp-2.8.6.0-thunder_q45.img` (Qualcomm msm8960) and did not
boot. Two independent reasons:

1. **Kernel was wrong.** msm8960 cannot boot on MT6582. Fixed by using the stock MITO zImage.
2. **Ramdisk compression was wrong.** The MTK 3.4.67 kernel has no `CONFIG_RD_LZMA`, so an LZMA
   ramdisk fails to decompress. Stock MITO ramdisks and the A3500 TWRP are both **gzip**.

## Partition map (verified against `/proc/dumchar_info` and the scatter file)

| Mount | Device |
|---|---|
| `/system` | `/dev/block/mmcblk0p5` |
| `/cache` | `/dev/block/mmcblk0p6` |
| `/data` | `/dev/block/mmcblk0p7` |
| `/sdcard` (internal, FAT) | `/dev/block/mmcblk0p8` |
| `/boot` | `/dev/bootimg` |
| `/recovery` | `/dev/recovery` |
| `/misc` | `/dev/misc` |
| `/nvram` | `/dev/nvram` |
| `/protect_f` | `/dev/block/mmcblk0p2` |
| `/protect_s` | `/dev/block/mmcblk0p3` |

Do **not** wipe `/nvram`, `/protect_f`, `/protect_s` — IMEI and radio data live there.

## Display rotation — why stock TWRP is sideways

The panel is natively **800x480 landscape**. Android corrects this with `ro.sf.hwrotation=90`,
read by SurfaceFlinger. TWRP 3.1.1 minui has **no rotation support** at all — the
`sbin/libminuitwrp.so` in this build has no `gr_rotate` symbol, and neither `ro.sf.hwrotation`
nor `TARGET_RECOVERY_DEFAULT_ROTATION` is consulted at runtime. `lk.bin` is not involved; the LK
boot menu is landscape only because the panel is.

So the fix had to be binary patches inside `sbin/libminuitwrp.so`:

| Patch | Location | Effect |
|---|---|---|
| Swap framebuffer width/height + row_bytes after fb init | helper at `0x230c0`, called from `0xbc60` | logical surface becomes 480x800 |
| Transposed blit loops (4-byte and 2-byte pixel paths) | helper at `0x230d4`, called from `0xbe40` and `0xbe64` | draws rotated into the real framebuffer |

## Touch — the bug that cost two builds

Touch raw coordinates on this panel are **already portrait**, so rotating the display must
**not** also rotate touch. `ev_dispatch` scales raw touch to screen size in the block
`0xde3a .. 0xde74`. Keep it as the stock direct mapping:

```
x_out = scaled(raw_x)
y_out = scaled(raw_y)
```

The first touch-fix attempt restored only `0xde3a .. 0xde6e`, which cut off the function
epilogue `pop.w {r4, r5, r6, r7, r8, pc}` at `0xde6e`. `ev_dispatch` then returned into garbage,
and **every single touch restarted TWRP back to the splash screen.**

**Rule for patching this library:** a restored range must include the epilogue and the alignment
nop after it. Disassemble the patched range with a Thumb disassembler before flashing, and diff
the result against the source image to prove only the intended bytes moved.

## Verified on hardware

- Boots, displays upright portrait, touch accurate
- `/system`, `/cache`, `/data`, internal SD mount
- Kernel byte-identical to stock MITO zImage
- 391 CPIO entries, no duplicate names
- Diff vs the portrait base image: 49 bytes, all inside `0xde3a..0xde74`

## Recovery from a bad flash

Reflash the stock `recovery.img` from the firmware dump with SP Flash Tool. Recovery and boot
partitions can also be written through fastboot (`fastboot flash boot`) — but note this LK
rejects `fastboot flash recovery` ("partition 'recovery' not support flash"), so use SP Flash
Tool for recovery.
