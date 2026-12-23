/* SPDX-License-Identifier: GPL-2.0-only
 * Xbox 360 wireless receiver, channel one. Core 1 owns the state.
 * The Controller menu reads the number of active radio connections.
 */
extern volatile int bm_pad_port1, bm_gpio_joy_mode;
extern uint32_t bm_pad_map(uint32_t, int, int *, int *);
extern void aga_virtual_joy_set(int, uint16_t, int);
extern void aga_virtual_pad_auto(int, int);
extern void aga_virtual_pad_buttons(int, uint32_t);

struct usb_pad {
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

static void pad_release(struct usb_pad *p);
static void pad_presence(struct usb_pad *p, int present)
{
    if (p->present == present) return;
    if (!present) pad_release(p);
    p->present = present;
    p->led_pending = present;
    if (present) __atomic_add_fetch(&pad_count, 1, __ATOMIC_RELEASE);
    else __atomic_sub_fetch(&pad_count, 1, __ATOMIC_RELEASE);
}

/* A receiver has one OUT buffer per channel. Only fill it when idle.
   Mode 6 selects steady player one, independent of Amiga port routing. */
enum receiver_command { RX_IDLE, RX_QUERY, RX_LED1 };
static enum receiver_command receiver_next(struct usb_pad *p, int busy, int query,
                                           uint8_t buf[12])
{
    if (busy) return RX_IDLE;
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

static struct usb_pad *pad_x360_probe(int slot, unsigned mps)
{
    if (mps < 24 || mps > 64) return 0;
    struct usb_pad *p = pad_reserve(slot);
    if (!p) return 0;
    p->slot = slot;
    return p;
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
static int pad_x360_input(struct usb_pad *p, const uint8_t *d, unsigned len)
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
    d += 4;
    pad_presence(p, 1);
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
    return 1;
}

static void pad_report(struct usb_pad *p, const uint8_t *d, unsigned len)
{
    uint32_t old_buttons = p->buttons;
    uint16_t old_joy = p->joy;
    if (!pad_x360_input(p, d, len)) return;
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
    p->slot = 0;
}
