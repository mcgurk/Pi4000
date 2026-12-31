/* SPDX-License-Identifier: MIT
 * CD32 drive. The caller serialises register and scanline operations
 * with the AGA lock. */
#pragma once
#include <stdint.h>
#include <string.h>
#include "cd32.h"
#include "cd32_media.h"

enum {
    CD_SUB = 0x80000000u, CD_TX_READY = 0x40000000u, CD_RX_READY = 0x20000000u,
    CD_RX_END = 0x10000000u, CD_TX_END = 0x08000000u, CD_PBX = 0x04000000u,
    CD_OVERFLOW = 0x02000000u,
    CD_TX_DMA = 0x40000000u, CD_RX_DMA = 0x20000000u,
    CD_SLOTS = 0x08000000u, CD_SECTOR = 0x04000000u
};

struct cd32_drive {
    uint32_t pending, enable, flags, data, base;
    struct cd32_media *media;
    unsigned serial, playing, removed, sub_lba, sub_count;
    uint8_t sub_end;
    unsigned start, counter, ticks, toc, toc_ticks;
    uint8_t announced, reading, fast;
    uint16_t slots;
    uint8_t tx, rx, tx_end, rx_end, tx_delay, rx_delay;
    uint8_t cmd[13], reply[21], used, position, length, due, last, led, fault;
};

