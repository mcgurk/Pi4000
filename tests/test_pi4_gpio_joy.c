#include <assert.h>
#include "bm_gpio_joy.h"

int main(void)
{
    /* Independent pin numbers and JOY1DAT values, index bits U,D,L,R.
       Include opposite directions to exercise every switch combination. */
    static const unsigned pins[] = {17, 18, 27, 22, 23};
    static const uint16_t expected[] = {
        0x000, 0x100, 0x001, 0x101,  /* neutral, U, D, UD */
        0x300, 0x200, 0x301, 0x201,  /* L, UL, DL, UDL */
        0x003, 0x103, 0x002, 0x102,  /* R, UR, DR, UDR */
        0x303, 0x203, 0x302, 0x202
    };
    for (unsigned state = 0; state < 32; ++state) {
        for (int other = 0; other < 2; ++other) {
            uint32_t levels = other ? UINT32_MAX : 0;
            for (unsigned i = 0; i < 5; ++i) {
                uint32_t bit = 1u << pins[i];
                if (state & (1u << i)) levels &= ~bit;
                else levels |= bit;
            }
            struct bm_joy_state s = bm_gpio_decode(levels);
            assert(s.joydat == expected[state & 15]);
            assert(s.fire == (int)(state >> 4));
        }
    }
    return 0;
}
