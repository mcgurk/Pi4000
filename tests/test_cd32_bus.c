/* Characterise the current 32-bit dispatch against an EC020 bus.
 * SPDX-License-Identifier: MIT */
#include <assert.h>
#include "cd32.h"
int main(void)
{
    assert(cd32_bank(0xb80000) && cd32_bank(0xb8ffff));
    assert(!cd32_bank(0xb7ffff) && !cd32_bank(0xb90000));
    for (uint32_t tag = 1; tag <= 255; ++tag) {
        uint32_t a = (tag << 24) | 0xb80038;
        assert(cd32_bank(a & 0xffffff));
        assert(!cd32_bank(a));
    }
    for (unsigned pin=0;pin<2;pin++) {
        assert(cd32_cia_overlay(1,1,pin)==1);
        assert(cd32_cia_overlay(1,0,pin)==0);
        assert(cd32_cia_overlay(0,0,pin)==pin);
    }
    return 0;
}
