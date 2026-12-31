/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "cd32_drive.h"

int cd32_trace;
void cd32_event(const char *k, uint32_t p, uint32_t a, unsigned n, uint32_t v)
{ (void)k; (void)p; (void)a; (void)n; (void)v; }
static struct cd32_drive d;
static uint8_t ram[2<<20];
static void w(unsigned r, unsigned n, uint32_t v) { drive_access(&d,r,n,1,v); }
static uint32_t r(unsigned reg, unsigned n) { return drive_access(&d,reg,n,0,0); }
static void lines(int n) { while (n--) drive_line(&d,ram,sizeof ram); }
static void pio(unsigned tag, unsigned len, unsigned param, unsigned status, unsigned reply)
{
    uint8_t sum = 0;
    for (unsigned i=0; i<len; i++) {
        uint8_t b = !i ? tag : i == 1 ? param : 0;
        w(40,1,b);
        sum += b;
    }
    w(40,1,255-sum);
    assert(!d.length);
    lines(1);
    assert(d.length == reply);
    sum = 0;
    for (unsigned i=0; i<reply; i++) {
        unsigned b = r(40,1);
        if (!i) assert(b==tag);
        if (i==1 && reply>2) assert(b==status);
        sum += b;
    }
    if (reply) assert(sum==255);
}
int main(void)
{
    drive_reset(&d);
    assert(r(4,4)==CD_SUB && !drive_irq(&d));
    w(8,2,0x80ff); assert(drive_irq(&d)==CD_SUB && r(12,4)==CD_SUB);
    w(24,1,0); assert(!drive_irq(&d));
    w(16,4,0x10000); w(20,4,0x1fe401); w(36,4,0x79000000);
    assert(d.base==0x1fe400 && d.data==0x10000 && r(36,4)==0x79000000);
    uint8_t *rx=ram+d.base, *tx=rx+512;
    /* Replay observed compare boundaries using synthetic LED and INFO. */
    tx[0]=0x15; tx[1]=1; tx[2]=0xe9; tx[3]=0x27; tx[4]=0xd8;
    w(31,1,1); w(29,1,3); w(8,4,0x18000000);
    lines(2); assert(!d.tx); lines(1); assert(d.tx==1);
    lines(2); assert(d.tx==3 && drive_irq(&d)==CD_TX_END);
    w(29,1,5); assert(!drive_irq(&d));
    lines(4); assert(d.tx==5 && d.led && !d.length);
    lines(1); assert(r(30,1)==1 && rx[0]==0x27 && d.length);
    assert(drive_irq(&d)==(CD_TX_END|CD_RX_END));
    w(29,1,5); assert(drive_irq(&d)==CD_RX_END);
    w(31,1,21); assert(!drive_irq(&d));
    lines(2); assert(d.rx==1); lines(1);
    assert(d.rx==21 && rx[1]==1 && !memcmp(rx+2,"CHINON  O-658-2 24",18));
    uint8_t sum=0;
    for (int i=0;i<21;i++) sum += rx[i];
    assert(sum==255 && drive_irq(&d)==CD_RX_END);
    d.tx=d.rx=255; tx[255]=0x30; tx[0]=0xcf;
    w(29,1,1); w(31,1,1); lines(5);
    assert(rx[255]==0x30 && rx[0]==0xcf && d.rx==1 && d.tx==1);
    w(20,4,0xfffc00); w(29,1,2); lines(4);
    assert(d.fault && d.tx==1);
    drive_reset(&d);
    pio(0x10,1,0,0,2); pio(0x21,2,0,0xf9,3);
    pio(0x32,1,0,0xf9,3); pio(0x43,1,0,0xf9,3);
    pio(0x54,12,0,1,3); pio(0x65,2,0x81,1,3);
    pio(0x76,1,0,0,16); pio(0x87,1,0,1,21);
    w(40,1,0x97); w(40,1,0); lines(1);
    assert(r(40,1)==0x95 && r(40,1)==0x89);
    drive_reset(&d);
    assert(!d.used && !d.length && !d.tx && !d.rx && !drive_irq(&d));
}