static inline void drive_reset(struct cd32_drive *d)
{
    *d = (struct cd32_drive){ .pending = CD_SUB, .sub_end=0xc2, .sub_lba=UINT32_MAX };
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

static inline void drive_result(struct cd32_drive *d, unsigned n)
{
    uint8_t sum=255;
    for (unsigned i=0; i<n; i++) sum-=d->reply[i];
    d->reply[n]=sum;
    d->length=n+1;
    d->position=0;
    d->pending|=CD_RX_READY;
}

static inline int drive_time(const uint8_t *p)
{
    unsigned v=0;
    for (unsigned i=0; i<3; i++) {
        unsigned x=p[i];
        if ((x&15)>9 || x>>4>9) return -1;
        x=(x>>4)*10+(x&15);
        if ((i==1 && x>=60) || (i==2 && x>=75)) return -1;
        v=v*(i==2 ? 75 : 60)+x;
    }
    return v;
}

static inline void drive_silence(struct cd32_drive *d)
{
    if (d->playing) d->pending &= ~CD_SUB;
    d->sub_lba=UINT32_MAX;
    d->sub_count=0;
    d->playing=0;
    if (d->media) __atomic_store_n(&d->media->transport,0,__ATOMIC_RELEASE);
}

/* Caller holds the chipset lock. Storage has finished using the old disc.
 * Keep the ROM's ring addresses, IRQ enables and pending command replies. */
static inline void drive_change(struct cd32_drive *d, const struct cd32_toc *toc)
{
    struct cd32_media *m=d->media;
    drive_silence(d);
    d->removed=!!m->toc.sectors;
    d->reading=d->toc=d->announced=d->slots=0;
    d->pending &= ~(CD_PBX|CD_OVERFLOW);
    m->state=0;
    m->toc=*toc;
}

static inline unsigned drive_track(const struct cd32_toc *toc, unsigned pos)
{
    unsigned t=0;
    while (t+1<toc->tracks && toc->start[t+1]-toc->pregap[t+1]<=pos) t++;
    return t;
}

/* Both Q transports report INDEX 00 counting down to INDEX 01. */
static inline void drive_q_position(const struct cd32_toc *toc, unsigned pos, uint8_t *q)
{
    unsigned t=drive_track(toc,pos), start=toc->start[t];
    q[0]=toc->data[t] ? 0x41 : 1;
    q[1]=cd_bcd(t+1);
    q[2]=pos>=start;
    cd_msf(q+3,pos>=start ? pos-start : start-pos);
    q[6]=0;
    cd_msf(q+7,pos+150);
}

static inline void drive_audio_event(struct cd32_drive *d)
{
    uint64_t report=__atomic_load_n(&d->media->report,__ATOMIC_ACQUIRE);
    if ((report>>41)!=d->serial) return;
    unsigned state=(report>>32)&255;
    if (state==CD_AUDIO_ON || state==CD_AUDIO_PAUSE) {
        if (d->playing==2) return;
        d->playing=2;
        d->reply[1]=0x0b;
    } else {
        drive_silence(d);
        d->reply[1]=state==CD_AUDIO_END ? 1 : 0x81;
    }
    d->reply[0]=4;
    drive_result(d,2);
    cd32_event("CD audio status",0,(unsigned)report,0,d->reply[1]);
}

static inline void drive_frame(struct cd32_drive *d)
{
    struct cd32_media *m=d->media;
    if (d->toc_ticks) d->toc_ticks--;
    if (d->length || d->used || d->due) return;
    if (d->removed) {
        d->removed=0;
        d->reply[0]=10;
        d->reply[1]=0;
        drive_result(d,2);
        cd32_event("CD ejected",0,0,0,0);
    } else if (!d->announced) {
        d->announced=1;
        d->reply[0]=10;
        d->reply[1]=1;
        drive_result(d,2);
        cd32_event("CD inserted",0,0,0,m->toc.sectors);
    } else if (d->playing) drive_audio_event(d);
    else if (d->toc && !d->toc_ticks) {
        unsigned count=d->toc-1, point=count/3;
        uint8_t *r=d->reply;
        memset(r,0,15);
        r[0]=6; r[1]=10; r[3]=m->toc.data[point<3 ? 0 : point-3] ? 0x41 : 1;
        r[5]=point<3 ? 0xa0+point : cd_bcd(point-2);
        cd_msf(r+6,99*4500+24*75+count);
        if (point<2) r[10]=point ? cd_bcd(m->toc.tracks) : 1;
        else cd_msf(r+10,150+(point==2 ? m->toc.sectors : m->toc.start[point-3]));
        drive_result(d,15);
        if (++d->toc > 3*(m->toc.tracks+3)) d->toc=0;
        d->toc_ticks=208;
        if (!(count%3)) cd32_event("CD TOC",0,r[5],3,cd32_be32(r+9));
    }
}

/* A CUE has no physical P-W samples. Synthesize the current position Q
 * packet and interleave its 96 bits into bit 6 of the raw subcode. */
static inline void drive_subcode(struct cd32_drive *d, volatile uint8_t *ram, uint32_t size)
{
    if (!(d->flags&CD_SUB) || d->playing!=2 || (d->pending&CD_SUB)) return;
    uint64_t report=__atomic_load_n(&d->media->report,__ATOMIC_ACQUIRE);
    unsigned pos=(unsigned)report;
    const struct cd32_toc *toc=&d->media->toc;
    if ((report>>41)!=d->serial || ((report>>32)&255)!=CD_AUDIO_ON ||
        pos>=toc->sectors || pos==d->sub_lba) return;
    if (!ram || size<1024 || d->base>size-1024) return;
    uint8_t q[12];
    drive_q_position(toc,pos,q);
    uint16_t crc=0;
    for (unsigned i=0;i<10;i++) {
        crc^=(uint16_t)q[i]<<8;
        for (int j=0;j<8;j++) crc=(crc<<1)^((crc&0x8000) ? 0x1021 : 0);
    }
    crc^=0xffff;
    q[10]=crc>>8;
    q[11]=crc;
    unsigned offset=d->sub_end>=128 ? 0 : 128;
    unsigned a=d->base+256+offset;
    for (unsigned i=0;i<96;i++)
        ram[a+i]=(q[i>>3]&(128u>>(i&7))) ? 0x40 : 0;
    ram[a+96]=ram[a+97]=255;
    ram[a+98]=ram[a+99]=0;
    d->sub_end=offset+100;
    d->sub_lba=pos;
    d->pending|=CD_SUB;
    if (d->sub_count++<4 || !(pos%75)) cd32_event("CD subQ",0,a,100,pos);
}

static inline void drive_sector(struct cd32_drive *d, volatile uint8_t *ram, uint32_t size)
{
    struct cd32_media *m=d->media;
    if (!d->reading || !(d->flags&CD_SECTOR) || !(d->flags&CD_SLOTS) || !d->slots) return;
    if (d->ticks) d->ticks--;
    unsigned lba=d->start+d->counter;
    unsigned state=__atomic_load_n(&m->state,__ATOMIC_ACQUIRE);
    if (state==1) return;
    if (!state || m->lba!=lba) {
        m->lba=lba;
        __atomic_store_n(&m->state,1,__ATOMIC_RELEASE);
        return;
    }
    if (d->ticks) return;
    unsigned slot=15;
    while (!(d->slots & (1u<<slot))) slot--;
    unsigned a=d->data+4096*slot;
    if (state==3 || !ram || size<4096 || a>size-4096) {
        d->pending|=CD_OVERFLOW;
        d->reading=0;
        cd32_event("CD DMA error",0,a,2352,lba);
    } else {
        for (unsigned i=0; i<2352; i++)
            ram[a+i]=i<3 ? 0 : i==3 ? d->counter&31 : m->raw[i];
        for (unsigned i=0; i<146; i++) ram[a+0xc00+i]=0;
        d->slots &= ~(1u<<slot);
        d->pending|=CD_PBX;
        if (d->counter<4 || !(d->counter&63)) cd32_event("CD DMA",0,a,2352,lba);
        d->counter++;
        d->ticks=d->fast ? 104 : 208;
    }
    __atomic_store_n(&m->state,0,__ATOMIC_RELEASE);
}

static inline void drive_dispatch(struct cd32_drive *d)
{
    uint8_t tag = d->cmd[0], op = tag & 15, sum = 0;
    for (unsigned i = 0; i < d->used; i++) sum += d->cmd[i];
    memset(d->reply, 0, sizeof d->reply);
    d->reply[0] = tag;
    unsigned n = 2;
    int disc=d->media && d->media->toc.sectors;
    if (op > 7 || sum != 255) {
        d->reply[0] = (tag & 0xf0) | 5;
        d->reply[1] = op > 7 ? 0x81 : 0x89;
    } else switch (op) {
    case 0: n = 1; break;
    case 1: case 2: case 3:
        if (op!=3) d->toc=0;
        d->reply[1]=disc ? (op==1 ? 0 : d->playing ? 9 : 1) : 0xf9;
        if (op==1) {
            d->reading=0;
            drive_silence(d);
        } else if (d->playing) {
            uint64_t req=__atomic_load_n(&d->media->transport,__ATOMIC_RELAXED);
            req=(req&~(1ULL<<40)) | ((uint64_t)(op==2)<<40);
            __atomic_store_n(&d->media->transport,req,__ATOMIC_RELEASE);
            cd32_event(op==2 ? "CD pause" : "CD resume",0,0,0,0);
        }
        break;
    case 4: {
        drive_silence(d);
        int f=drive_time(d->cmd+1);
        d->reading=d->toc=0;
        if (!disc) d->reply[1]=1;
        else if (f<0) d->reply[1]=0x81;
        else if (d->cmd[7]&128) {
            if (f<150 || (unsigned)(f-150)>=d->media->toc.sectors) d->reply[1]=0x81;
            else {
                d->start=f-150;
                d->counter=0;
                d->fast=!!(d->cmd[8]&64);
                d->ticks=d->fast ? 104 : 208;
                d->reading=1;
                d->reply[1]=2;
                cd32_event("CD seek",0,d->start,1+d->fast,cd32_be32(d->cmd+4)>>8);
            }
        } else if (f<150) {
            d->toc=1;
            d->toc_ticks=208;
        } else {
            unsigned start=f-150, limit=d->media->toc.sectors;
            int end=drive_time(d->cmd+4);
            if (end>150 && (unsigned)(end-150)<limit) limit=end-150;
            if (start>=limit) d->reply[1]=0x81;
            else {
                d->serial=d->serial%0x3fffff+1;
                d->playing=1;
                uint64_t req=((uint64_t)d->serial<<41) | ((uint64_t)(start+1)<<20) | limit;
                __atomic_store_n(&d->media->transport,req,__ATOMIC_RELEASE);
                d->reply[1]=0x42;
                cd32_event("CD play",0,start,0,limit);
            }
        }
        break;
    }
    case 5:
        d->led = d->cmd[1] & 1;
        d->reply[1] = d->led;
        if (!(d->cmd[1] & 0x80)) n = 0;
        break;
    case 6:
        n=15;
        if (d->playing) {
            uint64_t report=__atomic_load_n(&d->media->report,__ATOMIC_ACQUIRE);
            if ((report>>41)!=d->serial) break;
            unsigned pos=(unsigned)report;
            const struct cd32_toc *toc=&d->media->toc;
            drive_q_position(toc,pos,d->reply+3);
        }
        break;
    case 7:
        d->reply[1] = 1;
        memcpy(d->reply+2, "CHINON  O-658-2 24", 18);
        n = 20;
        break;
    }
    d->used = d->position = 0;
    if (n) drive_result(d,n); else d->pending |= CD_TX_READY;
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
    if (d->media && (d->media->toc.sectors || d->removed)) {
        drive_frame(d);
        drive_subcode(d,ram,size);
        drive_sector(d,ram,size);
    }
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
            case 0: return d->sub_end;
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
        /* Drop the power-on latch when arming audio subcode capture.
         * Acknowledge via $18 without changing the last completed offset. */
        if (target==&d->flags && ((old^d->flags)&CD_SUB)) {
            d->pending &= ~CD_SUB;
            d->sub_lba=UINT32_MAX;
        }
        if (!(d->flags & CD_SLOTS)) d->slots = 0;
        if (target == &d->flags && (~old & d->flags & CD_SECTOR)) {
            d->pending &= ~CD_OVERFLOW;
            d->counter=0;
        }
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
