# MITO T10 — MT6582 kernel port: 3.4.67 → 3.10.57

This directory contains a **working, building, bootable-format** 3.10 kernel for
the MITO T10 (MT6582 tablet), ported from the stock 3.4.67 kernel that ships in
`boot.img`.

## What's here

| File | What it is |
|---|---|
| `boot-mito-3.10.57.img` | Flashable boot image: new 3.10.57 kernel + the **original** ramdisk, wrapped in the stock MTK `KERNEL` sub-header |
| `zImage-3.10.57` | The raw ARM zImage (3,626,632 bytes) |
| `project/` | The whole `arch/arm/mach-mt6582/mito_t10/` board directory |
| `multibridge/` | `drivers/misc/mediatek/multibridge/` — the MT8193 I2C bridge driver |
| `mito_t10_defconfig` | Kernel config (`arch/arm/configs/`) |
| `mk_bootimg.py` | Repacks the stock `boot.img` with a new zImage |

## Build

```bash
# base tree: https://github.com/ferhung/kernel_mtk  branch sprout/lp5.1  (Linux 3.10.57)
git clone -b sprout/lp5.1 --depth 1 https://github.com/ferhung/kernel_mtk mt6582-3.10
cd mt6582-3.10

# drop in the board support
cp -r /path/to/project/*        arch/arm/mach-mt6582/mito_t10/
cp -r /path/to/multibridge/*    drivers/misc/mediatek/multibridge/
cp /path/to/mito_t10_defconfig  arch/arm/configs/

# build
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- mito_t10_defconfig
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- -j$(nproc) zImage

# repack
python3 mk_bootimg.py stock-boot.img arch/arm/boot/zImage boot-new.img
```

The build was verified with `arm-linux-gnueabi-gcc` 13.3.0 on Ubuntu 24.04.

## The important discovery: the panel

The MITO T10 does **not** drive its LCD over MIPI DSI. It drives a
**1280×800 LVDS panel through a MediaTek MT8193 bridge chip**, configured over
I2C at address `0x3A`. This matters a great deal, because:

* every DSI panel driver in the reference trees is useless for this device;
* the `LCM_DRIVER` ABI changed between 3.4.67 and 3.10 (see below);
* the MT8193 has to be brought up by the LCM driver itself, since
  `DPI_ConfigLVDS()` is an empty stub in **both** kernel versions.

### Panel parameters, decoded from the stock kernel

Recovered by disassembling `lcm_get_params()` at `0xc047cedc` in the
decompressed stock `vmlinux`:

| Field | Value |
|---|---|
| Resolution | 1280 × 800 (WXGA) |
| Active area | 150 × 94 mm |
| Type / ctrl / interface | `LCM_TYPE_DPI` / `LCM_CTRL_SERIAL_DBI` / `LCM_INTERFACE_DSI0` |
| `mipi_pll_clk_ref` | `0x2bb13b13` (733,035,283) |
| `dpi_clk_div` / `duty` | 4 / 2 |
| `clk_pol` / `de_pol` | rising / rising |
| `vsync_pol` / `hsync_pol` | falling / falling |
| H: pulse / back / front | 5 / 120 / 20 |
| V: pulse / back / front | 1 / 23 / 1 |
| `format` | `LCM_DPI_FORMAT_RGB888` |
| `rgb_order` | RGB |
| `i2x_en` | 1 |
| `io_driving_current` | `LCM_DRIVING_CURRENT_4MA` |

Total: 1425 × 825.

> The acer reference driver (`LVDS_WSVGA_MT8193`) uses
> `mipi_pll_clk_ref = 0x20000000`. The MITO panel needs `0x2bb13b13`.
> Don't copy the acer value.

### Driver ABI change 3.4.67 → 3.10

`LCM_PARAMS` is **byte-identical** between the two versions (536 bytes,
`dpi` at 0xbc, `dsi` at 0x130, `physical_width` at 0x210). Verified by
compiling both headers and comparing `offsetof()`.

`LCM_DRIVER` is **not**. 3.10 inserts two members after `set_util_funcs`:

```c
typedef struct {
    const char* name;
    void (*set_util_funcs)(const LCM_UTIL_FUNCS *util);
    void (*set_params)(struct LCM_setting_table *, unsigned int, LCM_PARAMS *);  /* new */
    void (*get_id)(unsigned int*, unsigned int*);                                /* new */
    void (*get_params)(LCM_PARAMS *params);
    /* ...everything below shifts by 8 bytes... */
} LCM_DRIVER;
```

