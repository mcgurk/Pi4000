/* SPDX-License-Identifier: GPL-2.0-only */
#define main original_drive_test
#include "test_rc13_drive_id.c"
#undef main

int main(void)
{
    extern int aga_disk_ndrives;
    aga_t *a = calloc(1,sizeof *a);
    assert(a);
    a->dsk = calloc(1,sizeof *a->dsk);
    assert(a->dsk);
    dsk_reset(a);
    for (int d = 0; d < 4; ++d) assert(probe_id(a,d) == 0);
    aga_disk_ndrives = 0;
    for (int d = 0; d < 4; ++d) assert(probe_id(a,d) == UINT32_MAX);
    dsk_destroy(a);
    free(a);
    return 0;
}
