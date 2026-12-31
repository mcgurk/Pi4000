/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
struct cd32_media {
    unsigned sectors, tracks, start[99];
    /* Single producer (chipset) / consumer (storage) mailbox.
     * 0 free, 1 requested, 2 ready, 3 failed. Only the owner writes. */
    unsigned state, lba;
    uint8_t raw[2352];
};
extern struct cd32_media cd32_disc;
static inline uint8_t cd_bcd(unsigned x) { return (x/10)*16 + x%10; }
static inline void cd_msf(uint8_t *p, unsigned frames)
{
    p[0]=cd_bcd(frames/4500);
    p[1]=cd_bcd(frames/75%60);
    p[2]=cd_bcd(frames%75);
}
