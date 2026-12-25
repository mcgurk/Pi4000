/* v1.64: the network figures in log.txt (machine/arm/bm_tcpstat.h, issue #39) */
#include <stdio.h>
#include <string.h>
#include "../machine/arm/bm_tcpstat.h"
#define CHECK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); return 1; } } while (0)
static uint8_t f[1600];
static void w(uint8_t *p, uint32_t v, int n) { while (n--) { p[n] = (uint8_t)v; v >>= 8; } }
static uint32_t now = 0xfffff000u;               /* the clock wraps on the way */
static void go(int in, uint32_t seq, uint32_t ack, uint32_t dl, int fl, uint32_t win, uint32_t gap, int scale)
{
    uint32_t th = scale >= 0 ? 24 : 20;
    memset(f, 0, sizeof f);
    w(f + 12, 0x0800, 2); f[14] = 0x45; w(f + 16, 20 + th + dl, 2); f[23] = 6;
    w(f + (in ? 26 : 30), 0xC0A80101, 4); w(f + (in ? 30 : 26), 0xC0A80102, 4);
    uint8_t *t = f + 34;
    w(t + (in ? 2 : 0), 1025, 2); w(t + (in ? 0 : 2), 445, 2);
    w(t + 4, seq, 4); w(t + 8, ack, 4); t[12] = (uint8_t)(th / 4 << 4); t[13] = (uint8_t)fl; w(t + 14, win, 2);
    if (scale >= 0) { t[20] = 1; t[21] = 3; t[22] = 3; t[23] = (uint8_t)scale; }
    now += gap;
    uint32_t n = 34 + th + dl;
    ts_frame(f, n < 60 ? 60 : n, in, now);       /* short frames are padded to 60 bytes */
}
int main(void)
{
    volatile struct bm_tcpstat *s = &bm_tcpstat;
    uint32_t a = 0xfffff000u, b = 5000;          /* the sequence numbers wrap too */
    go(0, a, 0, 0, 2, 8192, 0, 0);
    go(1, b, a + 1, 0, 0x12, 1000, 2000, 2);
    a++; b++;
    go(0, a, b, 0, 0x10, 16384, 100, -1);
    CHECK(s->pk[0] == 0 && s->pk[1] == 0);       /* padding is no data */
    memset((void *)s, 0, sizeof *s);
    /* ten blocks: 8 packets, a confirmation after 30 ms, the answer 5 ms later, the Amiga goes on after 3 ms */
    for (int k = 0; k < 10; k++) {
        for (int i = 0; i < 8; i++) { go(0, a, b, 1460, 0x18, 16384, i ? 200 : 3000, -1); a += 1460; }
        go(1, b, a, 0, 0x10, 5000, 30000, -1);
        go(1, b, a, 80, 0x18, 5000, 5000, -1); b += 80;
    }
    CHECK(s->pk[0] == 80 && s->by[0] == 116800 && s->again[0] == 0 && s->seg[0] == 1460);
    CHECK(s->pk[1] == 10 && s->by[1] == 800 && s->again[1] == 0 && s->seg[1] == 80);
    CHECK(s->n[TS_PEER_ACK] == 10 && s->us[TS_PEER_ACK] == 300000 && s->max[TS_PEER_ACK] == 30000);
    CHECK(s->n[TS_PEER_MORE] == 10 && s->us[TS_PEER_MORE] == 50000 && s->n[TS_PEER_DATA] == 0);
    CHECK(s->n[TS_AMIGA] == 9 && s->us[TS_AMIGA] == 27000 && s->n[TS_AMIGA_MORE] == 71);
    CHECK(s->flight == 8 * 1460 && s->win[0] == 20000 && s->win[1] == 16384);   /* the scale counts */
    go(0, a - 2920, b, 1460, 0x18, 16384, 300, -1);
    CHECK(s->again[0] == 1);
    go(1, b, a, 200, 0x18, 5000, 700, -1); b += 200;
    CHECK(s->n[TS_PEER_DATA] == 1 && s->us[TS_PEER_DATA] == 700);
    uint32_t n = s->n[TS_AMIGA];
    go(0, a, b, 100, 0x18, 16384, 1500000, -1); a += 100;       /* a pause */
    CHECK(s->n[TS_AMIGA] == n);
    /* the Amiga connects again from the same port, without a scale: nothing left over */
    go(0, 77, 0, 0, 2, 8192, 10, -1); go(1, 99, 78, 0, 0x12, 9000, 10, 3);
    s->win[0] = 0; s->flight = 0; n = s->again[0];
    go(1, 100, 78, 0, 0x10, 9000, 10, -1); go(0, 78, 100, 50, 0x18, 8192, 10, -1);
    CHECK(s->win[0] == 9000 && s->again[0] == n && s->flight == 50);
    /* rubbish of every length: nothing read past its end (ASan) */
    for (uint32_t l = 0; l < 80; l++) for (int v = 0; v < 256; v += 5) {
        uint8_t x[80]; memset(x, v, sizeof x); x[12] = 8; x[13] = 0; x[14] = (uint8_t)(0x40 | (v & 15)); x[20] = x[21] = 0; x[23] = 6; w(x + 16, l > 14 ? l - 14 : 0, 2);
        uint8_t y[80]; memcpy(y, x, l); ts_frame(y, l, v & 1, now);
    }
    puts("ok");
    return 0;
}
