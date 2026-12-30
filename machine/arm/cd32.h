/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
#include "cd32_akiko.h"

#define CD32_HALF 524288u
#define CD32_EXT  0xe00000u
#define CD32_KICK 0xf80000u
#define CD32_EXT_CRC  0x87746be2u
#define CD32_KICK_CRC 0x1e62d4a5u

static inline uint32_t cd32_crc(const uint8_t *p, unsigned n)
{
    uint32_t c = UINT32_MAX;
    while (n--) {
        c ^= *p++;
        for (int j = 0; j < 8; j++)
            c = (c >> 1) ^ ((0u - (c & 1u)) & 0xedb88320u);
    }
    return ~c;
}

static inline uint32_t cd32_be32(const uint8_t *p)
{
    return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3];
}

static inline int cd32_valid(uint32_t ext, uint32_t kick, uint32_t pc)
{
    return ext == CD32_EXT_CRC && kick == CD32_KICK_CRC &&
           pc >= CD32_KICK && pc < 0x1000000 && !(pc & 1);
}

/* No speculative 24-bit masking. High addresses must retain Emu68 semantics. */
static inline int cd32_bank(uint64_t a)
{
    return a - AKIKO_BASE < 65536u;
}

extern int cd32_enabled, cd32_trace;
extern uint32_t cd32_fault_pc;
void cd32_reset(void);
uint32_t cd32_io(uint32_t addr, unsigned size, int write, uint32_t value);
void cd32_event(const char *kind, uint32_t pc, uint32_t addr, unsigned size, uint32_t value);
void cd32_log(void (*put)(const char *));
