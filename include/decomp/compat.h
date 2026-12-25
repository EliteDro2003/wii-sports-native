/**
 * Compiler compatibility for the native version
 *
 * The source was written for the Wii compiler. Nothing here may hide a problem:
 * a Wii feature without a replacement must stay a compile error.
 */

#ifndef DECOMP_COMPAT_H
#define DECOMP_COMPAT_H

#include <math.h>
#include <stdlib.h>
#include <string.h>

// PowerPC assembly does not compile here. Replace it with plain code.
#define ASM asm
#define ASM_VOLATILE asm volatile

// decltype
#define DECLTYPE(x) decltype(x)

// Allow flexible arrays
#define FLEXIBLE_ARRAY(name) name[]

// Compiler intrinsics that the game uses
#if defined(_MSC_VER)
#include <malloc.h>
#define __alloca _alloca
#else
#define __alloca __builtin_alloca
#endif
#define __memclr(var, size) memset((var), 0, (size))
#define __abs(x) abs(x)
#define __fabs(x) fabs((double)(x)) // Always a double, also in C++
#define __fabsf(x) fabsf(x)

#endif
