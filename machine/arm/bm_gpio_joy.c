/* Pi 4/400 standalone AGA only. All driver state belongs to core 2. */
#include <support.h>
#include "aga_glue.h"
#include "bm_gpio_joy.h"

/* Emu68 /soc device mapping, same GPIO base as bm_bt.c. */
#define GPIO_BASE_VA 0xf2200000ul
#define GPFSEL1 (GPIO_BASE_VA + 0x04)
#define GPFSEL2 (GPIO_BASE_VA + 0x08)
#define GPLEV0  (GPIO_BASE_VA + 0x34)
#define PULL1   (GPIO_BASE_VA + 0xe8)
#define FUNC(pin) (7u << (3 * ((pin) % 10)))
#define UP_PULL(pin) (1u << (2 * ((pin) - 16)))

static uint64_t period, deadline;
static struct bm_joy_state last;

static uint64_t ticks(void)
{
    uint64_t t;
    __asm__ volatile("mrs %0, cntvct_el0" : "=r"(t));
    return t;
}

static void configure(uintptr_t reg, uint32_t mask, uint32_t bits)
{
    uint32_t old = rd32le(reg);
    uint32_t value = (old & ~mask) | bits;
    if (value != old) {
        wr32le(reg, value);
        __asm__ volatile("dsb sy" ::: "memory");
    }
}

void bm_gpio_joy_init(void)
{
    configure(GPFSEL1, FUNC(JOY_UP) | FUNC(JOY_DOWN), 0);
    configure(GPFSEL2, FUNC(JOY_LEFT) | FUNC(JOY_RIGHT) | FUNC(JOY_FIRE), 0);
    /* BCM2711 pins 16..31: 01 selects pull-up in each two-bit field. */
    uint32_t pulls = UP_PULL(JOY_UP) | UP_PULL(JOY_DOWN) | UP_PULL(JOY_LEFT)
                   | UP_PULL(JOY_RIGHT) | UP_PULL(JOY_FIRE);
    configure(PULL1, pulls | (pulls << 1), pulls);
    uint64_t freq;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
    period = freq / 1000;
    deadline = ticks() + period;
    last.fire = -1;  /* publish even if the first sample is neutral */
}

void bm_gpio_joy_service(void)
{
    uint64_t now = ticks();
    if (now < deadline) return;
    deadline += period;
    if (now >= deadline) deadline = now + period;  /* skip missed polls after I/O */

    struct bm_joy_state s = bm_gpio_decode(rd32le(GPLEV0));
    if (s.joydat == last.joydat && s.fire == last.fire) return;
    aga_virtual_joy_set(1, s.joydat, s.fire);
    last = s;
}
