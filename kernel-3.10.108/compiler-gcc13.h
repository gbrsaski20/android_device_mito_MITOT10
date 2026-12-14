#ifndef __LINUX_COMPILER_H
#error "Please don't include <linux/compiler-gcc13.h> directly, include <linux/compiler.h> instead."
#endif

/*
 * GCC 13 compatibility shim for Linux 3.10.
 *
 * GCC 13 defaults to C17 and turns several constructs that were common in
 * 3.10-era code into hard errors (implicit int/function declarations,
 * non-void functions falling off the end).  The build is pinned to
 * -std=gnu89 through the top-level Makefile, so most of that is avoided;
 * this header only provides the attributes newer GCC expects.
 */

#define __used			__attribute__((__used__))
#define __must_check		__attribute__((warn_unused_result))
#define __compiler_offsetof(a, b)	__builtin_offsetof(a, b)

#if GCC_VERSION >= 40300
#define __cold			__attribute__((__cold__))
#define __UNIQUE_ID(prefix)	__PASTE(__PASTE(__UNIQUE_ID_, prefix), __COUNTER__)

#ifndef __CHECKER__
# define __compiletime_warning(message)	__attribute__((warning(message)))
# define __compiletime_error(message)	__attribute__((error(message)))
#endif
#endif /* GCC_VERSION >= 40300 */

#define unreachable()		__builtin_unreachable()
#define __noclone		__attribute__((__noclone__))
#define __visible		__attribute__((externally_visible))

/*
 * 'asm goto' was miscompiled before GCC 4.8.2, but GCC 13 is fine and the
 * barrier workaround in compiler-gcc4.h breaks modern optimisers.  Use plain
 * asm goto.
 */
#define asm_volatile_goto(x...)	do { asm goto(x); } while (0)

#ifdef CONFIG_ARCH_USE_BUILTIN_BSWAP
#define __HAVE_BUILTIN_BSWAP32__
#define __HAVE_BUILTIN_BSWAP64__
#define __HAVE_BUILTIN_BSWAP16__
#endif

/*
 * GCC 9+ splits __attribute__((fallthrough)) out; 3.10 code does not use it,
 * but some headers reference the macro.
 */
#ifndef __fallthrough
#define __fallthrough		__attribute__((__fallthrough__))
#endif

/*
 * GCC 11+ enables -Warray-bounds / -Wstringop-overflow aggressively at -O2.
 * These fire on deliberate 3.10-era idioms (one-element trailing arrays,
 * flexible array members).  Silence them for the kernel build.
 */
#if GCC_VERSION >= 110000
#pragma GCC diagnostic ignored "-Warray-bounds"
#pragma GCC diagnostic ignored "-Wstringop-overflow"
#pragma GCC diagnostic ignored "-Wzero-length-bounds"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
