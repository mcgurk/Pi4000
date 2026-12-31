/* SPDX-License-Identifier: MIT
 * Empty CD32 drive. The caller serialises register and scanline operations
 * with the AGA lock. No media backend or sector transfer in this revision. */
#pragma once
#include <stdint.h>
#include <string.h>
#include "cd32.h"

enum {
    CD_SUB = 0x80000000u, CD_TX_READY = 0x40000000u, CD_RX_READY = 0x20000000u,
    CD_RX_END = 0x10000000u, CD_TX_END = 0x08000000u, CD_PBX = 0x04000000u,
    CD_OVERFLOW = 0x02000000u,
    CD_TX_DMA = 0x40000000u, CD_RX_DMA = 0x20000000u,
    CD_SLOTS = 0x08000000u, CD_SECTOR = 0x04000000u
};

struct cd32_drive {
    uint32_t pending, enable, flags, data, base;
    uint16_t slots;
    uint8_t tx, rx, tx_end, rx_end, tx_delay, rx_delay;
    uint8_t cmd[13], reply[21], used, position, length, due, last, led, fault;
};

static inline void drive_reset(struct cd32_drive *d)
{
    *d = (struct cd32_drive){ .pending = CD_SUB };
}

static inline unsigned drive_irq(const struct cd32_drive *d)
{
    return d->pending & d->enable;
}

/* Return only bits to SET. Paula owns the latch. Acknowledging a device
 * source must never issue a clear to the shared PORTS line. */
static inline unsigned drive_ports(const struct cd32_drive *d, int cia, unsigned latched)
{
    return (drive_irq(d) || cia) && !(latched & 8) ? 8 : 0;
}

static inline void drive_dispatch(struct cd32_drive *d)
{
    uint8_t tag = d->cmd[0], op = tag & 15, sum = 0;
    for (unsigned i = 0; i < d->used; i++) sum += d->cmd[i];
    memset(d->reply, 0, sizeof d->reply);
    d->reply[0] = tag;
    unsigned n = 2;
    if (op > 7 || sum != 255) {
        d->reply[0] = (tag & 0xf0) | 5;
        d->reply[1] = op > 7 ? 0x81 : 0x89;
    } else switch (op) {
    case 0: n = 1; break;
    case 1: case 2: case 3: d->reply[1] = 0xf9; break; /* empty, lid closed */
    case 4: d->reply[1] = 1; break;
    case 5:
        d->led = d->cmd[1] & 1;
        d->reply[1] = d->led;
        if (!(d->cmd[1] & 0x80)) n = 0;
        break;
    case 6: n = 15; break; /* no active Q */
    case 7:
        d->reply[1] = 1;
        memcpy(d->reply+2, "CHINON  O-658-2 24", 18);
        n = 20;
        break;
    }
    d->used = d->position = 0;
    if (n) {
        uint8_t check = 255;
        for (unsigned i = 0; i < n; i++) check -= d->reply[i];
        d->reply[n] = check;
        d->length = n + 1;
        d->pending |= CD_RX_READY;
    } else d->pending |= CD_TX_READY;
    if (cd32_trace) cd32_event("drive reply", 0, tag, d->length, d->reply[1]);
}

static inline void drive_feed(struct cd32_drive *d, uint8_t b)
{
    if (d->due || d->length) return;
    d->cmd[d->used++] = b;
    unsigned op = d->cmd[0] & 15;
    unsigned packet = op == 4 ? 13 : (op == 1 || op == 5) ? 3 : op > 7 ? 1 : 2;
    if (d->used == packet) d->due = 1;
}

static inline uint8_t drive_take(struct cd32_drive *d)
{
    if (d->length) {
        d->last = d->reply[d->position++];
        if (d->position == d->length) {
            d->length = 0;
            d->pending &= ~CD_RX_READY;
            d->pending |= CD_TX_READY;
        }
    }
    return d->last;
}

/* A compare write arms a three-line delay. Consume one command byte
 * per line. A complete packet is acted on at the next line boundary. */
