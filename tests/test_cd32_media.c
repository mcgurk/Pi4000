/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "cd32_drive.h"
#include "cd32_media.c"

int cd32_trace;
void cd32_event(const char *k,uint32_t p,uint32_t a,unsigned n,uint32_t v)
{ (void)k;(void)p;(void)a;(void)n;(void)v; }

static const char *desc;
static int missing, fail;
static uint8_t wave[5120];
static unsigned wav_size;
static void le32(uint8_t *p, unsigned v)
{
    for (unsigned i=0;i<4;i++) p[i]=v>>(8*i);
}
int bm_fat_find(const char *p,bm_file_t *f)
{
    memset(f,0,sizeof *f);
    if (missing) return -1;
    if (!strcmp(p,"amiga/CD32/disc.cue")) {
        if (!desc) return -1;
        f->size=strlen(desc);
    } else if (!strcmp(p,"amiga/CD32/game one.bin")) f->size=2352*300;
    else if (!strcmp(p,"amiga/CD32/stars.bin")) { f->size=557060064; f->clus=8000; }
    else if (!strcmp(p,"amiga/CD32/sound.wav")) { f->size=wav_size; f->clus=5000; }
    else if (!strcmp(p,"amiga/CD32/music.bin")) { f->size=2352*75; f->clus=3000; }
    else if (!strcmp(p,"amiga/CD32/disc.iso")) f->size=2048*200;
    else return -1;
    return 0;
}
int bm_fat_read(const bm_file_t *f,void *b,uint32_t n)
{ assert(n==f->size); memcpy(b,desc,n); return n; }
void *tlsf;
int bm_fat_runs(const bm_file_t *f,uint32_t *start,uint32_t *count,int max)
{
    if (max) {
        *start=f->clus ? f->clus : f->size==2048*200 ? 0 : 1000;
        *count=(f->size+511)/512;
    }
    return 1;
}
int bm_sd_read(uint32_t lba,uint32_t n,void *b)
{
    if (fail) return -1;
    if (lba>=8000) {
        for (unsigned i=0;i<n*512;i++) {
            unsigned off=(lba-8000)*512+i;
            ((uint8_t*)b)[i]=off<11874*2048 ? 0x11 : 0x33;
        }
        return 0;
    }
    if (lba>=5000) {
        assert(lba-5000+n<=sizeof wave/512);
        memcpy(b,wave+(lba-5000)*512,n*512);
        return 0;
    }
    unsigned ss=lba>=1000 ? 2352 : 2048;
    unsigned base=lba>=3000 ? 3000 : lba>=1000 ? 1000 : 0;
    for (unsigned i=0;i<n*512;i++) {
        unsigned off=(lba-base)*512+i;
        ((uint8_t*)b)[i]=base==3000 ? 5 : off%ss==15 ? 1 : off/ss+1;
    }
    return 0;
}
static struct cd32_drive d;
void cd32_replace(const struct cd32_toc *toc) { drive_change(&d,toc); }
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
static void transport(unsigned op)
{
    drive_feed(&d,op);
    if (op==1) drive_feed(&d,0);
    drive_feed(&d,255-op);
    line();
    cd32_media_service();
}

