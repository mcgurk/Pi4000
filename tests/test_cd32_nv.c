/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <string.h>
#include "cd32_nv.c"
static struct record disk[2];
static int present[2], fail, writes, short_read;
static uint64_t now;
int cd32_trace = 1;
uint32_t cd32_fault_pc;
void cd32_event(const char *k, uint32_t p, uint32_t a, unsigned n, uint32_t v)
{ (void)k; (void)p; (void)a; (void)n; (void)v; }
int bm_fat_find(const char *p, bm_file_t *f)
{
    memset(f,0,sizeof *f);
    f->clus = !strcmp(p, paths[1]);
    f->size = sizeof image;
    return !present[f->clus];
}
int bm_fat_create(const char *p, const char *name, int d, bm_file_t *f)
{
    assert(!strcmp(p,"amiga/dat") && !d);
    f->clus = !strcmp(name,"cd32-b.nvr");
    present[f->clus] = 1;
    return 0;
}
int bm_fat_read(const bm_file_t *f, void *b, uint32_t n)
{ if (short_read) return 0; memcpy(b,&disk[f->clus],n); return n; }
int bm_fat_rewrite(bm_file_t *f, const void *b, uint32_t n)
{
    writes++;
    if (fail) return -1;
    memcpy(&disk[f->clus],b,n);
    return 0;
}
static void pins(unsigned clk,unsigned data)
{
    cd32_nv_io(0,4,1,(clk?0x80000000u:0)|(data?0:0x4000)|0x8000,now++);
}
static unsigned bit(unsigned v)
{
    pins(0,v); pins(1,v);
    unsigned b = cd32_nv_io(0,1,0,0,now++) >> 6 & 1;
    pins(0,v);
    return b;
}
static void start(void) { pins(0,1); pins(1,1); pins(1,0); pins(0,0); }
static void stop(void) { pins(0,0); pins(1,0); pins(1,1); }
static int send(unsigned v)
{
    for (int i=7;i>=0;i--) bit((v>>i)&1);
    return !bit(1);
}
static unsigned recv(int last)
{
    unsigned v=0;
    for (int i=0;i<8;i++) v = v*2+bit(1);
    bit(last);
    return v;
}
static void address(unsigned a)
{
    start(); assert(send(0xa0 | (a>>7 & 6))); assert(send(a & 255));
}
int main(void)
{
    cd32_nv_load();
    for (int i=0;i<1024;i++) assert(nv.bytes[i]==255);
    nv.write_us = 5000; /* Timed device model */
    start(); assert(!send(0x90)); stop();
    for (unsigned block=0;block<4;block++) {
        unsigned a=block*256+255;
        address(a); assert(send(block)); assert(send(0x42)); stop();
        start(); assert(!send(0xa0)); stop();
        now+=5000;
        assert(nv.bytes[a]==block && nv.bytes[a-15]==0x42);
        address(a); start(); assert(send(0xa1 | block*2));
        assert(recv(0)==block && recv(1)==255); stop();
    }
    assert(nv.pos==1 && !writes);
    cd32_nv_reset(); assert(nv.bytes[1023]==3);
    cd32_nv_service(now,0); assert(writes==1 && present[0]);
    cd32_nv_load(); assert(nv.bytes[1023]==3);
    address(3); assert(send(99)); stop();
    fail=1; cd32_nv_service(now,0); assert(saved!=seq);
    fail=0; cd32_nv_service(now,1); assert(saved==seq);
    cd32_nv_load(); assert(nv.bytes[3]==99);
    /* Both records unreadable at boot. A save must not overwrite either. */
    short_read=1;
    cd32_nv_load();
    short_read=0;
    int previous=writes;
    address(3); assert(send(88)); stop();
    cd32_nv_service(now,1);
    assert(writes==previous && saved!=seq);
    cd32_nv_load(); assert(nv.bytes[3]==99);
    disk[1].data[3]^=1;
    cd32_nv_load(); assert(nv.bytes[3]==255 && nv.bytes[1023]==3);
    disk[0].magic[0]=0;
    cd32_nv_load(); assert(nv.bytes[1023]==255);
    address(3); assert(send(7)); cd32_nv_reset(); assert(nv.bytes[3]==255);

    /* No guest delay between adjacent page writes. */
    for (unsigned a = 0; a < 128; a += 16) {
        address(a);
        for (unsigned j = 0; j < 16; j++) assert(send(a+j));
        stop();
    }
    cd32_nv_service(now,1);
    cd32_nv_load();
    address(0); start(); assert(send(0xa1));
    for (unsigned j = 0; j < 128; j++) assert(recv(j==127)==j);
    stop();
}
