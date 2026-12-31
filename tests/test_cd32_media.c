/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "cd32_drive.h"
#include "cd32_media.c"

int cd32_trace;
void cd32_event(const char *k,uint32_t p,uint32_t a,unsigned n,uint32_t v)
{ (void)k;(void)p;(void)a;(void)n;(void)v; }

static const char *desc;
static int missing, fail;
int bm_fat_find(const char *p,bm_file_t *f)
{
    memset(f,0,sizeof *f);
    if (missing) return -1;
    if (!strcmp(p,"amiga/cd/disc.cue")) {
        if (!desc) return -1;
        f->size=strlen(desc);
    } else if (!strcmp(p,"amiga/cd/game one.bin")) f->size=2352*300;
    else if (!strcmp(p,"amiga/cd/disc.iso")) f->size=2048*200;
    else return -1;
    return 0;
}
int bm_fat_read(const bm_file_t *f,void *b,uint32_t n)
{ assert(n==f->size); memcpy(b,desc,n); return n; }
int bm_fat_read_at(const bm_file_t *f,uint64_t off,void *b,uint32_t n)
{
    assert(off+n<=f->size && n==stride);
    memset(b,off/n+1,n);
    if (stride==2352) ((uint8_t*)b)[15]=1;
    return fail ? -1 : (int)n;
}
static struct cd32_drive d;
static uint8_t ram[131072];
static void line(void) { drive_line(&d,ram,sizeof ram); }
static void drain(unsigned n)
{
    assert(d.length==n);
    uint8_t sum=0;
    while (d.length) sum+=drive_take(&d);
    assert(sum==255);
}
static void multi(int read)
{
    uint8_t cmd[12]={0x34,0,read ? 2 : 0,0,0,4,0,read ? 128 : 0,64}, check=255;
    for (unsigned i=0;i<12;i++) { drive_feed(&d,cmd[i]); check-=cmd[i]; }
    drive_feed(&d,check);
    line();
    assert(d.reply[1]==(read ? 2 : 0));
    drain(3);
}
/* Chip RAM layout, LED and firmware commands from 03 hardware trace.
 * Exercise the initial media notification with a split RX window. */
static void boot_ring(void)
{
    static uint8_t chip[2<<20];
    const unsigned ring=0x1fe400;
    const uint8_t tx[]={0x15,0,0xea,0x27,0xd8};
    memcpy(chip+ring+512,tx,sizeof tx);
    drive_reset(&d);
    d.media=&cd32_disc;
    drive_access(&d,16,4,1,0x10000);
    drive_access(&d,20,4,1,ring);
    drive_access(&d,36,4,1,0x79000000);
    drive_access(&d,31,1,1,1);
    drive_access(&d,8,4,1,CD_RX_END|CD_TX_END);
    drive_access(&d,29,1,1,sizeof tx);
    for (int i=0;i<5;i++) drive_line(&d,chip,sizeof chip);
    assert(chip[ring]==10 && d.rx==1 && drive_irq(&d)==CD_RX_END);
    drive_access(&d,31,1,1,3);
    for (int i=0;i<15;i++) drive_line(&d,chip,sizeof chip);
    assert(chip[ring+1]==1 && chip[ring+2]==244);
    assert(d.tx==5 && drive_irq(&d)==(CD_RX_END|CD_TX_END));
    drive_access(&d,31,1,1,24);
    for (int i=0;i<4;i++) drive_line(&d,chip,sizeof chip);
    assert(d.rx==24 && chip[ring+3]==0x27 && chip[ring+4]==1);
    uint8_t sum=0;
    for (int i=3;i<24;i++) sum+=chip[ring+i];
    assert(sum==255);
}
int main(void)
{
    missing=1; cd32_media_load(); assert(!cd32_disc.sectors);
    missing=0; cd32_media_load(); assert(cd32_disc.sectors==200);
    boot_ring();
    drive_reset(&d); d.media=&cd32_disc;
    line(); assert(d.reply[0]==10 && d.reply[1]==1); drain(3);
    multi(0);
    for (unsigned i=0;i<12;i++) {
        for (int j=0;j<208;j++) line();
        assert(d.reply[5]==(i<9 ? 0xa0+i/3 : 1));
        if (i==6) assert(d.reply[11]==4 && d.reply[12]==0x50);
        drain(16);
    }
    multi(1);
    drive_access(&d,16,4,1,65536);
    drive_access(&d,36,4,1,CD_SECTOR|CD_SLOTS);
    drive_access(&d,32,2,1,0x8001);
    drive_access(&d,8,4,1,CD_PBX);
    line(); assert(cd32_disc.state==1 && !drive_irq(&d));
    cd32_media_service();
    for (int i=0;i<103;i++) line();
    assert(d.slots==1 && drive_irq(&d)==CD_PBX);
    unsigned a=65536+15*4096;
    assert(ram[a+13]==2 && ram[a+15]==1 && ram[a+16]==1 && ram[a+2063]==1);
    drive_access(&d,32,2,1,0);
    assert(!drive_irq(&d));
    line(); cd32_media_service();
    for (int i=0;i<103;i++) line();
    assert(!d.slots && ram[65539]==1 && ram[65552]==2);
    d.data=sizeof ram; d.slots=1;
    line(); cd32_media_service();
    for (int i=0;i<103;i++) line();
    assert(!d.reading && (d.pending&CD_OVERFLOW));
    desc="FILE \"../bad.bin\" BINARY\nTRACK 01 MODE1/2352\nINDEX 01 00:00:00";
    cd32_media_load(); assert(!cd32_disc.sectors);
    desc="FILE \"game one.bin\" BINARY\r\n TRACK 01 MODE1/2352\n INDEX 01 00:00:00\n TRACK 02 AUDIO\n INDEX 01 00:02:00";
    cd32_media_load(); assert(cd32_disc.tracks==2 && cd32_disc.start[1]==150);
    cd32_disc.lba=10; cd32_disc.state=1; cd32_media_service();
    assert(cd32_disc.state==2 && cd32_disc.raw[16]==11);
    cd32_disc.lba=150; cd32_disc.state=1; cd32_media_service();
    assert(cd32_disc.state==3);
    fail=1; cd32_disc.lba=1; cd32_disc.state=1; cd32_media_service();
    assert(cd32_disc.state==3);
}
