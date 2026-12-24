// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The division of divscale(), scale() and the like (pragmas.h). Upstream
// takes a multiplier from a table, or makes a new one with a software
// division of 128 bits: 362 instructions a call on this processor, and half
// a megabyte of tables. The processor divides 32 bits by 32 bits itself:
// 40 instructions a call. On a PC the results were the same for 328 million
// pairs, and 12,000 pictures of the game were the same.
//
// A division by 0 gives 0. Upstream gives the result of an earlier divisor.
#pragma once

#include <stdint.h>

// hi:lo / d, for hi < d: the quotient fits 32 bits. In two digits of 16 bits
// (Knuth's algorithm D).
static inline uint32_t bl_udiv64_32(uint32_t hi, uint32_t lo, uint32_t d)
{
    if (hi == 0)
        return lo / d;
    if (d < 65536)
    {
        uint32_t       t  = (hi << 16) | (lo >> 16);
        uint32_t const q1 = t / d;
        t                 = ((t - q1 * d) << 16) | (lo & 0xffff);
        return (q1 << 16) + t / d;
    }

    // Shift the divisor until its top bit is set.
    uint32_t s = 0, v = d;
    if (!(v >> 24)) { s = 8; v <<= 8; }
    if (!(v >> 28)) { s += 4; v <<= 4; }
    if (!(v >> 30)) { s += 2; v <<= 2; }
    if (!(v >> 31)) { s += 1; v <<= 1; }
    uint32_t const v1 = v >> 16, v0 = v & 0xffff;
    uint32_t const h = s ? (hi << s) | (lo >> (32 - s)) : hi;
    uint32_t const l = lo << s;

    uint32_t q1 = h / v1, r = h - q1 * v1;
    while (q1 >= 65536 || q1 * v0 > ((r << 16) | (l >> 16)))
    {
        q1--;
        r += v1;
        if (r >= 65536)
            break;
    }
    uint32_t const m  = ((h << 16) | (l >> 16)) - q1 * v;
    uint32_t       q0 = m / v1;
    r                 = m - q0 * v1;
    while (q0 >= 65536 || q0 * v0 > ((r << 16) | (l & 0xffff)))
    {
        q0--;
        r += v1;
        if (r >= 65536)
            break;
    }
    return (q1 << 16) + q0;
}

static inline int64_t bl_div64(int64_t n, int64_t d)
{
    if ((int32_t)d == d)
    {
        uint64_t const un = n < 0 ? 0 - (uint64_t)n : (uint64_t)n;
        uint32_t const ud = d < 0 ? 0u - (uint32_t)d : (uint32_t)d;
        uint32_t const hi = (uint32_t)(un >> 32);
        if (hi < ud)
        {
            uint32_t const q = bl_udiv64_32(hi, (uint32_t)un, ud);
            return (n ^ d) < 0 ? -(int64_t)q : (int64_t)q;
        }
    }
    return d ? n / d : 0;
}

static inline int32_t bl_div32(int32_t n, int32_t d) { return d ? n / d : 0; }
