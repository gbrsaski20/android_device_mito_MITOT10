# Kernel notes — MITO T10 (MT6582)

This is **not** a kernel source tree. The stock firmware dump contains only a prebuilt
`zImage`. There is no kernel source, no `.config`, and no `CONFIG_IKCONFIG` embedded in
the binary, so `extract-ikconfig` returns nothing. Everything below was read out of the
binary itself; nothing is inferred from other devices.

## Binary identity

| Field | Value |
|---|---|
| Path in repo | `kernel` (3,436,568 bytes) |
| Source file | `kernel` in firmware dump, MTK 512-byte header stripped |
| Image type | ARM zImage, self-extracting XZ (`ARM LZMA2`) |
| Version | `Linux version 3.4.67` |
| Build | `#1 SMP PREEMPT Tue Nov 18 21:16:34 HKT 2014` |
| Builder | `lwf@elinktek4` |
| Toolchain | `gcc version 4.7 (GCC)` |
| Decompressed size | 10,783,236 bytes |
| SHA-256 | `2e1fdfde13ad64d0f10bfd4123e764914a75c963065c42ac3ce9a1d14c09d9db` |

## Confirmed from strings in the binary

| Subsystem | Evidence | Count |
|---|---|---|
| SoC | `MT6582` | 130 refs |
| Display bridge | `MT8193` (LVDS, I2C) | 55 refs |
| LCM driver | `mr906_hd_boe_lvds_mt8193_lcm_drv` | 1 |
| Display | `mtkfb` | 100 refs |
| Storage | `mtk-msdc` (MSDC driver) | 4 refs |
| GPU | `mali` kernel driver | 801 refs |
| USB | `musb-hdrc`, `android_usb` | present |
| Thermal | `mtk_thermal`, `thermal_zone%d` | 53 refs |
| Watchdog | `mtk_wdt` | 25 refs |
| Bluetooth | `btif` stack | present |
| Partition naming | `/emmc@%s` | 1 |

The `/emmc@%s` format string is what creates the `emmc@android`, `emmc@cache`,
`emmc@usrdata`, `emmc@fat` device nodes the fstab mounts. This matches the stock 4.4.2
`fstab`, which also uses `/emmc@*` rather than `/dev/block/mmcblk0pN`.

## Not available

- **Kernel source.** Not in the dump. Building a kernel for this device requires the
  vendor source drop (MT6582 KK 3.4.67). Without it, `TARGET_PREBUILT_KERNEL` is the only
  option — which is what `BoardConfig.mk` does.
- **`.config`.** Not embedded; `CONFIG_IKCONFIG` is absent from the binary.
- **Module list.** No `/system/lib/modules` was inspected from the system image.

## Relevance to TWRP

TWRP reuses this exact kernel. That is why the port in `prebuilt/` swaps the ramdisk and
keeps the zImage — a recovery built against a different kernel would not bring up the
`mt8193` LVDS panel, `mtk-msdc` storage, or `mali`.

Two consequences worth knowing before flashing:

1. **No `/proc/config.gz`.** Do not expect to read the kernel config at runtime.
2. **Repacking the kernel is not possible** without the source. If a future TWRP needs a
   kernel patch (e.g. SELinux permissive, different LUN path), it has to be built from
   vendor source, not patched into this binary.
