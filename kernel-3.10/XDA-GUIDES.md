# XDA MT6582 porting guides — studied notes

Two community guides were read alongside the kernel port in this directory.
Both target **ROM-level** porting (swapping vendor blobs between MT6582 phones),
not kernel source porting — but they explain several symptoms the kernel port
will hit, and they confirm why the stock ramdisk was preserved here.

## Sources

1. [Porting tutorial for MT6582 to MT6582](https://xdaforums.com/t/porting-turtorial-for-mt6582-to-mt6582.2859897/)
   — A.S.Noman Khan, 2014-08-27.
2. [Guide: how to port ROMs to all MT6582 phones](https://xdaforums.com/t/guide-mt6582-how-to-port-roms-to-all-mt6582-phones.2809088/)
   — Forever Alone, 2014-07-08.

## What the guides actually say

The method is the same in both: keep the **target device's boot.img** and
replace hardware-dependent `/system` files with the target's stock versions.

| Area | Files copied from stock ROM into port ROM |
|---|---|
| Storage | `system/bin/vold`, `system/etc/vold.fstab`, `system/etc/vold.fstab.nand` |
| Camera | `system/lib/libcamdrv.so`, `libcamalgo.so`, `libcameracustom.so`, `libdpframework.so`, `libcameraservice.so`, `system/lib/hw/camera.default.so`, camera permissions XML |
| Audio | `system/lib/libaudio.primary.default.so`, all `libaudio*` files |
| Display/GPU | `system/lib/egl/` |
| Sensors | `system/lib/libsensorservice.so`, `system/xbin/libmnlp_mt65xx` |
| Video | `system/lib/libvcodecdrv.so`, `system/lib/libsync.so` |
| Radio/APN | `system/etc/apns-conf.xml`, `system/etc/bluetooth/`, `system/etc/wifi/` |
| Input | `system/usr/keylayout/` |
| Vendor | `system/vendor/` |

KitKat builds additionally need `system/bin/pq` and `system/etc/firmware/`.
Guide 2 lists the same set more compactly and notes the boot.img **must** be
replaced; it also gives `ro.sf.hwrotation=180` for a 180°-rotated screen.

Guide 1 adds a camera-specific fix: unpack both boot images, compare the
`# Camera` block in `init.rc`, and copy missing `chmod`/`chown` lines for
`/dev/camera-sysram`, `/dev/camera-isp`, `/dev/kd_camera_hw`,
`/dev/CAM_CAL_DRV`, etc. It also maps symptoms to files:

| Symptom | Guide's fix |
|---|---|
| SIM not seen | copy `system/bin/` from stock |
| SD card not mounted | `vold`, `vold.fstab`, `vold.fstab.nand` |
| Camera focus / force-close | `libcameraservice.so`, `libfeatureio.so` |
| Bootloop | `libandroid_runtime.so`, `libandroid_servers.so`, `libmedia_jni.so` |
| Audio broken | replace all `libaudio*` |
| Rotation | `ro.sf.hwrotation` in `build.prop` |

## How this maps onto the 3.10 kernel port

* **The guides' "replace boot.img" rule is why this port keeps the stock
  ramdisk.** `mk_bootimg.py` swaps only the zImage payload (and its MTK
  `KERNEL` header size field), preserving `prebuilt/stock-boot.img`'s ramdisk,
  cmdline, board name and MTK `ROOTFS` header. The ROM-level fixes above then
  apply on top of the resulting boot image unchanged.

* **Camera is the shared unsolved problem.** The guides fix camera by copying
  MT6582 vendor HAL blobs and `init.rc` nodes. The stock MITO kernel contains
  `gc2145` and `gc0328yuv` sensor drivers; neither exists in the 3.10 base
  tree, so `CONFIG_CUSTOM_KERNEL_IMGSENSOR` is deliberately empty here. A
  working camera needs both halves: the kernel sensor drivers *and* the
  matching stock `/system` blobs. Guide 1's `init.rc` camera-node block is a
  useful checklist when wiring those drivers up.

* **The rotation note does not apply here.** The MITO panel is a 1280×800 LVDS
  display behind an MT8193 bridge; `build.prop` rotation is userspace-only and
  cannot fix a bridge/LCM issue.

* **Guide-level advice is not a substitute for the reverse-engineering done
  here.** The panel's `mipi_pll_clk_ref = 0x2bb13b13` and MT8193 register
  sequences were recovered from the stock `vmlinux` because no guide covers
  this board's display. See `PORTING.md`.

## Quality caveat

Both threads are 2014 community how-tos, not vendor documentation. They were
worth reading for the *shape* of an MT6582 port (which subsystems are
board-specific), but their file lists are for Micromax/other donor phones and
must not be copied blindly onto the MITO T10.