static inline void drive_line(struct cd32_drive *d, volatile uint8_t *ram, uint32_t size)
{
    if (d->tx_delay) d->tx_delay--;
    if (d->rx_delay) d->rx_delay--;
    if (d->due && !--d->due) drive_dispatch(d);
    int rx = !d->rx_delay && (d->flags & CD_RX_DMA) && d->length && d->rx != d->rx_end;
    int tx = !d->tx_delay && (d->flags & CD_TX_DMA) && !(d->flags & CD_SECTOR) &&
             !d->length && d->tx != d->tx_end;
    if (!rx && !tx) return;
    if (!ram || size < 1024 || d->base > size - 1024) {
        if (!d->fault) cd32_event("drive invalid ring", 0, d->base, 1024, size);
        d->fault = 1;
        return;
    }
    if (rx) {
        while (d->length && d->rx != d->rx_end) {
            uint32_t a = d->base + d->rx++;
            ram[a] = drive_take(d);
            if (cd32_trace) cd32_event("RX", 0, a, 1, d->last);
        }
        if (d->rx == d->rx_end) d->pending |= CD_RX_END;
    } else {
        uint32_t a = d->base + 512 + d->tx++;
        uint8_t b = ram[a];
        if (cd32_trace) cd32_event("TX", 0, a, 1, b);
        drive_feed(d,b);
        if (d->tx == d->tx_end) d->pending |= CD_TX_END;
    }
}

static inline uint8_t drive_byte(struct cd32_drive *d, unsigned reg, int write, uint8_t v)
{
    unsigned shift = 8 * (3 - (reg & 3));
    if (!write) {
        if (reg < 8) return d->pending >> shift;
        if (reg < 16) return d->enable >> shift;
        if (reg < 32) {
            switch (reg & 3) {
            case 0: return 0xc2;
            case 1: return d->tx;
            case 2: return d->rx;
            default: return 0;
            }
        }
        if (reg == 32) return d->slots >> 8;
        if (reg == 33) return d->slots;
        if (reg >= 36 && reg < 40) return d->flags >> shift;
        if (reg == 40 && !(d->flags & CD_RX_DMA)) return drive_take(d);
        return 0;
    }
    uint32_t *target = NULL, mask = 0;
    switch (reg & ~3u) {
    case 8: target = &d->enable; mask = 0xff000000u; break;
    case 16: target = &d->data; mask = 0xfff000; break;
    case 20: target = &d->base; mask = 0xfffc00; d->fault = 0; break;
    case 36: target = &d->flags; mask = 0xff800000u; break;
    }
    if (target) {
        uint32_t old = *target;
        *target = ((old & ~(255u << shift)) | ((uint32_t)v << shift)) & mask;
        if (!(d->flags & CD_SLOTS)) d->slots = 0;
        if (target == &d->flags && (~old & d->flags & CD_SECTOR)) d->pending &= ~CD_OVERFLOW;
    } else switch (reg) {
    case 0x18: d->pending &= ~CD_SUB; break;
    case 0x1d: d->pending &= ~CD_TX_END; d->tx_end = v; d->tx_delay = 3; break;
    case 0x1f: d->pending &= ~CD_RX_END; d->rx_end = v; d->rx_delay = 3; break;
    case 0x20: case 0x21:
        if (d->flags & CD_SLOTS) d->slots |= v << (reg == 32 ? 8 : 0);
        d->pending &= ~CD_PBX;
        break;
    case 0x28:
        if (!(d->flags & CD_TX_DMA)) {
            d->pending &= ~CD_TX_READY;
            drive_feed(d,v);
            if (!d->due && !d->length) d->pending |= CD_TX_READY;
        }
        break;
    }
    return v;
}

static inline uint32_t drive_access(struct cd32_drive *d, unsigned reg, unsigned n,
                                    int write, uint32_t value)
{
    uint32_t result = 0;
    for (unsigned i = 0; i < n; i++) {
        unsigned shift = 8*(n-1-i);
        result |= (uint32_t)drive_byte(d,reg+i,write,value >> shift) << shift;
    }
    return result;
}
