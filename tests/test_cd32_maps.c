/* Exercise the 1 MiB branch and overlay call from start.c with a fake MMU.
 * SPDX-License-Identifier: MIT */
#include <assert.h>
#include <string.h>
#include "cd32.h"
#define MMU_ACCESS 1
#define MMU_ISHARE 2
#define MMU_ALLOW_EL0 4
#define MMU_READ_ONLY 8
#define MMU_ATTR_CACHED 16
int cd32_enabled;
static uint8_t image[2*CD32_HALF], memory[1<<24];
static unsigned maps;
static uint32_t overlay;

static void mmu_map(uint32_t phys, uint32_t virt, unsigned len, unsigned attr, int hi)
{
    assert(len == CD32_HALF && attr == 31 && !hi);
    if (!virt) { assert(phys == CD32_KICK); overlay = phys; return; }
    assert(virt == phys);
    assert(virt == CD32_EXT || virt == CD32_KICK || (!cd32_enabled && virt == 0xf00000));
    ++maps;
}

static void DuffCopy(void *dest, void *src, unsigned words)
{
    uintptr_t offset = (uintptr_t)dest - UINT64_C(0xffffff9000000000);
    assert(offset <= sizeof memory - CD32_HALF && words == CD32_HALF/4);
    memcpy(memory+offset, src, CD32_HALF);
}

int main(void)
{
    uint8_t *frf_rom_src = image;
    memcpy(image,"EXT!",4);
    memcpy(image+CD32_HALF,"SP!!\000\370\000\200",8);
    for (cd32_enabled = 0; cd32_enabled < 2; ++cd32_enabled) {
        maps = overlay = 0;
        memset(memory, 0, sizeof memory);
#include "cd32_maps_host.h"
        assert(maps == (cd32_enabled ? 2 : 3));
        assert(!memcmp(memory+CD32_EXT, image, CD32_HALF));
        assert(!memcmp(memory+CD32_KICK, image+CD32_HALF, CD32_HALF));
        assert(memory[0xf00000] == (cd32_enabled ? 0 : 'E'));
        assert(cd32_be32(memory+overlay) == 0x53502121u);
        assert(cd32_be32(memory+overlay+4) == 0x00f80080u);
    }
}
