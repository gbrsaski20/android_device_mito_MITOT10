# MITO T10 kernel 3.10.108 port

This directory contains the Linux **3.10.108** port for the MITO T10 (MT6582,
1280x800 LVDS panel via MT8193 bridge). It is an alternative to the 3.10.57
port in `kernel-3.10/`.

## Important: what 3.10.108 does and does not change

3.10.108 (`NAME = END-OF-LIFE`, released 2017-11-04) is the final LTS point
release of the 3.10 series. Moving 3.10.57 -> 3.10.108 brings roughly 51
bug/security-fix releases. It does **not** by itself enable newer Android.

For reference, the Lenovo A6000 that runs Android 10/11 uses a 3.10.108
kernel too — but the A6000 is a **Snapdragon 410 / MSM8916** device. Its
capability comes from the Qualcomm stack and community HAL work, not from the
kernel version number. Android compatibility here is governed by the vendor
blobs in `/system`, ramdisk/init/SELinux, and the display/touch/camera drivers.

Our ViperOS 3.1.1 (Android 7.1.2) port in `rom-port/` is already newer than
the A6000's official Android 5.1.

## Base tree

```
https://github.com/DeVviL/android_kernel_mediatek_giraffe
branch: lineage-14.1
Makefile: VERSION 3 / PATCHLEVEL 10 / SUBLEVEL 108 / EXTRAVERSION -xDev-
```

This base was chosen because it is MT6582, 3.10.108, and targets Android 7.1
(lineage-14.1), matching the ViperOS 7.1.2 ROM already ported.

## Build

```
git clone --depth 1 -b lineage-14.1 \
  https://github.com/DeVviL/android_kernel_mediatek_giraffe.git mt6582-3.10
sh kernel-3.10.108/setup-port.sh /path/to/mt6582-3.10
cd /path/to/mt6582-3.10
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- mito_t10_defconfig
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- -j$(nproc) zImage
python3 kernel-3.10.108/mk_bootimg.py \
  kernel-3.10.108/prebuilt/stock-boot.img \
  arch/arm/boot/zImage boot-mito-3.10.108.img
```

GCC 13 is required for the toolchain patches to be relevant. CI runs the same
steps in `.github/workflows/build-kernel-310108.yml`.

## Prebuilt artifacts

```
prebuilt/stock-boot.img          stock MITO T10 boot image (donor)
prebuilt/zImage-3.10.108         built from this port, GCC 13.3.0
prebuilt/boot-mito-3.10.108.img  stock ramdisk + new 3.10.108 kernel
```

Banner in `vmlinux`:
```
Linux version 3.10.108-xDev--g6e398bfb-dirty (gcc version 13.3.0 ...)
```

## What had to be adapted from the 3.10.57 port

See `PORTING.md`. Short version: the giraffe base is a different MediaTek BSP
generation, so the board data, GPIO ATAG mechanism, battery profile types,
speaker implementation, and partition symbols all needed shims.

## Known limitations

- **Camera**: `CONFIG_CUSTOM_KERNEL_IMGSENSOR=""`. MITO's GC2145/GC0328
  drivers are not present in this base; camera is not expected to work.
- **Sensors**: giraffe-only accelerometer/ALSPS/magnetometer drivers are
  disabled because their board-specific `*_get_cust_*_hw` functions are absent.
- **Audio**: uses the base 3.10.108 speaker implementation rather than MITO's
  AW8155 ops-struct driver.
- **GPIO**: the ATAG mechanism was ported from 3.10.57, but EINT defaults in
  `compat.c` are fallback values; touch EINT may need adjustment on hardware.
- **Untested**: neither kernel nor ROM has been flashed on real MITO T10
  hardware. Always keep the stock `boot.img` backup.
