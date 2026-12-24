/* SPDX-License-Identifier: GPL-2.0-only
 * Pi 4 USB controllers. Core 1 owns the state.
 * The Controller menu reads the number of active controllers.
 */
#include "../Emu68/src/frf_usb/tinyusb/frf_r19_hid_descriptor.h"

enum pad_kind { PAD_RECEIVER = 3, PAD_WIRED, PAD_HID };

extern volatile int bm_pad_port1, bm_gpio_joy_mode;
extern uint32_t bm_pad_map(uint32_t, int, int *, int *);
extern void aga_virtual_joy_set(int, uint16_t, int);
extern void aga_virtual_pad_auto(int, int);
extern void aga_virtual_pad_buttons(int, uint32_t);

struct usb_pad {
    struct frf_hid_map map;
    enum pad_kind kind;
    int slot, port, present;
    int led_pending;
    uint32_t buttons;
    uint16_t joy;
};
static struct usb_pad pads[2];
static unsigned pad_count;

/* Existing weak F11 hook. */
uint32_t frf_tinyusb_gamepad_count(void)
{
    return __atomic_load_n(&pad_count, __ATOMIC_ACQUIRE);
}

/* Reserve storage without claiming the slot until probe succeeds. */
static struct usb_pad *pad_reserve(int slot)
{
    struct usb_pad *p = pads[0].slot ? &pads[1] : &pads[0];
    if (p->slot || pads[0].slot == slot || pads[1].slot == slot) return 0;
    memset(p, 0, sizeof(*p));
    p->port = -1;
    return p;
}

/* Official Xbox 360 receivers have separate channels. Start with
   interface zero only, leaving headset and other player interfaces alone. */
static int pad_receiver(unsigned vid, unsigned pid, const uint8_t *itf)
{
    return vid == 0x045e && pid == 0x0719 &&
           itf[2] == 0 && itf[3] == 0 && itf[5] == 255 &&
           itf[6] == 0x5d && itf[7] == 0x81;
}

/* Only probe standalone non-boot HID interfaces. Composite keyboards
   and mice keep their original control transfer sequence. */
static int pad_candidate(unsigned vid, unsigned pid, const uint8_t *itf, unsigned interfaces)
{
    if (pad_receiver(vid, pid, itf)) return PAD_RECEIVER;
    if (itf[3]) return 0;
    if (vid == 0x045e && pid == 0x028e && !itf[2] &&
        itf[5] == 0xff && itf[6] == 0x5d && itf[7] == 1) return PAD_WIRED;
    if (interfaces == 1 && itf[5] == 3 && !itf[6] && !itf[7]) return PAD_HID;
    return 0;
}

static void pad_release(struct usb_pad *p);
static void pad_presence(struct usb_pad *p, int present)
{
    if (p->present == present) return;
    if (!present) pad_release(p);
    p->present = present;
    p->led_pending = present && p->kind == PAD_RECEIVER;
    if (present) __atomic_add_fetch(&pad_count, 1, __ATOMIC_RELEASE);
    else __atomic_sub_fetch(&pad_count, 1, __ATOMIC_RELEASE);
}

/* A receiver has one OUT buffer per channel. Only fill it when idle.
   Mode 6 selects steady player one, independent of Amiga port routing. */
enum receiver_command { RX_IDLE, RX_QUERY, RX_LED1 };
static enum receiver_command receiver_next(struct usb_pad *p, int busy, int query,
                                           uint8_t buf[12])
{
    if (busy || p->kind != PAD_RECEIVER) return RX_IDLE;
    if (query) {
        static const uint8_t presence[12] = {8, 0, 15, 192};
        memcpy(buf, presence, sizeof presence);
        return RX_QUERY;
    }
    if (!p->present || !p->led_pending) return RX_IDLE;
    static const uint8_t player_one[12] = {0, 0, 8, 0x46};
    memcpy(buf, player_one, sizeof player_one);
    p->led_pending = 0;
    return RX_LED1;
}

static struct usb_pad *pad_probe(int slot, enum pad_kind kind, unsigned mps,
                                 const uint8_t *desc, unsigned len)
{
    if (!mps || mps > 64) return 0;
    if ((kind == PAD_WIRED && mps < 20) || (kind == PAD_RECEIVER && mps < 24)) return 0;
    struct usb_pad *p = pad_reserve(slot);
    if (!p) return 0;
    if (kind == PAD_HID) {
        /* One complete input state per report. Split reports require
           separate state per ID and are deliberately left unclaimed. */
        if (!frf_hid_gamepad_parse(&p->map, desc, len) || p->map.has_ids ||
            p->map.report_bits[0] > mps * 8) return 0;
    }
    p->slot = slot;
    p->kind = kind;
    return p;
}

static void pad_mounted(struct usb_pad *p)
{
    if (p->kind != PAD_RECEIVER) pad_presence(p, 1);
}

