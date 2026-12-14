#!/bin/sh
# Install the MITO T10 port into a fresh Linux 3.10.108 MT6582 tree.
#
# Usage:
#   sh /path/to/kernel-3.10.108/setup-port.sh /path/to/mt6582-3.10
#
# Base tree: https://github.com/DeVviL/android_kernel_mediatek_giraffe  branch lineage-14.1
set -e

PORT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
TREE=${1:-.}
cd "$TREE"

[ -f arch/arm/mach-mt6582/Makefile ] || { echo "not a MT6582 3.10 tree: $TREE" >&2; exit 1; }

# Board directory. The base tree's mach-mt6582/Makefile pulls it in via
# ARCH_MTK_PROJECT, which mito_t10_defconfig sets to mito_t10.
mkdir -p arch/arm/mach-mt6582/mito_t10
cp -a "$PORT"/project/. arch/arm/mach-mt6582/mito_t10/

# MT8193 LVDS bridge driver.
mkdir -p drivers/misc/mediatek/multibridge
cp -a "$PORT"/multibridge/. drivers/misc/mediatek/multibridge/

# Wire it into the mediatek driver menu / build.
grep -q 'multibridge/Kconfig' drivers/misc/mediatek/Kconfig || \
  sed -i '/source "drivers\/misc\/mediatek\/Kconfig.drivers"/a source "drivers/misc/mediatek/multibridge/Kconfig"' \
    drivers/misc/mediatek/Kconfig
grep -q 'obj-.*multibridge/' drivers/misc/mediatek/Makefile || \
  sed -i '/video\//a obj-$(CONFIG_MTK_MULTIBRIDGE_SUPPORT)\t+= multibridge/' \
    drivers/misc/mediatek/Makefile

# Defconfig.
cp "$PORT/mito_t10_defconfig" arch/arm/configs/mito_t10_defconfig

# All base-tree patches (toolchain, GPIO ATAG, headers, sensor defines).
sh "$PORT/patch-base.sh"

echo "MITO T10 port installed into $TREE"
