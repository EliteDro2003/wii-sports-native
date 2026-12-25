// Test replacement for include/decomp/compat.h, used by tools/clang_check.py.
// The original hides problems from Clang: it blanks out inline assembly, turns
// PowerPC intrinsics into 0 and disables va_arg. This one hides nothing.
#ifndef DECOMP_COMPAT_H
#define DECOMP_COMPAT_H

#define ASM asm
#define ASM_VOLATILE asm volatile
#define DECLTYPE(x) __decltype(x)
#define DECL_ADDRESS(...)
#define FLEXIBLE_ARRAY(name) name[]
#define __alloca __builtin_alloca
#define __memclr(var, size) __builtin_memset((var), 0, size)

#endif
