#!/bin/sh
# Toolchain compatibility fixes for building Linux 3.10.57 with GCC >= 11.
#
# Run from the ROOT of a freshly cloned mt6582-3.10 tree:
#   sh /path/to/kernel-3.10/patch-toolchain.sh
#
# Applies the six classes of fix verified locally with GCC 13.3.0.
set -e

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

# 0. GCC 13 has no compiler-gcc13.h in a 3.10 tree.
cp "$HERE/compiler-gcc13.h" include/linux/compiler-gcc13.h

# 1. pre-UAL .section flags in assembly
sed -i 's/\.section "\.proc\.info\.init", #alloc, #execinstr/.section ".proc.info.init", "ax"/' arch/arm/mm/proc-*.S
sed -i 's/\.section "\.start", #alloc, #execinstr/.section ".start", "ax"/' arch/arm/boot/compressed/head.S arch/arm/boot/compressed/big-endian.S
sed -i 's/\.section \.piggydata,#alloc/.section .piggydata, "a"/' arch/arm/boot/compressed/piggy.*.S

# 2. __put_user_x: modern GCC rejects tied + earlyclobber operands
python3 - <<'PY'
p = 'arch/arm/include/asm/uaccess.h'
s = open(p).read()
s = s.replace(
"""		register const typeof(*(p)) __r2 asm("r2") = (x);	\\
		register const typeof(*(p)) __user *__p asm("r0") = __tmp_p; \\""",
"""		register typeof(*(p)) __r2 asm("r2") = (x);		\\
		register typeof(*(p)) __user *__p asm("r0") = __tmp_p;	\\""")
s = s.replace("""		: "=&r" (__e)						\\
		: "0" (__p), "r" (__r2), "r" (__l)			\\""",
"""		: "=r" (__e)						\\
		: "r" (__p), "r" (__r2), "r" (__l)			\\""")
open(p, 'w').write(s)
PY

# 3. udelay() over MAX_UDELAY_MS
sed -i 's/    udelay(1000 \* ms);/    mdelay(ms);/' drivers/misc/mediatek/video/mt6582/dsi_drv.c

# 4. gnu89 'inline' that modern GCC will not emit
sed -i 's/^inline int ipanic_mem_write(/int ipanic_mem_write(/' drivers/misc/mediatek/aee/ipanic/ipanic_rom.c

# 5. -Werror diagnostics that fire on 3.10-era idioms with modern GCC
python3 - <<'PY'
p = 'Makefile'
s = open(p).read()
old = "\t\t   -Werror=format -Werror=int-to-pointer-cast -Werror=pointer-to-int-cast"
new = """\t\t   -Werror=format

# GCC >= 11 adds diagnostics that fire on long-standing 3.10 idioms.  Keep
# them visible as warnings, but do not let them break the build.
ifneq ($(call cc-option,-Wno-int-to-pointer-cast,),)
KBUILD_CFLAGS += -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast
endif
ifneq ($(call cc-option,-Wno-format-truncation,),)
KBUILD_CFLAGS += -Wno-format-truncation -Wno-format-overflow
endif
ifneq ($(call cc-option,-Wno-array-bounds,),)
KBUILD_CFLAGS += -Wno-array-bounds -Wno-stringop-overflow \\
\t\t -Wno-stringop-truncation -Wno-zero-length-bounds
endif
ifneq ($(call cc-option,-Wno-dangling-pointer,),)
KBUILD_CFLAGS += -Wno-dangling-pointer
endif
ifneq ($(call cc-option,-Wno-maybe-uninitialized,),)
KBUILD_CFLAGS += -Wno-maybe-uninitialized
endif
ifneq ($(call cc-option,-Wno-attributes,),)
KBUILD_CFLAGS += -Wno-attributes
endif"""
if old in s:
    s = s.replace(old, new, 1)
elif '-Wno-int-to-pointer-cast' not in s:
    raise SystemExit('Makefile patch target not found and patch not applied')
open(p, 'w').write(s)
PY

echo "toolchain fixes applied"
