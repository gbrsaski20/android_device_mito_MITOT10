#!/bin/sh
# All patches that must be applied to the pristine 3.10.108 giraffe tree
# after setup-port.sh has copied the MITO board directory.
set -e
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

# GCC >= 11 toolchain fixes.
sh "$HERE/patch-toolchain.sh"

# GPIO-usage ATAG mechanism (present in 3.10.57, absent in giraffe).
sh "$HERE/patch-gpio-atag.sh"

# Header still included by mito_t10/vibrator/cust_vibrator.c.
cp "$HERE/mt_vibrator_cust.h" arch/arm/mach-mt6582/include/mach/mt_vibrator_cust.h

# MITO sensor names absent from the giraffe imgsensor header.
python3 - <<'PY'
p='drivers/misc/mediatek/imgsensor/inc/kd_imgsensor.h'
s=open(p).read()
defs={
 'SENSOR_DRVNAME_HI258_MIPI_YUV':'"hi258mipiyuv"',
 'SENSOR_DRVNAME_OV2680_MIPI_RAW_KAIMUJIN':'"ov2680mipirawkaimujin"',
 'SENSOR_DRVNAME_OV5648_MIPI_RAW_TRULY':'"ov5648mipitruly"',
}
miss=['#define %s\t%s'%(k,v) for k,v in defs.items() if ('#define '+k) not in s]
if miss:
    i=s.rfind('#endif')
    assert i>0
    s=s[:i]+'/* MITO T10 sensor names absent in the 3.10.108 giraffe base */\n'+"\n".join(miss)+'\n\n'+s[i:]
    open(p,'w').write(s)
    print('added %d sensor defines'%len(miss))
PY
echo "base patches applied"
