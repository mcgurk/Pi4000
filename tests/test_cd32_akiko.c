/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include "cd32_akiko.h"

static struct akiko a;
static uint32_t read_reg(unsigned off, unsigned n)
{
    uint32_t v;
    assert(akiko_access(&a, AKIKO_BASE + off, n, 0, &v));
    return v;
}

int main(void)
{
    uint32_t v = 7, seed = 123;
    akiko_reset(&a);
    assert(read_reg(0,4) == 0xc0cacafe);
    assert(read_reg(0,2) == 0xc0ca && read_reg(2,2) == 0xcafe);
    for (unsigned i = 0; i < 4; i++)
        assert(read_reg(64+i,1) == ((0xc0cacafeu >> (24-8*i)) & 255));
    assert(!akiko_access(&a, AKIKO_BASE+4, 4, 0, &v) && !v);
    assert(!akiko_access(&a, AKIKO_BASE+0x8000, 4, 0, &v));
    assert(!akiko_access(&a, AKIKO_BASE, 4, 1, &v));
    for (unsigned t = 0; t < 1280; ++t) {
        uint32_t expected[8] = {0};
        for (unsigned w = 0; w < 8; ++w) {
            seed = 1664525u * seed + 1013904223u;
            v = t >= 256 ? seed : (t/32 == w ? 1u << (t%32) : 0);
            for (unsigned bit = 0; bit < 32; bit++)
                if (v & (1u << bit)) expected[bit%8] |= 1u << (28-4*w+bit/8);
            assert(akiko_access(&a, AKIKO_BASE+56, 4, 1, &v));
        }
        for (unsigned i = 0; i < 8; ++i) assert(read_reg(56,4) == expected[i]);
        assert(read_reg(56,4) == expected[0]);
    }
    akiko_reset(&a);
    assert(!read_reg(56,4));
    v = 1;
    assert(akiko_access(&a, AKIKO_BASE+56, 1, 1, &v));
    assert(read_reg(56,2) == 0x8000);
    puts("Akiko ID, C2P, reset OK");
}
