/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "cd32.h"
#include "bm_cfg_host.c"
uint32_t frf_cpu_ips;
volatile int bm_log_want = -1;
static int mode;
static unsigned calls;
static char logtext[160000];
static void capture(const char *s)
{
    assert(strlen(logtext) + strlen(s) < sizeof logtext);
    strcat(logtext, s);
}

int bm_fat_find(const char *path, bm_file_t *f)
{
    calls++;
    memset(f, 0, sizeof *f);
    f->clus = !strcmp(path, "amiga/rom/cd32/kick.rom");
    assert(f->clus || !strcmp(path, "amiga/rom/cd32/ext.rom"));
    f->size = mode == 1 ? 17 : CD32_HALF;
    return mode == 0 ? -1 : 0;
}

int bm_fat_read(const bm_file_t *f, void *out, uint32_t n)
{
    assert(n == CD32_HALF);
    memset(out, 0, n);
    if (f->clus) memcpy(out, "SP!!\000\370\000\200", 8);
    else memcpy(out, mode == 2 ? "BAD!" : "EXT!", 4);
    return n;
}

static int synthetic(uint32_t ext, uint32_t kick, uint32_t pc)
{
    return ext == 0x781fc150u && kick == 0xa0af8eb6u && pc == 0xf80080;
}

int main(void)
{
    assert(cd32_crc((const uint8_t *)"123456789", 9) == 0xcbf43926);
    assert(cd32_valid(0x87746be2, 0x1e62d4a5, 0xf80080));
    assert(!cd32_valid(0x1e62d4a5, 0x87746be2, 0xf80080));
    assert(!cd32_valid(0x87746be2, 0x1e62d4a5, 0xf80081));
    assert(!cd32_valid(0x87746be2, 0x1e62d4a5, 0x400));
    sd_ok = 1;
    ini_text = "cpu=full\n";
    console_boot(cd32_valid);
    assert(!calls && !cd32_enabled && !cd32_trace);
    ini_text = "machine=cd32\r\ncd32_trace=on\r\ncd32_video=ntsc\r\n";
    for (mode = 0; mode <= 2; mode++) {
        console_boot(cd32_valid);
        assert(!cd32_enabled && !bm_boot_rom);
    }
    assert(calls == 6 && bm_log_want == 1);
    /* Exercise the same loader with synthetic checksums in this TU only. */
    console_boot(synthetic);
    assert(cd32_enabled && bm_boot_rom_size == 2*CD32_HALF && bm_pad_cd32);
    assert(msys.ntsc && !msys.ecs && msys.chip_kb == 2048 && !msys.z2_mb && !msys.z3_mb);
    assert((frf_cpu_ips & ~FRF_SPEED_PENDING) == 2800000);
    assert(!memcmp(bm_boot_rom,"EXT!",4));
    assert(cd32_be32(rom_buf+CD32_HALF+4) == 0xf80080);
    free(rom_buf);
    cd32_fault_pc = 0xf80100;
    assert(cd32_io(AKIKO_BASE,4,0,0) == 0xc0cacafe);
    for (unsigned i = 0; i < 500; ++i) cd32_io(AKIKO_BASE+44,4,1,i);
    cd32_log(capture);
    assert(strstr(logtext,"pc=00F80100 addr=00B80000 bytes=00000004 value=C0CACAFE"));
    assert(!strstr(logtext,"trace gap") && strstr(logtext,"W?") && strstr(logtext,"value=000001F3"));
    logtext[0]=0;
    for (unsigned i=0; i<1600; i++) cd32_io(AKIKO_BASE+44,4,1,i);
    cd32_log(capture);
    assert(strstr(logtext,"trace gap") && strstr(logtext,"value=0000063F"));
    return 0;
}
