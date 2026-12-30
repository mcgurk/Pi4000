/* frf_z2ram.c - Pi4000: an 8 MB Zorro II Fast RAM card at $200000-$9fffff
 * (issue #63), for programs that only know 24-bit addresses. Off as shipped:
 * F11 -> Memory -> Fast RAM: 8 MB, "fastmem_size=8" with "z3mem_size=0" in
 * the .uae file. Then it is the only Fast RAM: AmigaOS hands out the memory
 * above 16 MB first, and such programs do not ask for anything else.
 *
 * Its memory is taken from the end of the Pi's first block of RAM before the
 * Amiga is given the rest (start.c), and only if the card is in. Emu68's own
 * z2ram.c uses the Pi's memory at the very same addresses instead.
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <boards.h>
#include <mmu.h>
#include <support.h>

#define Z2_BYTES (8u << 20)

uintptr_t bm_z2ram_phys;                    /* 0: no card */
volatile uint32_t bm_z2ram_code;            /* cache.c: where it is, 0 before it is configured */

#define AC_NIB(n) ((uint16_t)(((n) & 0x0fu) << 12))
#define AC_DIR(b) AC_NIB((b) >> 4), AC_NIB(b)
#define AC_INV(b) AC_NIB((~(b)) >> 4), AC_NIB(~(b))

static uint16_t z2_rom[32] = {
    AC_DIR(0xE0),                           /* Zorro II, memory for the system's list, 8 MB */
    AC_INV(0x12),
    AC_INV(0x80),                           /* belongs into the 8 MB space */
    AC_INV(0x00),
    AC_INV(0x6D), AC_INV(0x73),
    AC_INV(0x00), AC_INV(0x00), AC_INV(0x00), AC_INV(0x02),
    AC_INV(0x00), AC_INV(0x00), AC_INV(0x00), AC_INV(0x00),
    AC_INV(0x00), AC_INV(0x00)
};

static void z2_map(struct ExpansionBoard *board)
{
    if (!bm_z2ram_phys) return;
    kprintf("[BOARD] Zorro II Fast RAM at %08x-%08x, phys %p\n",
            board->map_base, board->map_base + Z2_BYTES - 1, bm_z2ram_phys);
    mmu_map(bm_z2ram_phys, board->map_base, Z2_BYTES,
            MMU_ACCESS | MMU_ISHARE | MMU_ALLOW_EL0 | MMU_ATTR_CACHED, 0);
    __asm__ volatile("dsb ish; isb" ::: "memory");
    bm_z2ram_code = board->map_base;
}

static struct ExpansionBoard z2_board = { z2_rom, Z2_BYTES, 0, 0, 0, z2_map };
static void * __attribute__((used, section(".boards.z2"))) z2_board_ref = &z2_board;

/* Right before the Amiga is switched on: the Pi's own memory, which it sees at
   the Pi's addresses from 16 MB on, goes out of its sight. A Kickstart 3.x
   looks for memory there by itself, as on a real A4000 (motherboard and CPU
   slot), whatever the device tree says. The kernel uses other addresses. */
void bm_hide_fast_ram(int console)
{
    if (!console && !bm_z2ram_phys) return;
    for (int i = 0; i < 64 && sys_memory[i].mb_Size; i++) {
        uint64_t a = sys_memory[i].mb_Base, e = a + sys_memory[i].mb_Size;
        if (e > 0xf2000000u) e = 0xf2000000u;
        if (a >= 0x01000000u && a < e) mmu_unmap(a, e - a);
    }
    __asm__ volatile("dsb ishst; tlbi vmalle1is; dsb ish; isb" ::: "memory");
    if (console) return;
    kprintf("[BOARD] the Zorro II card is the only Fast RAM\n");
}

/* the end of a block of RAM for the card; returns what is left of the block */
uintptr_t bm_z2ram_take(uintptr_t base, uintptr_t size)
{
    uintptr_t end = (base + size) & ~(uintptr_t)0x1fffff;
    if (size < (64u << 20)) { kprintf("[BOARD] Zorro II Fast RAM: no room\n"); return size; }
    bm_z2ram_phys = end - Z2_BYTES;
    z2_board.enabled = 1;
    return bm_z2ram_phys - base;
}
