
include $(srctree)/drivers/misc/mediatek/Makefile.custom

# Module project related part
#
# MITO T10 (MT6582 tablet)
#   - Panel : mr906 HD 1280x800 LVDS via MT8193 bridge
#   - Camera: GC2145 (2MP raw) + GC0328 (VGA yuv)
#
# Sensor drivers that are not populated on the MITO T10 are deliberately left
# out of this list so the project builds a minimal, auditable set.

ifneq ($(CONFIG_ARCH_MTK_PROJECT),)
ARCH_MTK_PROJECT := $(shell echo $(CONFIG_ARCH_MTK_PROJECT))
obj-y	+= core/
obj-y	+= compat.o
obj-y	+= partition/
obj-y	+= dct/dct/
endif

obj-y	+= lcm/
#obj-y	+=  hdmi/
obj-y	+=  camera/camera/
# Camera sensors on the MITO T10 are GC2145 (2MP raw) and GC0328 (VGA yuv).
# Neither driver exists in this tree nor in the 3.4.67 acer reference, so they
# must be supplied before camera support can be enabled:
#   obj-y	+=  imgsensor/gc2145_mipi_raw/
#   obj-y	+=  imgsensor/gc0328_mipi_yuv/
obj-y	+=  flashlight/constant_flashlight/
obj-y	+=  vibrator/
obj-y	+=  leds/
obj-y	+=  keypad/
obj-y	+=  sound/
obj-y	+=  accdet/
