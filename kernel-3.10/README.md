# MITO T10 — Linux 3.10.57 kernel port

This directory carries the source-level port of the MITO T10 kernel from the
stock 3.4.67 binary-only zImage to a buildable Linux 3.10.57 tree.

> **Status:** builds and produces a structurally valid flashable boot image.
> **Not yet boot-tested on hardware.** See `PORTING.md` for the honest list of
> gaps (camera, touch, sensors).

## Quick start

```bash
git clone --depth 1 -b sprout/lp5.1 \
  https://github.com/ferhung/kernel_mtk.git mt6582-3.10

sh kernel-3.10/setup-port.sh mt6582-3.10
cd mt6582-3.10
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- mito_t10_defconfig
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- -j$(nproc) zImage
cd ..

python3 kernel-3.10/mk_bootimg.py \
  kernel-3.10/prebuilt/stock-boot.img \
  mt6582-3.10/arch/arm/boot/zImage \
  boot-new.img
```

Verified with `arm-linux-gnueabi-gcc` 13.3.0 on Ubuntu 24.04. The
[`build-kernel.yml`](../.github/workflows/build-kernel.yml) workflow runs the
same steps in CI and uploads `boot-mito-3.10.57.img` + `zImage-3.10.57`.

## Contents

| Path | Purpose |
|---|---|
| `PORTING.md` | Full reverse-engineering notes: panel params, MT8193 sequence, ABI change, toolchain fixes, open issues |
| `XDA-GUIDES.md` | Studied notes from two 2014 MT6582 ROM-porting guides and how they map to this work |
| `project/` | `arch/arm/mach-mt6582/mito_t10/` board directory (clean sources only) |
| `multibridge/` | MT8193 I2C LVDS bridge driver |
| `mito_t10_defconfig` | Kernel config for the board |
| `compiler-gcc13.h` | GCC 13 compatibility shim |
| `setup-port.sh` | Installs the port + toolchain fixes into a fresh base tree |
| `patch-toolchain.sh` | The toolchain fixes alone (used by `setup-port.sh`) |
| `mk_bootimg.py` | Swaps the zImage inside the stock boot.img, preserving the MTK headers and ramdisk |
| `prebuilt/stock-boot.img` | Original stock boot.img — the donor for the ramdisk |
| `prebuilt/boot-mito-3.10.57.img` | Locally built, verified flashable image |
| `prebuilt/zImage-3.10.57` | Locally built raw zImage |

## Flashing

`prebuilt/boot-mito-3.10.57.img` is a **boot** image, not recovery. Flash with
SP Flash Tool (Download Only, tick BOOT) or `fastboot flash boot`. Do **not**
flash it as recovery — this repo's working TWRP image is in `../prebuilt/`.