static void pad_output(int port, uint16_t joy, uint32_t buttons, int autof)
{
    int gpio = __atomic_load_n(&bm_gpio_joy_mode, __ATOMIC_ACQUIRE);
    if (gpio && (port == 1 || gpio == 2)) return;
    aga_virtual_joy_set(port, joy, buttons & 1u);
    aga_virtual_pad_auto(port, autof);
    aga_virtual_pad_buttons(port, buttons);
}

static void pad_publish(struct usb_pad *p, int port)
{
    int jump, autof;
    uint32_t buttons = bm_pad_map(p->buttons, p == pads, &jump, &autof);
    uint16_t joy = p->joy;
    /* JOYDAT encodes up/down XOR left/right. Force up and cancel down. */
    if (jump) joy = (joy & 0x202u) | (((joy >> 1) ^ 0x100u) & 0x101u);
    p->port = port;
    pad_output(port, joy, buttons, autof);
}

static int pad_swap;
static void pad_route(void)
{
    int swap = !!bm_pad_port1;
    if (swap == pad_swap) return;
    pad_swap = swap;
    for (int i = 0; i < 2; i++)
        if (pads[i].slot && (pads[i].joy || pads[i].buttons) && pads[i].port >= 0) pad_output(pads[i].port, 0, 0, 0);
    for (int i = 0; i < 2; i++)
        if (pads[i].slot && (pads[i].joy || pads[i].buttons) && pads[i].port >= 0) pad_publish(&pads[i], 1 ^ i ^ swap);
}

/* Same input signature, byte order and dead zone as Pi 3's
   frf_tinyusb_xpad_vendor.c. Keep individual buttons for F11 mapping. */
static int pad_receiver_input(struct usb_pad *p, const uint8_t *d, unsigned len)
{
    if (len < 2) return 0;
    if (d[0] & 8) {
        pad_presence(p, !!(d[1] & 0x80));
        return 0;
    }
    /* A fresh controller identification can follow a radio restart
       even when we missed the intermediate presence transition. */
    if (len >= 4 && d[0] == 0 && d[1] == 15 && d[2] == 0 && d[3] == 0xf0) {
        if (p->present) p->led_pending = 1;
        return 0;
    }
    /* Only controller input, never battery or headset messages. */
    if (d[0] != 0 || d[1] != 1 || len < 24 || d[4] != 0) return 0;
    pad_presence(p, 1);
    return 1;
}

static void pad_x360_decode(struct usb_pad *p, const uint8_t *d)
{
    int x = (int16_t)(d[6] | (d[7] << 8));
    int y = (int16_t)(d[8] | (d[9] << 8));
    int l = (d[2] & 4) || x < -10000, r = (d[2] & 8) || x > 10000;
    int u = (d[2] & 1) || y > 10000, down = (d[2] & 2) || y < -10000;
    if (l && r) l = r = 0;
    if (u && down) u = down = 0;
    p->joy = (l << 9) | ((l ^ u) << 8) | (r << 1) | (r ^ down);
    /* A B X Y, LB RB, Back Start, L3 R3, Guide, LT RT */
    p->buttons = (d[3] >> 4) | ((d[3] & 3u) << 4) |
        ((d[2] & 32u) << 1) | ((d[2] & 16u) << 3) |
        ((d[2] & 192u) << 2) | ((d[3] & 4u) << 8) |
        ((d[4] >= 128) << 11) | ((d[5] >= 128) << 12);
}

static void pad_report(struct usb_pad *p, const uint8_t *d, unsigned len)
{
    uint32_t old_buttons = p->buttons;
    uint16_t old_joy = p->joy;
    if (p->kind == PAD_HID) {
        int fire;
        uint32_t buttons, mask;
        if (!frf_hid_gamepad_decode(&p->map, d, len, &p->joy, &fire)) return;
        if (frf_hid_gamepad_decode_buttons(&p->map, d, len, &buttons, &mask))
            p->buttons = buttons & mask;
        else p->buttons = fire ? 1u : 0u;
    } else {
        if (p->kind == PAD_RECEIVER) {
            if (!pad_receiver_input(p, d, len)) return;
            d += 4;
        } else if (len < 20 || d[0] != 0 || d[1] != 20) return;
        pad_x360_decode(p, d);
    }
    /* Repeated idle packets must not overwrite mouse or Bluetooth input. */
    if (!(old_joy | old_buttons | p->joy | p->buttons)) return;
    pad_route();
    pad_publish(p, (p == pads) ^ pad_swap);
}

static void pad_release(struct usb_pad *p)
{
    if (p->port >= 0 && (p->buttons || p->joy)) {
        p->buttons = p->joy = 0;
        pad_publish(p, p->port);
    }
}

static void pad_remove(struct usb_pad *p)
{
    pad_presence(p, 0);
    if (p->kind == PAD_HID) frf_hid_gamepad_forget(&p->map);
    p->slot = 0;
}
