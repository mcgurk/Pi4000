/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "../machine/arm/bm_usb_pad.h"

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
    uint8_t wired[] = {9,4,0,0,2,255,93,1,0};
    uint8_t hid[] = {9,4,0,0,1,3,0,0,0};
    assert(pad_candidate(0x045e,0x028e,wired,4) == PAD_WIRED);
    wired[7] = 3;
    assert(!pad_candidate(0x045e,0x028e,wired,4));
    assert(pad_candidate(0x2341,0x8036,hid,1) == PAD_HID);
    assert(!pad_candidate(0x046d,0xc52b,hid,3));
    assert(!pad_probe(4, PAD_WIRED, 19, NULL, 0));
    a = pad_probe(4, PAD_WIRED, 32, NULL, 0);
    assert(a);
    pad_mounted(a);
    uint8_t x[20] = {0,20,9,16};
    pad_report(a,x,20);
    assert(joy[1] == 0x103 && fire[1] && learned == 1);
    x[2] = x[3] = 0;
    pad_report(a,x,19);
    assert(fire[1]);
    x[1] = 19;
    pad_report(a,x,20);
    assert(fire[1]);
    x[1] = 20;
    pad_report(a,x,20);
    assert(!fire[1] && !joy[1]);
    pad_remove(a);
    assert(!frf_tinyusb_gamepad_count());
    /* 2341:8036. Eight button bits, then signed X/Y in -1..1. */
    static const uint8_t three_state[] = {
        5,1,9,4,0xa1,1,0xa1,0,5,9,0x19,1,0x29,8,0x15,0,
        0x25,1,0x95,8,0x75,1,0x81,2,5,1,9,1,0xa1,0,9,0x30,
        9,0x31,0x15,0xff,0x25,1,0x95,2,0x75,8,0x81,2,0xc0,0xc0,0xc0
    };
    static const unsigned expected[3][3] = {
        {0x200,0x100,0x103}, {0x300,0,3}, {0x301,1,2}
    };
    struct usb_pad *digital_xy = pad_probe(3, PAD_HID, 64, three_state, sizeof three_state);
    assert(digital_xy);
    pad_mounted(digital_xy);
    assert(frf_tinyusb_gamepad_count() == 1);
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            SEND(digital_xy, 1, x, y);
            assert(joy[1] == expected[y+1][x+1] && fire[1]);
            SEND(digital_xy, 0, 0, 0);
            assert(!joy[1] && !fire[1]);
        }
    pad_remove(digital_xy);
    assert(!frf_tinyusb_gamepad_count());
    assert(!pad_probe(3, PAD_HID, 2, three_state, sizeof three_state));
    /* Official receiver, first player only. Synthetic radio traffic. */
    uint8_t itf[] = {9,4,0,0,2,255,93,129,0};
    assert(pad_candidate(0x045e,0x0719,itf,8) == PAD_RECEIVER);
    assert(!pad_receiver(0x045e,0x0291,itf));
    assert(!pad_receiver(0x045e,0x028e,itf));
    assert(!pad_receiver(0x1234,0x0719,itf));
    itf[7] = 1; assert(!pad_receiver(0x045e,0x0719,itf));
    itf[7] = 129;
    assert(!pad_probe(4, PAD_RECEIVER, 23, NULL, 0) && !pad_probe(4, PAD_RECEIVER, 65, NULL, 0));
    itf[2] = 2; assert(!pad_receiver(0x045e,0x0719,itf));
    a = pad_probe(4, PAD_RECEIVER, 32, NULL, 0); assert(a);
    uint8_t out[12];
    const uint8_t query[12] = {8,0,15,192};
    const uint8_t led[12] = {0,0,8,0x46};
    pad_mounted(a);
    assert(frf_tinyusb_gamepad_count() == 0);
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
    a = pad_probe(4, PAD_RECEIVER, 32, NULL, 0);
    SEND(a,8,128);
    SEND(a,0,15,0,0xf0);
    assert(receiver_next(a, RX_QUERY, 0, out) == RX_IDLE);
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_LED1);
    assert(receiver_next(a, RX_IDLE, 0, out) == RX_IDLE);
    SEND(a,8,0);
    pad_remove(a); assert(!frf_tinyusb_gamepad_count());
    /* A wired controller and a HID stick can occupy both Amiga ports. */
    a = pad_probe(4, PAD_WIRED, 32, NULL, 0);
    digital_xy = pad_probe(3, PAD_HID, 64, three_state, sizeof three_state);
    assert(a && digital_xy && !pad_probe(6, PAD_RECEIVER, 32, NULL, 0));
    pad_mounted(a);
    pad_mounted(digital_xy);
    assert(frf_tinyusb_gamepad_count() == 2);
    assert(receiver_next(a, 0, 1, out) == RX_IDLE);
    assert(receiver_next(digital_xy, 0, 1, out) == RX_IDLE);
    x[2] = 2;
    pad_report(a,x,20);
    SEND(digital_xy, 1, 0xff, 0);
    assert(joy[1] == 1 && joy[0] == 0x300 && fire[0]);
    pad_remove(digital_xy);
    assert(joy[1] == 1 && !joy[0] && !fire[0]);
    pad_remove(a);
    assert(!frf_tinyusb_gamepad_count() && !joy[1]);
    return 0;
}
