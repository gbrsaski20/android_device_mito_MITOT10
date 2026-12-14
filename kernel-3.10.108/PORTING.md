# Porting notes: 3.10.57 port -> 3.10.108 base

This documents the differences encountered when moving the MITO T10 port from
the `ferhung/kernel_mtk` `sprout/lp5.1` (3.10.57) base to the
`DeVviL/android_kernel_mediatek_giraffe` `lineage-14.1` (3.10.108) base.

The board-specific material (`project/`, `multibridge/`) is largely reusable;
the surrounding BSP is not. The giraffe tree is a later MediaTek BSP generation
with different conventions, so the following adaptations were required.

## 1. Build integration

- The 3.10.57 `Makefile` hook was `obj-y += video/`; giraffe uses
  `obj-$(CONFIG_MTK_VIDEO) += video/`. `setup-port.sh` inserts the
  `multibridge` object after the first `video/` line.
- `CONFIG_MTK_MULTIBRIDGE_SUPPORT` already exists in the giraffe
  `Kconfig.drivers`, so only the `mt8193` sub-Kconfig needs sourcing.

## 2. GPIO usage mechanism

3.10.57 carries `struct _gpio_usage` in `include/mach/gpio_usage_para.h`, an
`ATAG_GPIO_USAGE_TAG` (0x41000819) field in `struct tag`, and a parser in
`mt_devs.c`. None of this exists in giraffe, whose `cust_gpio_usage.h` uses
plain compile-time `#define GPIO_*` macros.

`patch-gpio-atag.sh` ports the full mechanism so MITO's `gpio_usage->*`
macros still resolve against values supplied by the bootloader. Three FDD-band
GPIO macros were made constant because giraffe's `mt_gpio_debug.c` uses them in
a static initializer (MITO is not using FDD band detection).

## 3. Headers missing from the base

Copied into the tree by `patch-base.sh` / shipped in `project/`:

| Header | Purpose |
|---|---|
| `gpio_usage_para.h` | `_gpio_usage` struct definition |
| `mt_vibrator_cust.h` | vibrator data struct used by `cust_vibrator.c` |
| `cust_pmic.h` | low-battery thresholds expected by `battery_meter.c` |

Three sensor name defines (`SENSOR_DRVNAME_HI258_MIPI_YUV`,
`SENSOR_DRVNAME_OV2680_MIPI_RAW_KAIMUJIN`,
`SENSOR_DRVNAME_OV5648_MIPI_RAW_TRULY`) are appended to the base
`kd_imgsensor.h`.

## 4. Battery profile types

In 3.10.57 `BATTERY_PROFILE_STRUC` / `R_PROFILE_STRUC` were global in
`include/mach/battery_meter.h`; in giraffe they live in the board's
`cust_battery_meter_table.h`. The typedefs and the `PROFILE_TEMPERATURE` enum
were added to MITO's table header, plus a `battery_profile_temperature[]`
array the 3.10.108 driver dereferences.

## 5. Audio

MITO's `yusu_android_speaker.h` declares a `loudspeaker_amp_operations`
function-pointer table and `AudDrv_Kernel.c` calls through `spk_amp_fops`.
Giraffe's `AudDrv_Kernel.c` calls plain `Speaker_Init()` / `Sound_Speaker_*()`
functions. The port therefore uses the giraffe `yusu_android_speaker.{c,h}`
and does not build the MITO `aw8155`/`pmic` speaker objects.

## 6. Partition symbols

Giraffe's `include/mach/partition_define.h` declares `PartInfo`,
`PART_NUM`, and `MBR_START_ADDRESS_BYTE` as extern variables (3.10.57 used
macros/arrays). `project/partition/mito_partinfo.c` defines
`MBR_START_ADDRESS_BYTE = 6144 * 1024` (MITO value, vs giraffe's 12288 KiB).
`PartInfo` itself comes from the base `dum-char` driver, so
`CONFIG_MTK_DUM_CHAR` must stay enabled.

## 7. Defconfig

The 3.10.57 defconfig could not be reused wholesale — it produced dozens of
link errors because the 3.10.108 drivers expect different feature toggles.
`mito_t10_defconfig` is now derived from giraffe's `zera_defconfig` with only
the MITO-specific overrides:

```
CONFIG_ARCH_MTK_PROJECT="mito_t10"
CONFIG_CUSTOM_KERNEL_LCM="mr906_hd_boe_lvds_mt8193"
CONFIG_LCM_WIDTH="1280"
CONFIG_LCM_HEIGHT="800"
CONFIG_MTK_MULTIBRIDGE_SUPPORT=y
```

Disabled to avoid unresolved symbols for hardware MITO does not carry:
`CONFIG_EXT3_FS`, `CONFIG_EXT4_FS_POSIX_ACL`, `CONFIG_IOSCHED_ROW`,
`CONFIG_MTK_NFC`, `CONFIG_NFC_MT6605`, `CONFIG_MTK_TMD2772_AUTO`,
`CONFIG_MTK_MMC3516X_AUTO`, `CONFIG_MTK_ST480_AUTO`,
`CONFIG_MTK_KXCJK_1013_AUTO`, `CONFIG_MTK_LIS3DH_AUTO`, and
`CONFIG_CUSTOM_KERNEL_IMGSENSOR=""`.

## 8. Compatibility shims

`project/compat.c` defines symbols owned by the 3.10.57 `eint.c`/ATAG path:
`cust_eint_touch_panel`, `cust_eint_als`, `cust_eint_chr_stat`,
`cust_eint_gse_1/2`, `cust_eint_accdet`, `cust_eint_mt6323_pmic`,
`vibrator_cust_data_fromtag`, and `g_para_version`. EINT defaults are
fallbacks; the bootloader ATAG values used by 3.10.57 are not parsed here.

## Verification

Clean-tree reproduction (clone -> `setup-port.sh` -> defconfig -> `make zImage`)
succeeds with GCC 13.3.0. The built kernel reports:

```
Linux version 3.10.108-xDev--g6e398bfb-dirty (gcc version 13.3.0 ...)
```

`boot-mito-3.10.108.img` passes byte-for-byte kernel payload verification
against the built `zImage`.

## Still required on hardware

- Verify touch EINT and panel orientation.
- Camera needs GC2145/GC0328 drivers plus vendor blobs from a stock MITO
  `/system` dump.
- Confirm the audio path with the base speaker implementation.
