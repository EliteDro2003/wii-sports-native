/**
 * Common macros
 */

#ifndef MACROS_H
#define MACROS_H

/******************************************************************************
 *
 * Strings
 *
 ******************************************************************************/

// Stringify expression
#define STR(x) __STR(x)
#define __STR(x) #x

// Concatenate strings
#define CONCAT(x, y) __CONCAT(x, y)
#define __CONCAT(x, y) x##y

// Multi-character character constants
// clang-format off
#define TWOCC(c0, c1)                                                          \
    (u32)((c0 & 0xFF) << 8  | (c1 & 0xFF))
#define THREECC(c0, c1, c2)                                                    \
    (u32)((c0 & 0xFF) << 16 | (c1 & 0xFF) << 8  | (c2 & 0xFF))
#define FOURCC(c0, c1, c2, c3)                                                 \
    (u32)((c0 & 0xFF) << 24 | (c1 & 0xFF) << 16 | (c2 & 0xFF) << 8 | (c3 & 0xFF))
// clang-format on

/******************************************************************************
 *
 * Arithmetic
 *
 ******************************************************************************/

// Min/max expression
#define MAX(x, y) ((x) > (y) ? (x) : (y))
#define MIN(x, y) ((x) < (y) ? (x) : (y))

// Clamp to a range
#define CLAMP(low, high, x)                                                    \
    ((x) > (high) ? (high) : ((x) < (low) ? (low) : (x)))

// Round up value
#define ROUND_UP(x, align) (((x) + (align) - 1) & (-(align)))
#define ROUND_UP_PTR(x, align)                                                 \
    ((void*)(((uintptr_t)(x) + (align) - 1) & ~((uintptr_t)(align) - 1)))

// Round down value
#define ROUND_DOWN(x, align) ((x) & (-(align)))
#define ROUND_DOWN_PTR(x, align)                                               \
    ((void*)((uintptr_t)(x) & ~((uintptr_t)(align) - 1)))

// Distance between pointers
#define PTR_DISTANCE(start, end) ((u8*)(end) - (u8*)(start))

/******************************************************************************
 *
 * Arrays
 *
 ******************************************************************************/

// Size of compile-time arrays
#define ARRAY_SIZE(x) (sizeof((x)) / sizeof((x)[0]))
#define LENGTHOF(x) ARRAY_SIZE(x)

// Declare an array of hardware registers
#define DECL_HW_REGS(name) FLEXIBLE_ARRAY(name##_HW_REGS)

/******************************************************************************
 *
 * Intrinsics
 *
 ******************************************************************************/

// Memory clear intrinsic
#define MEMCLR(x) __memclr((x), sizeof(*(x)))

/******************************************************************************
 *
 * Attributes
 *
 ******************************************************************************/

// Alignment attribute. Put it in front of the declaration, or between "struct"
// and the name: MSVC accepts it nowhere else.
#ifdef _MSC_VER
#define ALIGN(x) __declspec(align(x))
#else
#define ALIGN(x) __attribute__((aligned(x)))
#endif

// Place a symbol in a specific ELF section
// (the PC has no use for the sections of the Wii executable)
#define DECL_SECTION(x)

// Give a symbol weak linkage
// (MSVC cannot do this for functions, and nothing here replaces one)
#if defined(_MSC_VER) && !defined(__clang__)
#define DECL_WEAK
#else
#define DECL_WEAK __attribute__((weak))
#endif

/******************************************************************************
 *
 * Source location
 *
 ******************************************************************************/

#if defined(VERSION_RSPE01_00)
#define NW4R_LINE_TUPLE(...) __LINE__
#elif defined(VERSION_RSPE01_01)
#define NW4R_LINE_TUPLE(...) __LINE__
#endif

#endif
