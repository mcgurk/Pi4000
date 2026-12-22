#include <assert.h>
#include <stdint.h>
#define BM_GPIO_JOY 2
#include "frf_native_keyboard.c"

volatile int bm_rctrl_ramiga;
void frf_vcia_osd_hotkey(void) {}  /* F12 hook, unused in this F11 test */
static unsigned codes[256];
static void record(void *ctx, uint8_t raw)
{
    (void)ctx;
    ++codes[raw];
}
void aga_virtual_kbjoy_set(unsigned dirs, unsigned fire)
{
    assert(!dirs && !fire);
}
int main(void)
{
    struct frf_native_keyboard keyboard = {0};
    uint8_t keys[8] = {1,0,0x52,0x62}; /* left Ctrl, up, keypad 0 */
    uint8_t menu[8] = {0,0,0x44};
    uint8_t released[8] = {0};
    frf_native_keyboard_report(&keyboard, keys, record, 0);
    frf_native_keyboard_report(&keyboard, released, record, 0);
    frf_native_keyboard_report(&keyboard, menu, record, 0);
    assert(codes[0x63] && codes[0x4c] && codes[0x0f] && codes[0x7f]);
    assert(codes[0xe3] && codes[0xcc] && codes[0x8f]);
    return 0;
}
