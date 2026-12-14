#!/usr/bin/env python3
"""
make_patches.py - generate exact MBR/EBR byte patches from a REAL device dump.

Usage:
  python3 make_patches.py <dump-dir> <system-size-MiB> <out-patchfile>

Reads:
  <dump-dir>/MBR.bin           512 bytes, live MBR  @ sector 12288
  <dump-dir>/EBR1.bin          512 bytes, live EBR1 @ sector 13312
  <dump-dir>/dumchar_info.txt  from /proc/dumchar_info (optional but preferred)

Never touches the device. Prints a full plan; you must review it before apply.

Repartition model
-----------------
To grow `system` in place by D sectors without corrupting neighbours:
  - system.sec            += D
  - every data partition physically AFTER system: lba += D
  - the LAST data partition (donor):               lba += D, sec -= D

The script validates that the dumped data partitions are contiguous
(next.lba == prev.lba + prev.sec) before emitting anything. If the dump is
not contiguous, the layout is not the simple MTK chain we assume and the
script REFUSES to generate patches. That is the key safety net.

Identification:
  - system: match dumchar 'android'/'system' by size AND start, else a
    size heuristic near 700 MiB / 1 GiB (clearly flagged).
  - donor:  highest-LBA data partition after system (usually usrdata or fat).
"""
import os, sys, struct

PT_OFF = 446
SECTOR = 512
MBR_LBA = 12288
EBR1_LBA = 13312

def load_lbas(dump_dir):
    """Use the real sector locations recorded by dump v2, if available."""
    global MBR_LBA, EBR1_LBA
    p = os.path.join(dump_dir, "dump_report.txt")
    if not os.path.exists(p):
        return
    for line in open(p, errors="replace"):
        tok = line.strip().split("=", 1)
        if len(tok) == 2:
            try:
                if tok[0] == "mbr_lba": MBR_LBA = int(tok[1])
                elif tok[0] == "ebr1_lba": EBR1_LBA = int(tok[1])
            except ValueError:
                pass

def lname(lba):
    if lba == MBR_LBA: return "MBR"
    if lba == EBR1_LBA: return "EBR1"
    return f"BR@{lba}"
TOL = 8192  # 4 MiB tolerance in sectors

def parse_br(buf):
    ents = []
    for i in range(4):
        e = buf[PT_OFF + i*16 : PT_OFF + i*16 + 16]
        flag, typ = e[0], e[4]
        lba, sec = struct.unpack_from("<II", e, 8)
        ents.append(dict(idx=i, flag=flag, type=typ, lba=lba, sec=sec,
                         present=(flag != 0 or typ != 0)))
    return ents

def parse_dumchar(path):
    out = []
    if not os.path.exists(path):
        return out
    for line in open(path, errors="replace"):
        tok = line.split()
        if len(tok) < 3 or "0x" not in tok[1]:
            continue
        try:
            out.append((tok[0], int(tok[1], 16), int(tok[2], 16),
                        tok[4] if len(tok) > 4 else ""))
        except (ValueError, IndexError):
            pass
    return out

