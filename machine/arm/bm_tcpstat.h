/* bm_tcpstat.h - Pi4000 v1.64: where a copy over the Amiga's network waits
 * (issue #39). Included by bm_anet.c, which shows it every frame that goes
 * from the Amiga to the WLAN and back; it only looks, nothing is changed or
 * held up. bm_log.c writes the figures of each second into log.txt.
 *
 * Between two frames of a connection somebody is being waited for, and the
 * direction of the two says who:
 *   Amiga -> other side   the other side (or the WLAN): for a bare
 *                         confirmation, or for data (its answer)
 *   other side -> same    the other side has more to send
 *   other side -> Amiga   the Amiga
 *   Amiga -> Amiga        the Amiga has more to send
 * Gaps over a second are a pause, not a wait. Only headers are looked at.
 * No kernel calls: tests/test_v164_tcpstat.c runs it on the PC.
 * SPDX-License-Identifier: MIT
 */
#ifndef BM_TCPSTAT_H
#define BM_TCPSTAT_H
#include <stdint.h>

enum { TS_PEER_ACK, TS_PEER_DATA, TS_PEER_MORE, TS_AMIGA, TS_AMIGA_MORE, TS_WAITS };
struct bm_tcpstat {
    uint32_t n[TS_WAITS], us[TS_WAITS];          /* running totals */
    uint32_t pk[2], by[2], again[2];             /* [0] out, [1] in: with data, its bytes, sent again */
    uint32_t pick_n, pick_us;                    /* frames ready until the Amiga had taken them */
    uint32_t max[TS_WAITS], pick_max;            /* highest since the log looked (it sets them to 0) */
    uint32_t flight, win[2], seg[2];             /* bytes out and not confirmed; window [0] the other
                                                    side's, [1] the Amiga's; largest packet */
};
extern volatile struct bm_tcpstat bm_tcpstat;
#ifndef BM_TCPSTAT_TYPES                         /* bm_log.c wants the figures only */
volatile struct bm_tcpstat bm_tcpstat;

#define TS_CONN 4
static struct tsconn {
    uint32_t ip, ports, t;
    uint32_t top[2], ack;                        /* highest sequence number out / in; confirmed by the other side */
    uint8_t  used, last, have[2], sc[2], syn[2];
} ts_c[TS_CONN];

static uint32_t ts_be(const uint8_t *p, int n) { uint32_t v = 0; while (n--) v = v << 8 | *p++; return v; }
static void ts_max(volatile uint32_t *m, uint32_t v) { if (v > *m) *m = v; }

/* e: an Ethernet frame, n bytes. in: 0 from the Amiga, 1 to it. us: a clock that wraps */
static void ts_frame(const uint8_t *e, uint32_t n, int in, uint32_t us)
{
    if (n < 54 || e[12] != 8 || e[13] || (e[14] >> 4) != 4 || e[23] != 6) return;
    if (ts_be(e + 20, 2) & 0x3fffu) return;                       /* a fragment */
    uint32_t hl = (e[14] & 15u) * 4u, len = ts_be(e + 16, 2);
    if (hl < 20 || len > n - 14 || len < hl + 20) return;
    const uint8_t *t = e + 14 + hl;
    uint32_t th = (t[12] >> 4) * 4u;
    if (th < 20 || len < hl + th) return;
    uint32_t dl = len - hl - th, seq = ts_be(t + 4, 4), fl = t[13], win = ts_be(t + 14, 2);
    uint32_t ip = ts_be(e + (in ? 26 : 30), 4);
    uint32_t ports = in ? ts_be(t + 2, 2) << 16 | ts_be(t, 2) : ts_be(t, 4);      /* the Amiga's first */

    struct tsconn *c = 0, *old = &ts_c[0];
    for (int i = 0; i < TS_CONN; i++) {
        struct tsconn *k = &ts_c[i];
        if (k->used && k->ip == ip && k->ports == ports) { c = k; break; }
        if (!k->used || (old->used && us - k->t > us - old->t)) old = k;
    }
    if (!c || ((fl & 2) && !in)) {                                /* new, or the Amiga connects again */
        if (!c) c = old;
        *c = (struct tsconn){ .ip = ip, .ports = ports, .t = us, .used = 1, .last = 2 };
    }
    if (c->last < 2) {
        uint32_t gap = us - c->t;
        int w = in ? (c->last ? TS_PEER_MORE : dl ? TS_PEER_DATA : TS_PEER_ACK) : c->last ? TS_AMIGA : TS_AMIGA_MORE;
        if (gap < 1000000u) {
            bm_tcpstat.n[w]++;
            bm_tcpstat.us[w] += gap;
            ts_max(&bm_tcpstat.max[w], gap);
        }
    }
    c->t = us;
    c->last = (uint8_t)in;

    if (fl & 2) {                                                 /* SYN: its window scale, if it has one */
        c->syn[in] = 1;
        c->sc[in] = 0;
        for (uint32_t o = 20; o < th && t[o]; ) {
            if (t[o] == 1) { o++; continue; }
            if (o + 1 >= th || t[o + 1] < 2 || o + t[o + 1] > th) break;
            if (t[o] == 3 && t[o + 1] == 3) { c->sc[in] = t[o + 2] > 14 ? 14 : t[o + 2]; c->syn[in] = 2; }
            o += t[o + 1];
        }
    } else ts_max(&bm_tcpstat.win[!in], win << (c->syn[0] == 2 && c->syn[1] == 2 ? c->sc[in] : 0));   /* both must have it */
    if (dl) {
        bm_tcpstat.pk[in]++;
        bm_tcpstat.by[in] += dl;
        ts_max(&bm_tcpstat.seg[in], dl);
        if (c->have[in] && (int32_t)(seq - c->top[in]) < 0) bm_tcpstat.again[in]++;
        if (!c->have[in] || (int32_t)(seq + dl - c->top[in]) > 0) c->top[in] = seq + dl;
        c->have[in] = 1;
    }
    if (in && (fl & 0x10)) c->ack = ts_be(t + 8, 4);
    if (!in && dl && c->ack && (int32_t)(c->top[0] - c->ack) > 0) ts_max(&bm_tcpstat.flight, c->top[0] - c->ack);
}
#endif  /* figures only */
#endif