static void mixed(void)
{
    fail=0;
    desc="FILE \"disc.iso\" BINARY\nTRACK 01 MODE1/2048\nINDEX 01 00:00:00\n"
         "FILE \"music.bin\" BINARY\nTRACK 02 AUDIO\nINDEX 01 00:00:00";
    assert(!cd32_media_select("amiga/CD32/disc.cue"));
    assert(cd32_media_select("")<0);
    cd32_media_service();
    assert(d.media->toc.sectors==275 && d.media->toc.start[1]==200);
    line(); assert(d.reply[1]==0); drain(3);
    line(); assert(d.reply[1]==1); drain(3);
    uint8_t cmd[12]={4},sum=255;
    cd_msf(cmd+1,350); cd_msf(cmd+4,425);
    for (int i=0;i<12;i++) { drive_feed(&d,cmd[i]); sum-=cmd[i]; }
    drive_feed(&d,sum); line(); assert(d.reply[1]==0x42); drain(3);
    cd32_media_service(); line(); assert(d.reply[1]==11); drain(3);
    /* 05 Pi trace: 79000000 -> F9000000, enable SUB, ack then read. */
    drive_access(&d,16,4,1,0);
    drive_access(&d,20,4,1,0x1000);
    drive_access(&d,36,4,1,0x79000000);
    d.pending|=CD_SUB;
    drive_access(&d,36,4,1,0xf9000000);
    drive_access(&d,8,4,1,CD_SUB);
    assert(!drive_irq(&d));
    drive_line(&d,ram,4096);
    assert(!drive_irq(&d));
    line(); assert(drive_irq(&d)==CD_SUB);
    drive_access(&d,24,1,1,0);
    assert(drive_access(&d,24,1,0,0)==100 && !drive_irq(&d));
    uint8_t q[12]={0};
    for (int i=0;i<96;i++) q[i/8]=(q[i/8]<<1)|(ram[0x1100+i]>>6);
    assert(q[0]==1 && q[1]==2 && q[2]==1 && q[7]==0 && q[8]==4 && q[9]==0x50);
    assert(q[10]==135 && q[11]==63);
    assert(cd32_be32(ram+0x1160)==0xffff0000);
    line(); assert(!drive_irq(&d));
    uint64_t original=cd32_disc.report;
    cd32_disc.report=original+1;
    line(); assert(drive_irq(&d)==CD_SUB && d.sub_end==228);
    assert(cd32_be32(ram+0x11e0)==0xffff0000);
    cd32_disc.report=original;
    drive_access(&d,36,4,1,0);
    assert(!drive_irq(&d));
    int32_t gain,l=0,r=0;
    assert(bm_cdda_begin(44100,65536,&gain));
    for (int i=0;i<64;i++) bm_cdda_next(&l,&r);
    assert(l && r);
    cd32_audio_muted=1;
    for (int i=0;i<640;i++) {
        bm_cdda_next(&l,&r);
        assert(!l && !r);
    }
    unsigned advancing;
    assert(cd32_progress(&advancing)==CD_AUDIO_ON && advancing>200);
    cd32_audio_muted=0;
    bm_cdda_next(&l,&r);
    assert(l && r);
    transport(6); assert(d.reply[4]==2 && d.reply[3]==1); drain(16);
    transport(2); drain(3);
    unsigned pos;
    assert(cd32_progress(&pos)==CD_AUDIO_PAUSE);
    transport(3); drain(3); assert(cd32_progress(&pos)==CD_AUDIO_ON);
    for (int j=0;j<90;j++) {
        cd32_media_service();
        for (int i=0;i<588;i++) bm_cdda_next(&l,&r);
    }
    cd32_media_service(); line(); assert(d.reply[1]==1); drain(3);
    assert(!cd32_media_select("")); cd32_media_service();
    line(); assert(d.reply[1]==0 && !d.media->toc.sectors); drain(3);
}
static void cue_layouts(void)
{
    uint8_t out[2352*3];
    desc="FILE \"stars.bin\" BINARY\nTRACK 01 MODE1/2048\nINDEX 01 00:00:00\n"
         "TRACK 02 AUDIO\nPREGAP 00:03:00\nINDEX 01 02:38:24\n"
         "TRACK 03 AUDIO\nINDEX 00 05:06:32\nINDEX 01 05:08:30";
    cd32_media_load();
    assert(cd32_disc.toc.sectors==238605 && cd32_disc.toc.start[1]==12099);
    assert(cd32_disc.toc.start[2]==23355);
    assert(cd32_fetch(11873,out) && out[16]==0x11 && !cd32_fetch(11874,out));
    drive_q_position(&cd32_disc.toc,11874,out);
    assert(out[1]==2 && !out[2] && out[4]==3 && !out[5]);
    drive_q_position(&cd32_disc.toc,12099,out);
    assert(out[1]==2 && out[2]==1 && !out[4]);
    assert(bm_cd_play(BMHD_CD_PLAY,11874,228)==0);
    assert(bm_cd_play(BMHD_CD_PLAY,12098,3)==0);
    int32_t g,l,r;
    assert(bm_cdda_begin(44100,65536,&g));
    for (int j=0;j<800;j++) {
        bm_cdda_next(&l,&r);
        if (j>16 && j<580) assert(!l && !r);
    }
    assert(l==0x3333 && r==0x3333);
    /* Odd-sized JUNK, PCM fmt, one sector plus one stereo frame. */
    wav_size=54+2352+4;
    memcpy(wave,"RIFF",4); le32(wave+4,wav_size-8);
    memcpy(wave+8,"WAVEJUNK",8); le32(wave+16,1);
    memcpy(wave+22,"fmt ",4); le32(wave+26,16);
    le32(wave+30,0x20001); le32(wave+34,44100);
    le32(wave+38,176400); le32(wave+42,0x100004);
    memcpy(wave+46,"data",4); le32(wave+50,2356);
    memset(wave+54,0x17,2356);
    desc="FILE \"disc.iso\" BINARY\nTRACK 01 MODE1/2048\nINDEX 01 00:00:00\n"
         "FILE \"sound.wav\" WAVE\nTRACK 02 AUDIO\nPREGAP 00:02:00\nINDEX 01 00:00:00";
    cd32_media_load();
    assert(!cd32_mount_error && cd32_disc.toc.sectors==352 && cd32_disc.toc.start[1]==350);
    assert(bm_cd_raw(350,2,out)==2);
    assert(!memcmp(out,wave+54,2356));
    for (int j=2356;j<4704;j++) assert(!out[j]);
    le32(wave+34,48000); cd32_media_load(); assert(cd32_mount_error);
    le32(wave+34,44100); le32(wave+50,9000); cd32_media_load();
    assert(cd32_mount_error && !cd32_disc.toc.tracks);
}
int main(void)
{
    missing=1; cd32_media_load(); assert(!cd32_disc.toc.sectors);
    missing=0; cd32_media_load(); assert(cd32_disc.toc.sectors==200);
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
    const char *invalid[] = {
        "FILE disc.iso MP3\nTRACK 01 MODE1/2048\nINDEX 01 00:00:00",
        "FILE disc.iso BINARY\nTRACK 01 MODE1/2048\nINDEX 999999999999999 00:00:00",
        "FILE disc.iso BINARY\nTRACK 01 MODE1/2048\nINDEX 01 4294967296:00:00",
        "FILE disc.iso BINARY\nTRACK 01 MODE1/2048\nINDEX 01 00:00:00\nTRACK 02 AUDIO",
        "FILE disc.iso BINARY\nTRACK 01 MODE2/2048\nINDEX 01 00:00:00"
    };
    for (unsigned i=0; i<sizeof invalid/sizeof invalid[0]; i++) {
        desc=invalid[i];
        cd32_media_load();
        assert(cd32_mount_error && !cd32_disc.toc.tracks);
    }
    desc="FILE \"../bad.bin\" BINARY\nTRACK 01 MODE1/2352\nINDEX 01 00:00:00";
    cd32_media_load(); assert(!cd32_disc.toc.sectors);
    desc="FILE \"game one.bin\" BINARY\r\n TRACK 01 MODE1/2352\n INDEX 01 00:00:00\n TRACK 02 AUDIO\n INDEX 01 00:02:00";
    cd32_media_load(); assert(cd32_disc.toc.tracks==2 && cd32_disc.toc.start[1]==150);
    cd32_disc.lba=10; cd32_disc.state=1; cd32_media_service();
    assert(cd32_disc.state==2 && cd32_disc.raw[16]==11);
    cd32_disc.lba=150; cd32_disc.state=1; cd32_media_service();
    assert(cd32_disc.state==3);
    fail=1; cd32_disc.lba=1; cd32_disc.state=1; cd32_media_service();
    assert(cd32_disc.state==3);
    mixed();
    cue_layouts();
}
