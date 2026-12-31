/* SPDX-License-Identifier: MIT */
#include "cd32.h"

int cd32_enabled, cd32_trace;
uint32_t cd32_fault_pc;
static struct akiko chip;

/* Guest, storage and chipset cores produce. Keep the start of boot and the most recent 1024 events.
 * Core 2 snapshots under a nonblocking lock and formats after releasing it. */
struct event {
    const char *kind;
    uint32_t pc, addr, size, value;
};
/* Boot-time allocation, retained until power-off. */
#ifdef BM_CFG_HOST_TEST
#include <stdlib.h>
#else
#include <tlsf.h>
extern void *tlsf;
#endif
enum { TRACE_CAP = 128 + 1024 };
static struct event *events;

int cd32_trace_init(void)
{
    if (events) return 1;
#ifdef BM_CFG_HOST_TEST
    events = malloc(2 * TRACE_CAP * sizeof *events);
#else
    events = tlsf_malloc(tlsf, 2 * TRACE_CAP * sizeof *events);
#endif
    return events != 0;
}
static uint64_t count;
static unsigned char busy;

void cd32_event(const char *kind, uint32_t pc, uint32_t addr, unsigned size, uint32_t value)
{
    if (!cd32_trace || __atomic_test_and_set(&busy, __ATOMIC_ACQUIRE)) return;
    unsigned slot = count < 128 ? count : 128 + (count & 1023);
    events[slot] = (struct event){kind, pc, addr, size, value};
    ++count;
    __atomic_clear(&busy, __ATOMIC_RELEASE);
}

static void field(char *p, uint32_t v)
{
    for (int i = 7; i >= 0; --i, v >>= 4) p[i] = "0123456789ABCDEF"[v & 15];
}

void cd32_log(void (*put)(const char *))
{
    static uint64_t seen;
    static unsigned batches;
    if (!cd32_trace || batches >= 120 || __atomic_test_and_set(&busy, __ATOMIC_ACQUIRE)) return;
    struct event *copy = events + TRACE_CAP;
    uint64_t end = count, first = seen;
    unsigned n = 0;
    while (seen < end) {
        if (seen >= 128 && end - seen > 1024) seen = end - 1024;
        copy[n++] = events[seen < 128 ? seen : 128 + (seen & 1023)];
        ++seen;
    }
    __atomic_clear(&busy, __ATOMIC_RELEASE);
    if (!n) return;
    ++batches;
    if (end - first > n) put("CD32: trace gap\r\n");
    for (unsigned i = 0; i < n; i++) {
        struct event *e = &copy[i];
        char line[] = " pc=00000000 addr=00000000 bytes=00000000 value=00000000\r\n";
        field(line+4, e->pc);
        field(line+18, e->addr);
        field(line+33, e->size);
        field(line+48, e->value);
        put("CD32 "); put(e->kind); put(line);
    }
    if (batches == 120) put("CD32: trace limit\r\n");
}

void cd32_reset(void)
{
    akiko_reset(&chip);
#ifdef FRF_VIRTUAL_AGA
    cd32_nv_reset();
    cd32_controller_reset();
#endif
    cd32_event("reset", 0, 0, 0, 0);
}

uint32_t cd32_io(uint32_t addr, unsigned size, int write, uint32_t value)
{
#ifdef FRF_VIRTUAL_AGA
    unsigned reg = addr & 63;
    if (addr - AKIKO_BASE < 0x8000 && reg >= 4 && reg <= 40 &&
        (size == 1 || size == 2 || size == 4) && (reg & 3) + size <= 4)
        return cd32_controller_io(reg, size, write, value);
    if (addr - AKIKO_BASE < 0x8000 && reg >= 48 && reg < 52 &&
        (size == 1 || size == 2 || size == 4) && reg + size <= 52)
        return cd32_nv_io(reg-48, size, write, value, cd32_us());
#endif
    int known = akiko_access(&chip, addr, size, write, &value);
    if (cd32_trace)
        cd32_event(write ? (known ? "W" : "W?") : (known ? "R" : "R?"),
                   cd32_fault_pc, addr, size, value);
    return value;
}