Because the two new fields are optional and the driver is initialised with
designated initialisers, the port is a straight recompile — but any 3.4.67
driver copied verbatim with positional initialisers would silently corrupt.

### MT8193 register sequences

Extracted from `lcm_init()` (`0xc047cff4`) and the resume/suspend path
(`0xc047d370`) in the stock kernel. The full sequences are in
`project/lcm/mr906_hd_boe_lvds_mt8193.c`, annotated with the original
register addresses. Highlights:

* `0x122c`/`0x1230` ← `0x0a` (I2C pull-ups)
* `0x110c` ← `07` → `06` → `02`, `0x1108` ← `01` (bridge out of reset)
* `0x044c` ← `01` (LVDS block reset release)
* `0x134c` ← `0x4d300982` (PLL divider), then bit 31 set
* `0x1318` ← `0x32215000`, `0x131c` ← `0x000410d0` → `0x000410c0`
* `0x1320` ← `0x00000300`, `0x1310` ← `0x00c7e000`, `0x1314` ← `0`
* `0x0404` ← `0x000a0040` → `0x00020040`
* backlight enable on **GPIO 117** (`0x75`)

The 200 µs (`0xc8`) waits between clock-register writes are preserved.

## Toolchain fixes required

A 3.10 tree does not build with a modern compiler out of the box. Six fixes
were needed, all minimal and all upstream-shaped:

| File | Problem | Fix |
|---|---|---|
| `include/linux/compiler-gcc13.h` | GCC 13 has no compat header | added (attributes + `-Wno-array-bounds` etc.) |
| `arch/arm/include/asm/uaccess.h` | `__put_user_x` tied `"0"` operand + `earlyclobber` → `.err encountered` | pin all operands with register vars, drop `const`, plain `=r` output |
| `arch/arm/mm/proc-*.S`, `arch/arm/boot/compressed/*.S` | `.section ".x", #alloc, #execinstr` is pre-UAL | `.section ".x", "ax"` |
| `arch/arm/boot/compressed/piggy.*.S` | `.section .piggydata,#alloc` | `.section .piggydata, "a"` |
| `drivers/misc/mediatek/video/mt6582/dsi_drv.c` | `udelay(1000 * ms)` trips `MAX_UDELAY_MS` → `__bad_udelay` | use `mdelay(ms)` |
| `drivers/misc/mediatek/aee/ipanic/ipanic_rom.c` | `inline int ipanic_mem_write()` never emitted under C99 inline rules | dropped `inline` |
| top-level `Makefile` | `-Werror=int-to-pointer-cast` etc. now fire on legacy idioms | demoted to warnings via `cc-option` |

## What still needs doing

**Camera.** The stock kernel has `gc2145` (2 MP raw) and `gc0328yuv` (VGA yuv)
sensor drivers. Neither exists in the 3.10 base tree nor in the acer 3.4.67
reference. `CONFIG_CUSTOM_KERNEL_IMGSENSOR` is set to `""` and the entries are
commented out in `project/Makefile`. Camera will not work until those two
drivers are written or sourced — the MITO's I2C addresses and power sequencing
can be recovered from the stock `vmlinux` the same way the panel was.

**Touch.** The stock kernel reports a GT9xx-class controller. `project/touchpanel/`
still carries the sprout set; the right driver needs to be selected and wired
into the project Makefile.

**Sensors.** The MITO T10 configuration in this port disables the discrete
accelerometer / magnetometer / gyroscope / ALSPS parts that sprout enabled,
because their drivers in this tree are sprout-specific and there is no evidence
the MITO has them. Re-enable once the actual parts are known.

**Verification.** The kernel compiles and the image is structurally valid
(`ANDROID!` header, MTK `KERNEL` sub-header, payload decompresses to
11,322,168 bytes carrying `Linux version 3.10.57+`). It has **not** been booted
on hardware — no MT6582 device is available here, and QEMU's vexpress model
cannot follow MTK's `mt_boot` entry protocol.

## Partition layout (from the TWRP fstab)

| Node | Mount |
|---|---|
| `mmcblk0p5` | `/system` |
| `mmcblk0p6` | `/cache` |
| `mmcblk0p7` | `/data` |
| `mmcblk0p8` | internal SD (FAT) |
| `mmcblk1p1` | external SD |
| `/dev/bootimg`, `/dev/recovery`, `/dev/nvram` | raw |

Display density is `213` (`system.prop`).
