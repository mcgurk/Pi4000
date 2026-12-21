#ifndef BM_GPIO_JOY_H
#define BM_GPIO_JOY_H
#include <stdint.h>

void bm_gpio_joy_init(void);
void bm_gpio_joy_service(void);

/* BMC64 joystick 1, BCM numbering. Each switch closes to ground. */
enum {
    JOY_UP = 17, JOY_DOWN = 18, JOY_LEFT = 27, JOY_RIGHT = 22, JOY_FIRE = 23
};

struct bm_joy_state {
    uint16_t joydat;
    int fire;
};

static inline struct bm_joy_state bm_gpio_decode(uint32_t levels)
{
    uint32_t pressed = ~levels;
    unsigned u = (pressed >> JOY_UP) & 1u, d = (pressed >> JOY_DOWN) & 1u;
    unsigned l = (pressed >> JOY_LEFT) & 1u, r = (pressed >> JOY_RIGHT) & 1u;
    /* Inverse of joy1_with_keys() in aga_glue.c. */
    return (struct bm_joy_state){
        (uint16_t)((l << 9) | ((l ^ u) << 8) | (r << 1) | (r ^ d)),
        (int)((pressed >> JOY_FIRE) & 1u)
    };
}
#endif
