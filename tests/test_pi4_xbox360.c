/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "../machine/arm/bm_xbox360.h"

volatile int bm_pad_port1, bm_gpio_joy_mode;
static unsigned joy[2], buttons[2], fire[2], automatic[2], learned;
uint32_t bm_pad_map(uint32_t raw, int first, int *jump, int *autof)
{
    if (first) learned = raw;
    *jump = raw & 4;
    *autof = !!(raw & 8);
    return raw & 3;
}
void aga_virtual_joy_set(int p, uint16_t j, int f) { joy[p] = j; fire[p] = f; }
void aga_virtual_pad_auto(int p, int a) { automatic[p] = a; }
void aga_virtual_pad_buttons(int p, uint32_t b) { buttons[p] = b; }

#define SEND(p, ...) pad_report(p, (uint8_t[]){__VA_ARGS__}, sizeof((uint8_t[]){__VA_ARGS__}))
int main(void)
{
    struct usb_pad *a;
    /* Official receiver, first player only. Synthetic radio traffic. */
    uint8_t itf[] = {9,4,0,0,2,255,93,129,0};
    assert(pad_receiver(0x045e,0x0719,itf));
    assert(!pad_receiver(0x045e,0x0291,itf));
    assert(!pad_receiver(0x045e,0x028e,itf));
    assert(!pad_receiver(0x1234,0x0719,itf));
    itf[7] = 1; assert(!pad_receiver(0x045e,0x0719,itf));
    itf[7] = 129;
    assert(!pad_x360_probe(4,23) && !pad_x360_probe(4,65));
    itf[2] = 2; assert(!pad_receiver(0x045e,0x0719,itf));
    a = pad_x360_probe(4,32); assert(a);
    uint8_t out[12];
    const uint8_t query[12] = {8,0,15,192};
    const uint8_t led[12] = {0,0,8,0x46};
    assert(receiver_next(a, RX_IDLE, 1, out) == RX_QUERY);
    SEND(a,8,0); assert(!frf_tinyusb_gamepad_count());
    SEND(a,8,128);
    assert(receiver_next(a, RX_QUERY, 0, out) == RX_IDLE);
    assert(!memcmp(out,query,12)); /* query DMA still in use */
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_LED1);
    assert(!memcmp(out,led,12));
    SEND(a,8,128); SEND(a,8,128); assert(frf_tinyusb_gamepad_count() == 1);
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_IDLE);
    SEND(a,0,15,0,0xf0);
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_LED1);
    assert(!memcmp(out,led,12));
    uint8_t radio[29] = {0,1,0,0xf0,0,0x13,9,16};
    pad_report(a,radio,23); assert(!fire[1]);
    pad_report(a,radio,29); assert(fire[1] && joy[1] == 0x103);
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_IDLE);
    SEND(a,0,2,0,0); assert(fire[1]); /* unrelated status */
    SEND(a,8,0); assert(!joy[1] && !fire[1] && !learned);
    assert(!frf_tinyusb_gamepad_count());
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_IDLE);
    SEND(a,8,128); SEND(a,8,0); /* pending light cancelled */
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_IDLE);
    pad_report(a,radio,29); /* data after reconnect without presence */
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_LED1);
    assert(!memcmp(out,led,12));
    assert(frf_tinyusb_gamepad_count() == 1 && fire[1]);
    /* Signed stick limits, opposite directions and trigger thresholds. */
    radio[6] = 0;
    radio[7] = 0;
    radio[8] = 127;
    radio[9] = 128;
    radio[11] = 0x80;
    radio[13] = 0x7f;
    pad_report(a,radio,sizeof radio);
    assert(joy[1] == 0x200 && learned == (1u << 12));
    radio[6] = 10;
    pad_report(a,radio,sizeof radio);
    assert(!joy[1]);
    radio[6] = 0;
    radio[7] = 16;
    pad_report(a,radio,sizeof radio);
    bm_pad_port1 = 1;
    pad_route();
    assert(!joy[1] && !fire[1] && joy[0] == 0x200 && fire[0]);
    pad_remove(a);
    assert(!frf_tinyusb_gamepad_count() && !fire[0] && !joy[0]);
    bm_pad_port1 = 0;
    pad_route();
    /* Identification can arrive while the initial query owns OUT. */
    a = pad_x360_probe(4,32);
    SEND(a,8,128);
    SEND(a,0,15,0,0xf0);
    assert(receiver_next(a, RX_QUERY, 0, out) == RX_IDLE);
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_LED1);
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_IDLE);
    SEND(a,8,0);
    pad_remove(a); assert(!frf_tinyusb_gamepad_count());
    return 0;
}
