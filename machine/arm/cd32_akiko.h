/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>

#define AKIKO_BASE 0xb80000u
struct akiko {
    uint32_t chunky[8], plane[8];
    unsigned in, out, dirty;
};

static inline void akiko_reset(struct akiko *a)
{
    *a = (struct akiko){0};
}

static inline void akiko_convert(struct akiko *a)
{
    for (unsigned p = 0; p < 8; ++p) {
        uint32_t bits = 0;
        for (unsigned x = 0; x < 32; ++x) {
            unsigned shift = 24 - 8 * (x % 4) + p;
            bits = (bits << 1) | ((a->chunky[x / 4] >> shift) & 1);
        }
        a->plane[p] = bits;
    }
    a->dirty = 0;
}

/* Bus values are numeric, most significant byte at the lowest address.
 * One aligned transfer advances at most once. Unsupported reads return zero. */
static inline int akiko_access(struct akiko *a, uint32_t addr, unsigned n,
                               int write, uint32_t *value)
{
    unsigned offset = addr - AKIKO_BASE, lane = offset & 3;
    if (!write) *value = 0;
    if (offset >= 0x8000 || (n != 1 && n != 2 && n != 4) || lane + n > 4)
        return 0;
    unsigned reg = offset & 0x3c, shift = 8 * (4 - n - lane);
    uint32_t mask = UINT32_MAX >> (32 - n * 8);
    if (!reg && !write) {
        *value = (0xc0cacafeu >> shift) & mask;
        return 1;
    }
    if (reg != 0x38) return 0;
    if (write) {
        uint32_t *word = &a->chunky[a->in];
        if (lane + n == 4) *word = 0;
        *word = (*word & ~(mask << shift)) | ((*value & mask) << shift);
        if (!lane) a->in = (a->in + 1) & 7;
        a->dirty = 1;
        a->out = 0;
    } else {
        if (a->dirty) akiko_convert(a);
        *value = (a->plane[a->out] >> shift) & mask;
        a->out = (a->out + 1) & 7;
        a->in = 0;
    }
    return 1;
}