def main():
    if len(sys.argv) != 4:
        sys.exit("usage: make_patches.py <dump-dir> <system-MiB> <out-patchfile>")
    d, sysmb, outp = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    load_lbas(d)
    mbr = open(os.path.join(d, "MBR.bin"), "rb").read()
    ebr1 = open(os.path.join(d, "EBR1.bin"), "rb").read()
    assert len(mbr) == SECTOR and len(ebr1) == SECTOR
    if mbr[510:512] != b"\x55\xaa":
        sys.exit("INVALID DUMP: MBR.bin has no 55 AA signature (all zeros?). Re-dump with v2.")
    if ebr1[510:512] != b"\x55\xaa":
        sys.exit("INVALID DUMP: EBR1.bin has no 55 AA signature (all zeros?). Re-dump with v2.")
    dum = parse_dumchar(os.path.join(d, "dumchar_info.txt"))

    tables = [(MBR_LBA, mbr, parse_br(mbr)), (EBR1_LBA, ebr1, parse_br(ebr1))]
    print("=== Dumped partition table ===")
    for lba, buf, ents in tables:
        print(f"[{lname(lba)} @ sector {lba}]")
        for e in ents:
            if e["present"]:
                print(f"  slot{e['idx']+1}: type=0x{e['type']:02x} lba={e['lba']} "
                      f"sec={e['sec']} ({e['sec']/2048:.1f} MiB @ {e['lba']/2048:.1f} MiB)")
    interesting = ("android", "system", "cache", "usrdata", "userdata", "data", "fat")
    if dum:
        print("=== dumchar_info (relevant) ===")
        for name, size, start, mapto in dum:
            if name.lower() in interesting:
                print(f"  {name:10s} size={size/1048576:8.1f} MiB "
                      f"start={start/1048576:8.1f} MiB map={mapto}")

    wanted = [(nm, sz//512, st//512) for nm, sz, st, _ in dum
              if nm.lower() in ("android", "system")]

    # Identify system
    sys_entry = None
    for lba, buf, ents in tables:
        for e in ents:
            if not e["present"] or e["type"] != 0x83:
                continue
            for nm, dsec, dstart in wanted:
                if abs(e["sec"] - dsec) <= TOL and abs(e["lba"] - dstart) <= TOL:
                    if sys_entry is None:
                        sys_entry = (lba, buf, e)
    if sys_entry is None:
        cands = sorted((abs(e["sec"] - 700*2048), lba, buf, e)
                       for lba, buf, ents in tables for e in ents
                       if e["present"] and e["type"] == 0x83)
        if cands and cands[0][0] <= TOL:
            _, lba, buf, e = cands[0]
            sys_entry = (lba, buf, e)
            print("WARNING: system identified by SIZE heuristic only "
                  "(dumchar did not match). VERIFY CAREFULLY.")
    if sys_entry is None:
        sys.exit("FATAL: cannot identify system partition. No patches written.")

    slba, sbuf, se = sys_entry
    print(f"\nSystem: {lname(slba)} slot{se['idx']+1} "
          f"{se['sec']/2048:.1f} MiB @ lba {se['lba']}")
    target_sec = sysmb * 2048
    if se["sec"] >= target_sec:
        sys.exit(f"System already >= {sysmb} MiB; nothing to do.")
    delta = target_sec - se["sec"]

    # All data entries after system, sorted by lba
    after = []
    for lba, buf, ents in tables:
        for e in ents:
            if not e["present"] or e["type"] != 0x83:
                continue
            if lba == slba and e["idx"] == se["idx"]:
                continue
            if e["lba"] > se["lba"]:
                after.append((lba, buf, e))
    after.sort(key=lambda x: x[2]["lba"])
    # Drop trailing 'rest of eMMC' sentinel entries (size 0 or huge) from donor
    # candidacy; they cannot be shrunk reliably. Keep them in the chain for
    # shifting/contiguity, but choose a finite-size donor.
    finite = [x for x in after if 0 < x[2]["sec"] < 0xF0000000]
    if not finite:
        sys.exit("FATAL: no finite-size trailing data partition to take space from.")
    donor_idx = after.index(finite[-1])

    # Contiguity check across the physical data-run starting at system
    chain = [(slba, sbuf, se)] + after
    print("=== Physical data chain (from dump) ===")
    for i, (lba, buf, e) in enumerate(chain):
        extra = ""
        if i+1 < len(chain):
            nxt = chain[i+1][2]["lba"]
            gap = nxt - (e["lba"] + e["sec"])
            extra = f"  gap_to_next={gap}"
            if abs(gap) > TOL:
                print(f"  {lname(lba)}slot{e['idx']+1}: lba={e['lba']} sec={e['sec']}{extra}")
                sys.exit("FATAL: partitions are NOT contiguous - unexpected layout. "
                         "No patches written. Send this dump for manual analysis.")
        print(f"  {lname(lba)}slot{e['idx']+1}: {e['sec']/2048:8.1f} MiB "
              f"@ lba {e['lba']}{extra}")

    # Donor is the last finite-size trailing partition. Everything after it
    # (e.g. the FAT sentinel) must shift right by delta too, so it stays in sync.
    dlba, dbuf, de = after[donor_idx]
    if de["sec"] < delta:
        sys.exit(f"FATAL: donor has only {de['sec']/2048:.1f} MiB, "
                 f"need {delta/2048:.1f} MiB. No patches written.")

    print(f"\nPlan: system {se['sec']/2048:.1f} -> {sysmb} MiB "
          f"(+{delta/2048:.1f} MiB)")
    print(f"      donor  {lname(dlba)}slot{de['idx']+1} "
          f"{de['sec']/2048:.1f} -> {(de['sec']-delta)/2048:.1f} MiB")
    print(f"      shifting {len(after)-1} intermediate partition(s) right by {delta} sectors")
    print("      WARNING: /data and internal storage WILL be wiped by this change.")

    patches = []
    bufbylba = {lba: buf for lba, buf, ents in tables}
    def emit(lba, off, old, new):
        patches.append((lba, off, bytes(old), bytes(new)))
    def setsec(lba, idx, val):
        off = PT_OFF + idx*16 + 12
        old = bufbylba[lba][off:off+4]
        emit(lba, off, old, struct.pack("<I", val))
    def setlba(lba, idx, val):
        off = PT_OFF + idx*16 + 8
        old = bufbylba[lba][off:off+4]
        emit(lba, off, old, struct.pack("<I", val))

    setsec(slba, se["idx"], target_sec)
    # Shift only partitions from just-after-system THROUGH the donor.
    # The donor shifts right AND shrinks, so its END stays fixed.
    # Anything after the donor (e.g. FAT sentinel) keeps its LBA.
    for ai, (lba, buf, e) in enumerate(after):
        if ai <= donor_idx:
            setlba(lba, e["idx"], e["lba"] + delta)
    setsec(dlba, de["idx"], de["sec"] - delta)

    # EBR chain link pointers (type 0x05): if a link points into the shifted
    # data range, shift it by the same delta so the chain stays intact.
    lo, hi = se["lba"], se["lba"] + target_sec + delta
    for lba, buf, ents in tables:
        for e in ents:
            if e["present"] and e["type"] == 0x05 and lo <= e["lba"] <= hi:
                setlba(lba, e["idx"], e["lba"] + delta)
                print(f"  EBR link {lname(lba)}slot{e['idx']+1}: {e['lba']} -> {e['lba']+delta}")

    with open(outp, "w") as f:
        f.write("# Generated by make_patches.py from a real device dump.\n")
        f.write("# REVIEW THIS FILE. Run `check` on device before `apply`.\n")
        f.write(f"# system -> {sysmb} MiB; donor -{delta/2048:.1f} MiB\n")
        for lba, off, old, new in patches:
            f.write(f"{lba} {off} {old.hex()} {new.hex()}\n")
    print(f"\nWrote {len(patches)} patch(es) to {outp}:")
    for lba, off, old, new in patches:
        print(f"  sector {lba} +{off}: {old.hex()} -> {new.hex()}")

if __name__ == "__main__":
    main()
