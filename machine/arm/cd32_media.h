/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
struct cd32_toc {
    unsigned sectors, tracks, start[99], pregap[99];
    uint8_t data[99];
};
struct cd32_media {
    struct cd32_toc toc;
    /* Single producer (chipset) / consumer (storage) mailbox.
     * 0 free, 1 requested, 2 ready, 3 failed. Only the owner writes. */
    unsigned state, lba;
    uint8_t raw[2352];
    /* Desired transport, atomically packed as serial:22, pause:1,
     * start+1:20, end:20. Zero stops. Report echoes serial and position. */
    uint64_t transport, report;
};
enum { CD_AUDIO_ON=1, CD_AUDIO_PAUSE, CD_AUDIO_END, CD_AUDIO_ERROR };
extern struct cd32_media cd32_disc;
void cd32_replace(const struct cd32_toc *toc);
unsigned cd32_open(const char *path, struct cd32_toc *toc);
int cd32_fetch(unsigned lba, uint8_t *raw);
unsigned cd32_progress(unsigned *lba);
static inline uint8_t cd_bcd(unsigned x) { return (x/10)*16 + x%10; }
static inline void cd_msf(uint8_t *p, unsigned frames)
{
    p[0]=cd_bcd(frames/4500);
    p[1]=cd_bcd(frames/75%60);
    p[2]=cd_bcd(frames%75);
}
