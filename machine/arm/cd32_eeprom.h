/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
#include <string.h>

/* 24C08. Master changes SDA while SCL is low, slave drives on falling edges.
 * All time arguments are monotonic microseconds. */
enum ee_phase { EE_IDLE, EE_CONTROL, EE_ADDR, EE_DATA, EE_SEND, EE_MASTER_ACK };
struct cd32_eeprom {
    uint8_t bytes[1024], page[16];
    uint16_t pos, mask;
    uint8_t lines, dir, latch, low, bits, shift, ack;
    enum ee_phase phase, next;
    uint64_t ready;
    uint32_t generation, write_us;
};

static inline void ee_reset(struct cd32_eeprom *e)
{
    e->phase = EE_IDLE;
    e->lines = e->latch = 0xc0;
    e->low = e->bits = e->dir = e->mask = 0;
}

static inline uint8_t ee_pins(const struct cd32_eeprom *e)
{
    return e->lines & (e->low ? 0x80 : 0xc0);
}

static inline enum ee_phase ee_receive(struct cd32_eeprom *e, uint64_t now)
{
    uint8_t v = e->shift;
    switch (e->phase) {
    case EE_CONTROL:
        if ((v >> 4) != 10 || now < e->ready) return EE_IDLE;
        if (v & 1) return EE_SEND; /* current address, including block */
        e->pos = (v & 6u) << 7;
        return EE_ADDR;
    case EE_ADDR:
        e->pos |= v;
        return EE_DATA;
    case EE_DATA:
        e->page[e->pos & 15] = v;
        e->mask |= 1u << (e->pos & 15);
        e->pos = (e->pos & ~15u) | ((e->pos + 1) & 15);
        return EE_DATA;
    default:
        return EE_IDLE;
    }
}

static inline void ee_drive(struct cd32_eeprom *e, uint64_t now)
{
    uint8_t old = e->lines;
    uint8_t pins = (e->latch | ~e->dir) & 0xc0;
    e->lines = pins;
    if ((old & pins & 0x80) && ((old ^ pins) & 0x40) && !e->low) {
        if (!(pins & 0x40)) {
            e->phase = EE_CONTROL; /* START or repeated START */
        } else {
            if (e->mask) {
                for (unsigned i = 0; i < 16; i++)
                    if (e->mask & (1u << i)) e->bytes[(e->pos & ~15u) + i] = e->page[i];
                e->generation++;
                e->ready = now + e->write_us;
            }
            e->phase = EE_IDLE;
        }
        e->mask = e->bits = e->shift = 0;
        return;
    }
    if (!((old ^ pins) & 0x80) || e->phase == EE_IDLE) return;
    if (pins & 0x80) {
        if (e->phase == EE_MASTER_ACK) {
            e->ack = !(pins & 0x40);
        } else if (e->phase == EE_SEND) {
            e->bits++;
        } else if (++e->bits <= 8) {
            e->shift = (e->shift << 1) | ((pins >> 6) & 1);
            if (e->bits == 8) e->next = ee_receive(e, now);
        }
        return;
    }
    if (e->phase == EE_MASTER_ACK) {
        e->phase = e->ack ? EE_SEND : EE_IDLE;
    } else if (e->phase == EE_SEND) {
        if (e->bits == 8) {
            e->pos = (e->pos + 1) & 1023;
            e->low = e->bits = 0;
            e->phase = EE_MASTER_ACK;
        }
    } else if (e->bits == 8) {
        e->low = e->next != EE_IDLE;
    } else if (e->bits == 9) {
        e->low = e->bits = e->shift = 0;
        e->phase = e->next;
    }
    if (e->phase == EE_SEND) e->low = !(e->bytes[e->pos] & (0x80u >> e->bits));
}

/* Apply both pins together on a long access, including the direction byte. */
static inline uint32_t ee_port(struct cd32_eeprom *e, unsigned off, unsigned n,
                               int write, uint32_t value, uint64_t now)
{
    unsigned shift = 8 * (4 - off - n);
    uint32_t mask = UINT32_MAX >> (32 - 8*n);
    if (!write) return (((uint32_t)ee_pins(e)<<24 | (uint32_t)e->dir<<8) >> shift) & mask;
    uint32_t word = value << shift;
    if (!off) e->latch = word >> 24;
    if (off <= 2 && off+n > 2) e->dir = (word >> 8) & 0xc0;
    ee_drive(e, now);
    return value;
}
