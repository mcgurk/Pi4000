/* v1.62: reading ahead and held writes (machine/arm/bm_sd_cache.h, issue #36).
 * What is read is always what was written last, and the card gets the sectors
 * in exactly the order they were written - so a power cut at any moment leaves
 * a state that was once there. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#define CARD 4096u
static uint8_t card[CARD * 512], model[CARD * 512];
static uint32_t cmds, bad = 0xffffffffu;
#define LOGN 3000000u
static uint32_t *want, *got; static uint32_t nw, ng;   /* sector, and a stamp of its contents */
static uint32_t stamp(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static int sdc_raw(uint32_t lba, uint32_t n, uint8_t *b, int rd)
{
    cmds++;
    if (lba >= CARD || n > CARD - lba) { printf("beyond the card: %u + %u\n", lba, n); exit(1); }
    if (bad >= lba && bad < lba + n) return -5;
    for (uint32_t i = 0; i < n && !rd; i++) { got[ng * 2] = lba + i; got[ng * 2 + 1] = stamp(b + i * 512); ng++; }
    if (rd) memcpy(b, card + lba * 512, n * 512); else memcpy(card + lba * 512, b, n * 512);
    return 0;
}
#include "../machine/arm/bm_sd_cache.h"
#define CHECK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); return 1; } } while (0)
static uint32_t serial;
static void put(uint8_t *b, uint32_t lba, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        memset(b + i * 512, (int)rand(), 512); serial++; memcpy(b + i * 512, &serial, 4);
        want[nw * 2] = lba + i; want[nw * 2 + 1] = serial; nw++;
    }
    memcpy(model + lba * 512, b, n * 512);
}
int main(void)
{
    static uint8_t b[256 * 512];
    want = malloc(LOGN * 8); got = malloc(LOGN * 8);
    for (uint32_t i = 0; i < sizeof card; i++) card[i] = model[i] = (uint8_t)rand();
    sdc_reset();
    uint64_t now = 1000000;
    /* the copy of issue #36: 512 bytes from here, 512 bytes to there */
    for (uint32_t i = 0; i < 1024; i++) {
        CHECK(!sdc_read(100 + i, 1, b, CARD, 1));
        CHECK(!memcmp(b, model + (100 + i) * 512, 512));
        put(b, 2000 + i, 1);
        CHECK(!sdc_write(2000 + i, 1, b, 1, now)); now += 1000; sdc_tick(now);
    }
    printf("1024 x 512 bytes copied: %u commands instead of 2048\n", cmds);
    CHECK(cmds < 50);
    now += SDC_IDLE_US; sdc_tick(now);
    CHECK(!sdc_hn && !memcmp(card, model, sizeof card));
    /* never held longer than it says */
    put(b, 10, 1); CHECK(!sdc_write(10, 1, b, 1, now)); sdc_tick(now + SDC_IDLE_US - 1); CHECK(sdc_hn == 1);
    sdc_tick(now + SDC_IDLE_US); CHECK(!sdc_hn);
    /* anything goes */
    uint32_t pos[4] = { 0, 900, 1800, 2700 };
    for (int k = 0; k < 600000; k++) {
        uint32_t p = (uint32_t)rand() % 4, n = rand() % 8 ? 1u + (uint32_t)rand() % 4 : 1u + (uint32_t)rand() % 200, lba;
        if (rand() % 12 == 0) pos[p] = (uint32_t)rand() % CARD;
        if (rand() % 300 == 0) pos[p] = CARD - 1u - (uint32_t)rand() % 80;
        lba = pos[p]; if (rand() % 9 == 0 && lba) lba--;
        if (lba >= CARD) lba = 0;
        if (n > CARD - lba) n = CARD - lba;
        pos[p] = lba + n;
        if (rand() % 5 < 3) {
            CHECK(!sdc_read(lba, n, b, CARD, rand() % 50 != 0));
            if (memcmp(b, model + lba * 512, n * 512)) { printf("step %d: old data at %u + %u\n", k, lba, n); return 1; }
        } else if (nw + 256 < LOGN) {
            put(b, lba, n);
            CHECK(!sdc_write(lba, n, b, rand() % 6 != 0, now));
        }
        now += (uint32_t)rand() % 3000; if (rand() % 3) sdc_tick(now);
        CHECK(!sdc_hn || now - sdc_t0 < SDC_AGE_US + 60000);
    }
    CHECK(!sdc_flush());
    CHECK(!memcmp(card, model, sizeof card));
    CHECK(ng == nw && !memcmp(want, got, ng * 8));           /* same sectors, same contents, same order */
    /* a bad sector: the read before it works, the lost write is told, the others arrive */
    sdc_reset(); bad = 520;
    for (uint32_t i = 500; i < 520; i++) { CHECK(!sdc_read(i, 1, b, CARD, 1)); CHECK(!memcmp(b, card + i * 512, 512)); }
    CHECK(sdc_read(520, 1, b, CARD, 1));
    for (uint32_t i = 515; i < 525; i++) { memset(b, (int)i, 512); CHECK(!sdc_write(i, 1, b, 1, now)); }
    sdc_tick(now + SDC_IDLE_US);
    for (uint32_t i = 515; i < 525; i++) if (i != 520) CHECK(card[i * 512 + 7] == (uint8_t)i);
    CHECK(sdc_write(600, 1, b, 1, now)); CHECK(!sdc_write(600, 1, b, 1, now));
    printf("ok (%u sectors in the order they were written)\n", ng);
    return 0;
}
