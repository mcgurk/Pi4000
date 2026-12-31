/* SPDX-License-Identifier: MIT */
#pragma once
#include "bm_fat.h"

#define CD32_FOLDER "CD32"
#define CD32_DIR "amiga/" CD32_FOLDER

/* Only after console ROM validation. Leave existing card paths alone. */
static inline int cd32_prepare_dir(void)
{
    bm_file_t entry;
    if (!bm_fat_find(CD32_DIR,&entry)) return entry.is_dir ? 0 : -1;
    return bm_fat_create("amiga",CD32_FOLDER,1,&entry);
}
