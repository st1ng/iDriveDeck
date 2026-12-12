/* rt.c - the run-time helpers clang calls on its own, linked as hidden copies into each part of the SDK-free build.
 *
 * The unit's libc.so.3 has no __aeabi_mem* helpers (clusterhud docs/BUILD_RULES.md rule 4, nbtevo-carplay-advanced
 * AGENTS.md). It does export the integer division helpers, but a plugin that imported __aeabi_uidivmod was refused by the
 * HMI (nbtevo-carplay-advanced AGENTS.md, a test in a car), so no part imports any __aeabi_* name: build-clang.sh checks that.
 * The qcc build gets the same helpers from GCC's static libgcc.
 *
 * Built with -ffreestanding: memcpy/memset below are libc calls and cannot turn back into these functions. No '/' or '%'
 * on a variable and no 64-bit integer to double conversion appears here, so nothing calls back into this file. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define HID __attribute__((visibility("hidden")))

HID void __aeabi_memcpy8(void *d, const void *s, size_t n) { memcpy(d, s, n); }
HID void __aeabi_memcpy4(void *d, const void *s, size_t n) { memcpy(d, s, n); }
HID void __aeabi_memcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
HID void __aeabi_memmove8(void *d, const void *s, size_t n) { memmove(d, s, n); }
HID void __aeabi_memmove4(void *d, const void *s, size_t n) { memmove(d, s, n); }
HID void __aeabi_memmove(void *d, const void *s, size_t n) { memmove(d, s, n); }
/* AEABI argument order: pointer, size, value */
HID void __aeabi_memset8(void *p, size_t n, int c) { memset(p, c, n); }
HID void __aeabi_memset4(void *p, size_t n, int c) { memset(p, c, n); }
HID void __aeabi_memset(void *p, size_t n, int c) { memset(p, c, n); }
HID void __aeabi_memclr8(void *p, size_t n) { memset(p, 0, n); }
HID void __aeabi_memclr4(void *p, size_t n) { memset(p, 0, n); }
HID void __aeabi_memclr(void *p, size_t n) { memset(p, 0, n); }

/* ---- integer division (ARMv7-A has no divide instruction): shift and subtract ----
 * Division by zero gives quotient 0 and the dividend as remainder; ShiftDeck never divides by zero on purpose. */
static uint32_t udivmod32(uint32_t n, uint32_t d, uint32_t *rem)
{
    uint32_t q = 0;
    int shift;
    if (d == 0 || d > n) { *rem = n; return 0; }
    shift = __builtin_clz(d) - __builtin_clz(n);
    d <<= shift;
    for (; shift >= 0; shift--) {
        q <<= 1;
        if (n >= d) { n -= d; q |= 1; }
        d >>= 1;
    }
    *rem = n;
    return q;
}

HID uint64_t qnx_rt_udivmod64(uint64_t n, uint64_t d, uint64_t *rem)
{
    uint64_t q = 0;
    int shift;
    if (d == 0 || d > n) { *rem = n; return 0; }
    shift = __builtin_clzll(d) - __builtin_clzll(n);
    d <<= shift;
    for (; shift >= 0; shift--) {
        q <<= 1;
        if (n >= d) { n -= d; q |= 1; }
        d >>= 1;
    }
    *rem = n;
    return q;
}

/* C semantics: the quotient rounds toward zero, the remainder has the dividend's sign. */
HID int64_t qnx_rt_sdivmod64(int64_t n, int64_t d, int64_t *rem)
{
    uint64_t un = n < 0 ? 0 - (uint64_t)n : (uint64_t)n, ud = d < 0 ? 0 - (uint64_t)d : (uint64_t)d, ur, uq;
    uq = qnx_rt_udivmod64(un, ud, &ur);
    *rem = n < 0 ? (int64_t)(0 - ur) : (int64_t)ur;
    return (n < 0) != (d < 0) ? (int64_t)(0 - uq) : (int64_t)uq;
}

HID uint32_t __aeabi_uidiv(uint32_t n, uint32_t d) { uint32_t r; return udivmod32(n, d, &r); }
/* {quotient, remainder} in r0, r1: the AAPCS returns a 64-bit value in r0 (low word) and r1 */
HID uint64_t __aeabi_uidivmod(uint32_t n, uint32_t d)
{
    uint32_t r, q = udivmod32(n, d, &r);
    return ((uint64_t)r << 32) | q;
}
HID int32_t __aeabi_idiv(int32_t n, int32_t d)
{
    uint32_t r, q = udivmod32(n < 0 ? 0u - (uint32_t)n : (uint32_t)n, d < 0 ? 0u - (uint32_t)d : (uint32_t)d, &r);
    return (n < 0) != (d < 0) ? (int32_t)(0u - q) : (int32_t)q;
}
HID uint64_t __aeabi_idivmod(int32_t n, int32_t d)
{
    uint32_t r, q = udivmod32(n < 0 ? 0u - (uint32_t)n : (uint32_t)n, d < 0 ? 0u - (uint32_t)d : (uint32_t)d, &r);
    if ((n < 0) != (d < 0)) q = 0u - q;
    if (n < 0) r = 0u - r;
    return ((uint64_t)r << 32) | q;
}
/* __aeabi_uldivmod / __aeabi_ldivmod return four words (quotient r0:r1, remainder r2:r3): rt_div.S */

/* ---- 64-bit integer <-> double: VFPv3 converts 32-bit integers only ----
 * Exact for |x| < 2^53 (every value ShiftDeck converts: milliseconds and counters). Above that the two-step sum can round
 * once more than a correctly rounded conversion would. */
HID double __aeabi_ul2d(uint64_t x)
{
    return (double)(uint32_t)(x >> 32) * 4294967296.0 + (double)(uint32_t)x;
}
HID double __aeabi_l2d(int64_t x)
{
    return x < 0 ? -__aeabi_ul2d(0 - (uint64_t)x) : __aeabi_ul2d((uint64_t)x);
}
/* Truncates toward zero; NaN and negative give 0, too large gives the largest value (C leaves both undefined). */
HID uint64_t __aeabi_d2ulz(double v)
{
    uint32_t hi, lo;
    double rest;
    if (!(v >= 1.0)) return 0;
    if (v >= 18446744073709551616.0) return ~(uint64_t)0;
    hi = (uint32_t)(v * (1.0 / 4294967296.0));   /* scaling by a power of two is exact */
    rest = v - (double)hi * 4294967296.0;         /* exact: a multiple of 2^32 not above v */
    lo = (uint32_t)rest;
    return ((uint64_t)hi << 32) | lo;
}
HID int64_t __aeabi_d2lz(double v)
{
    if (v < 0) return -(int64_t)__aeabi_d2ulz(-v);
    return (int64_t)__aeabi_d2ulz(v);
}
