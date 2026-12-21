/* Pi 4/400 standalone AGA only. All driver state belongs to core 2. */
#include "bm_gpio_joy.h"
#ifndef BM_GPIO_JOY_HOST_TEST
#include <support.h>
#include "aga_glue.h"

static uint64_t ticks(void)
{
    uint64_t t;
    __asm__ volatile("mrs %0, cntvct_el0" : "=r"(t));
    return t;
}

static uint64_t timer_hz(void)
{
    uint64_t f;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
    return f;
}

static void gpio_write(uintptr_t reg, uint32_t value)
{
    wr32le(reg, value);
    __asm__ volatile("dsb sy" ::: "memory");
}
#endif

/* Emu68 /soc device mapping, same GPIO base as bm_bt.c. */
#define GPIO_BASE_VA 0xf2200000ul
#define GPFSEL(n) (GPIO_BASE_VA + 4u * (n))
#define GPLEV0    (GPIO_BASE_VA + 0x34)
#define PULL(n)   (GPIO_BASE_VA + 0xe4 + 4u * (n))

/* BMC64 connector order. Amiga port index is 1 - connector index. */
static const struct bm_joy_pins sticks[BM_GPIO_JOY] = {
    {17, 18, 27, 22, 23},
#if BM_GPIO_JOY == 2
    {5, 6, 12, 13, 19},
#endif
};

static uint64_t period, deadline;
static struct bm_joy_state last[BM_GPIO_JOY];

static void configure(uintptr_t reg, uint32_t mask, uint32_t bits)
{
    if (!mask) return;
    uint32_t old = rd32le(reg);
    uint32_t value = (old & ~mask) | bits;
    if (value != old) gpio_write(reg, value);
}

void bm_gpio_joy_init(void)
{
    uint32_t funcs[3] = {0}, pulls[2] = {0};
    for (unsigned i = 0; i < BM_GPIO_JOY; ++i) {
        struct bm_joy_pins p = sticks[i];
        const uint8_t pins[] = {p.up, p.down, p.left, p.right, p.fire};
        for (unsigned j = 0; j < sizeof pins; ++j) {
            unsigned pin = pins[j];
            funcs[pin / 10] |= 7u << (3 * (pin % 10));
            pulls[pin / 16] |= 1u << (2 * (pin % 16));
        }
        last[i].fire = -1;  /* publish even if the first sample is neutral */
    }
    for (unsigned i = 0; i < 3; ++i) configure(GPFSEL(i), funcs[i], 0);
    /* BCM2711: 01 selects pull-up in each two-bit field. */
    for (unsigned i = 0; i < 2; ++i)
        configure(PULL(i), pulls[i] | (pulls[i] << 1), pulls[i]);
    period = timer_hz() / 1000;
    deadline = ticks() + period;
}

void bm_gpio_joy_service(void)
{
    uint64_t now = ticks();
    if (now < deadline) return;
    deadline += period;
    if (now >= deadline) deadline = now + period;  /* skip missed polls after I/O */

    const uint32_t levels = rd32le(GPLEV0);
    for (int i = 0; i < BM_GPIO_JOY; ++i) {
        struct bm_joy_state s = bm_gpio_decode(levels, sticks[i]);
        if (s.joydat == last[i].joydat && s.fire == last[i].fire) continue;
        aga_virtual_joy_set(1 - i, s.joydat, s.fire);
        last[i] = s;
    }
}
