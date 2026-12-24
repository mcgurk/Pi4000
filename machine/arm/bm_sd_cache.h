/* bm_sd_cache.h - Pi4000 v1.62: small consecutive card accesses in one command
 * (issue #36). Included by bm_sd.c, which holds the lock; no kernel calls:
 * tests/test_v162_sd_cache.c runs it on the PC.
 *
 * Some Amiga programs copy 512 bytes at a time. Each of those was a command of
 * its own: 0.27 ms to read, 0.65 ms to write, 400 KB/s in all, with the 68k
 * waiting. 32 KB in one command take 3 ms.
 *
 * Reading ahead: a small read that goes on where one of the last ones ended
 * fetches more, 8 sectors first, then 16, 32, 64.
 *
 * Holding writes (hard disk images only): a write that goes on where the one
 * before it ended is added to it. One run is held at a time and everything
 * reaches the card in the order it was written: any other write, a read of the
 * same sectors, a full buffer or 20 ms without a further one sends it on its
 * way. A power cut loses the held run (64 KB at most), never something older
 * while something newer is there - the same as pulling the plug a moment
 * earlier.
 *
 * Every access to the card goes through here, so nobody sees old data.
 * SPDX-License-Identifier: MIT
 */
#ifndef BM_SD_CACHE_H
#define BM_SD_CACHE_H
#include <stdint.h>

#define SDC_SLOTS   4
#define SDC_RA      64u         /* sectors read ahead at most */
#define SDC_HOLD    128u        /* sectors held at most */
#define SDC_IDLE_US 20000u
#define SDC_AGE_US  250000u

/* the card itself, from the file that includes this: 0 = ok */
static int sdc_raw(uint32_t lba, uint32_t n, uint8_t *buf, int is_read);

static struct { uint32_t lba, n, used; } sdc_slot[SDC_SLOTS];
static uint8_t sdc_ra[SDC_SLOTS][SDC_RA * 512u] __attribute__((aligned(64)));
static struct { uint32_t next, size, used; } sdc_str[SDC_SLOTS];   /* where the last reads ended */
static uint32_t sdc_clock;

static uint8_t sdc_hold[SDC_HOLD * 512u] __attribute__((aligned(64)));
static uint32_t sdc_hlba;
static volatile uint32_t sdc_hn;            /* sectors held, 0 = none */
static uint64_t sdc_t0, sdc_t1;             /* first and last write of the run */
static int sdc_err;                         /* a held write failed: the next one says so */

static int sdc_meet(uint32_t a, uint32_t an, uint32_t b, uint32_t bn)
{
    return an && bn && a < b + bn && b < a + an;
}

static void sdc_reset(void)
{
    memset(sdc_slot, 0, sizeof sdc_slot);
    memset(sdc_str, 0, sizeof sdc_str);
    sdc_hn = 0;
    sdc_err = 0;
}

/* the held run goes to the card */
static int sdc_flush(void)
{
    uint32_t n = sdc_hn;
    int rc = 0;
    if (!n) return 0;
    sdc_hn = 0;
    if (sdc_raw(sdc_hlba, n, sdc_hold, 0))          /* one bad sector must not cost the others */
        for (uint32_t i = 0; i < n; i++) {
            int r = sdc_raw(sdc_hlba + i, 1, sdc_hold + i * 512u, 0);
            if (r) rc = r;
        }
    if (rc) sdc_err = rc;
    return rc;
}

static void sdc_tick(uint64_t now)
{
    if (sdc_hn && (now - sdc_t1 >= SDC_IDLE_US || now - sdc_t0 >= SDC_AGE_US)) sdc_flush();
}

static int sdc_write(uint32_t lba, uint32_t n, const uint8_t *buf, int hold, uint64_t now)
{
    for (int i = 0; i < SDC_SLOTS; i++)
        if (sdc_meet(lba, n, sdc_slot[i].lba, sdc_slot[i].n)) sdc_slot[i].n = 0;
    if (!hold || n > SDC_HOLD / 2u) {
        sdc_flush();                                /* a failure there is told to the disk image's next write */
        return sdc_raw(lba, n, (uint8_t *)(uintptr_t)buf, 0);
    }
    if (sdc_hn && (lba != sdc_hlba + sdc_hn || sdc_hn + n > SDC_HOLD)) sdc_flush();
    if (sdc_err) { int e = sdc_err; sdc_err = 0; return e; }
    if (!sdc_hn) { sdc_hlba = lba; sdc_t0 = now; }
    memcpy(sdc_hold + sdc_hn * 512u, buf, n * 512u);
    sdc_t1 = now;
    sdc_hn += n;
    return 0;
}

/* total: the card's sectors, 0 = unknown; ahead: reading ahead allowed */
static int sdc_read(uint32_t lba, uint32_t n, uint8_t *buf, uint32_t total, int ahead)
{
    if (sdc_meet(lba, n, sdc_hlba, sdc_hn)) sdc_flush();
    if (!ahead || !total || !n || n > SDC_RA / 2u) return sdc_raw(lba, n, buf, 1);
    int s = -1, old = 0;
    /* a file's piece may begin in the sector the last one ended in */
    for (int i = 0; i < SDC_SLOTS; i++) {
        if (sdc_str[i].next && (lba == sdc_str[i].next || lba + 1u == sdc_str[i].next)) s = i;
        if (sdc_clock - sdc_str[i].used > sdc_clock - sdc_str[old].used) old = i;
    }
    int first = s < 0;
    if (first) { s = old; sdc_str[s].size = 4; }
    sdc_str[s].next = lba + n;
    sdc_str[s].used = ++sdc_clock;
    old = 0;
    for (int i = 0; i < SDC_SLOTS; i++) {
        if (sdc_slot[i].n && lba >= sdc_slot[i].lba && lba + n <= sdc_slot[i].lba + sdc_slot[i].n) {
            memcpy(buf, sdc_ra[i] + (lba - sdc_slot[i].lba) * 512u, n * 512u);
            sdc_slot[i].used = sdc_clock;
            return 0;
        }
        if (sdc_clock - sdc_slot[i].used > sdc_clock - sdc_slot[old].used) old = i;
    }
    uint32_t want = sdc_str[s].size * 2u;
    if (want > SDC_RA) want = SDC_RA;
    if (first || want <= n || lba >= total || want > total - lba) return sdc_raw(lba, n, buf, 1);
    sdc_str[s].size = want;
    if (sdc_meet(lba, want, sdc_hlba, sdc_hn)) sdc_flush();
    sdc_slot[old].n = 0;
    if (sdc_raw(lba, want, sdc_ra[old], 1)) return sdc_raw(lba, n, buf, 1);   /* a bad sector further on */
    sdc_slot[old].lba = lba;
    sdc_slot[old].n = want;
    sdc_slot[old].used = sdc_clock;
    memcpy(buf, sdc_ra[old], n * 512u);
    return 0;
}
#endif
