# Preroot via boot.img — MITO T10 (MT6582)

Image: `prebuilt/boot_preroot_MITO_T10.img` — 4,331,520 bytes, md5 `63bbe941ca961baf70c8f852581dc4e5`

This modifies **boot.img only**. `system.img` is not touched, which matters because the
supplied `system.img` is a corrupt sparse image (see below).

## Why boot.img and not system.img

`system.img` in this dump is a sparse image (magic `0xed26ff3a`) declaring 1 GiB
(`tot_blks 262144`, `blk_sz 4096`) but its chunk stream breaks after 90 chunks and does not
match the declared layout. Any edit attempts to rebuild a filesystem from unusable chunk data.
Everything here is therefore done in the boot ramdisk.

## What was added

| Item | Detail |
|---|---|
| `/sbin/su` | SuperSU 75,364 B, ELF ARM 32-bit, mode `0755` |
| `/sbin/preroot.sh` | installs `su` into `/system/xbin` on first boot |
| `init.rc` | `start adbd` on `ro.debuggable=1`, plus a `preroot` service |
| `default.prop` | `ro.secure=0` |
| `system/Superuser.apk` | SuperSU manager |

Kernel block is the **stock MITO zImage, byte-identical**, only the ramdisk was rebuilt.
Boot addresses unchanged: `0x10008000` / `0x11000000`, pagesize 2048.

## The vendor already provided the hook

`init.rc` ships this:

```
service  preinstall  /system/bin/busybox sh /system/bin/preinstall.sh
  user root
  group root
  disabled
  oneshot

on property:sys.boot_completed=1
    start preinstall
```

A vendor hook that runs a shell script as root after boot. `preroot` is defined the same way
and started from the same trigger. Note the boot ramdisk has **no `sh` and no `toolbox`** of
its own, so the service calls `/system/bin/busybox sh` — same interpreter the vendor hook uses.

## Bugs found and fixed while building

1. **Backslash paths.** `os.path.relpath` on Windows produced `sbin\su` in the cpio. init would
   never find it. Verified absent in the final image.
2. **Missing page alignment.** The stock kernel block is 3,437,080 bytes, which is *not* a
   multiple of 2048. Writing the ramdisk directly after it put the MTK `ROOTFS` header at
   offset 3,439,128 instead of 3,440,640. Caught by reading the header back.
3. **Lost exec bits.** NTFS/Windows does not store the exec bit, so `chmod 755` silently did
   nothing (mode stayed `0666`). File modes are written explicitly into each cpio header
   instead. Verified: `sbin/su` and `sbin/preroot.sh` both carry `0100755`.

## Verified

- Kernel block byte-identical to stock
- Header: pagesize 2048, kernel `0x10008000`, ramdisk `0x11000000`, tags `0x10f00000`
- Ramdisk gzip -> cpio, 48 entries, `sbin/su` and `sbin/preroot.sh` at `0755`
- `ro.secure=0`, `start adbd`, `start preroot` all present in the packed ramdisk
- 4,331,520 bytes, fits the 0x600000 boot partition

## Risks — read before flashing

1. **Secure Boot may reject it.** `sbchk` hashes `boot` and `bootimg` (both strings appear in
   the binary). A modified boot.img may be refused exactly like a modified recovery. Untested.
2. **`flash_recovery` / `install-recovery.sh`.** The stock `init.rc` starts
   `/system/etc/install-recovery.sh`, the same script SuperSU likes to hook, and also the one
   that can restore the stock recovery. Not patched here.
3. **`/system` is read-only and probably full.** `preroot.sh` remounts rw and copies `su`;
   if there is no free space the copy fails silently. `adb shell` as root still works because
   `su` lives in the ramdisk.
4. **Not flashed.** Nothing here has been booted on hardware.

## Recovery if it does not boot

The stock boot image is untouched and available:

```
fastboot flash boot boot.img
```

`fastboot flash boot` is allowed on this bootloader (verified: `Writing 'boot' OKAY`), unlike
`fastboot flash recovery`, which returns `partition 'recovery' not support flash`.
SP Flash Tool also works for boot.
