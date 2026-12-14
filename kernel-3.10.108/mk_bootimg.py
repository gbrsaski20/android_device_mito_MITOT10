#!/usr/bin/env python3
"""
Repack the stock MITO T10 boot.img with a freshly built 3.10.57 zImage.

Layout of the stock image (verified byte by byte):

  0x0000 .. 0x025F   Android boot header v0 (608 bytes)
                      0x000  "ANDROID!"
                      0x008  kernel_size, kernel_addr, ramdisk_size, ramdisk_addr,
                             second_size, second_addr, tags_addr, page_size
                      0x030  name   ("MITO_T10_201411")
                      0x040  cmdline (512 bytes, empty on this device)
                      0x240  SHA-1 id (32 bytes)
  0x0800             MTK "KERNEL" sub-header (512 bytes)
                      0x000  88 16 88 58   (MTK magic)
                      0x004  payload size
                      0x008  "KERNEL"
                      rest 0x00 then 0xFF padding
  0x0A00             raw ARM zImage  <-- NOT encrypted
  0x348000           MTK "ROOTFS" sub-header (512 bytes) + gzip ramdisk

Only the kernel payload and its two size fields change.
"""

import hashlib
import struct
import sys

PAGE = 2048
HDR_LEN = 608
MTK_HDR_LEN = 512


def pad_to_page(data):
    rem = len(data) % PAGE
    if rem:
        data += b"\x00" * (PAGE - rem)
    return data


def main(stock_path, zimage_path, out_path):
    src = open(stock_path, "rb").read()
    if src[:8] != b"ANDROID!":
        sys.exit("not an Android boot image")

    (k_size, k_addr, r_size, r_addr,
     s_size, s_addr, t_addr, page) = struct.unpack_from("<8I", src, 8)
    assert page == PAGE, "unexpected page size %d" % page

    # Stock offsets, derived the same way the bootloader does.
    k_off = PAGE
    r_off = k_off + ((k_size + PAGE - 1) // PAGE) * PAGE
    s_off = r_off + ((r_size + PAGE - 1) // PAGE) * PAGE

    assert src[k_off:k_off + 4] == b"\x88\x16\x88\x58", "no MTK KERNEL header"
    assert src[k_off + 8:k_off + 14] == b"KERNEL", "KERNEL tag missing"

    zimage = open(zimage_path, "rb").read()
    assert zimage[:4] == b"\x00\x00\xa0\xe1", "zImage stub looks wrong"

    # Rewrite only the size field of the MTK sub-header.
    mtk_hdr = bytearray(src[k_off:k_off + MTK_HDR_LEN])
    struct.pack_into("<I", mtk_hdr, 4, len(zimage))
    kernel_blob = bytes(mtk_hdr) + zimage

    ramdisk = src[r_off:r_off + r_size]
    second = src[s_off:s_off + s_size]

    hdr = bytearray(HDR_LEN)
    hdr[0:8] = b"ANDROID!"
    struct.pack_into("<8I", hdr, 8,
                     len(kernel_blob), k_addr,
                     len(ramdisk), r_addr,
                     len(second), s_addr, t_addr, page)
    hdr[48:64] = src[48:64]          # preserve board name
    hdr[64:576] = src[64:576]        # preserve cmdline
    hdr[576:608] = hashlib.sha1(
        kernel_blob + struct.pack("<I", len(kernel_blob)) +
        ramdisk + struct.pack("<I", len(ramdisk)) +
        second + struct.pack("<I", len(second))).digest()

    img = pad_to_page(bytes(hdr)) + pad_to_page(kernel_blob) + pad_to_page(ramdisk)
    if second:
        img += pad_to_page(second)

    open(out_path, "wb").write(img)

    # ---- verification ----
    v = open(out_path, "rb").read()
    (vk, _, vr, _, vs, _, _, vp) = struct.unpack_from("<8I", v, 8)
    vk_off = vp
    vr_off = vk_off + ((vk + vp - 1) // vp) * vp

    checks = [
        ("name preserved", v[48:64].split(b"\x00")[0].decode() == "MITO_T10_201411"),
        ("MTK magic", v[vk_off:vk_off + 4] == b"\x88\x16\x88\x58"),
        ("KERNEL tag", v[vk_off + 8:vk_off + 14] == b"KERNEL"),
        ("zImage embedded intact", v[vk_off + 512:vk_off + 512 + len(zimage)] == zimage),
        ("ramdisk intact", v[vr_off:vr_off + vr] == ramdisk),
    ]
    print("kernel blob : %d bytes (zImage %d + MTK header %d)"
          % (vk, len(zimage), MTK_HDR_LEN))
    print("ramdisk     : %d bytes" % vr)
    print("image       : %d bytes" % len(v))
    ok = True
    for label, res in checks:
        print("  [%s] %s" % ("ok" if res else "FAIL", label))
        ok = ok and res
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2], sys.argv[3]))
