/* SPDX-License-Identifier: MIT */
#pragma once
#include "bm_fat.h"

#define CD32_FOLDER "CD32"
#define CD32_DIR "amiga/" CD32_FOLDER

/* Once per card load, before any disc is mounted. Never merge folders
 * or replace an existing entry. A failed rename can be retried next boot. */
static inline int cd32_prepare_dir(void)
{
    bm_file_t entry;
    if (!bm_fat_find(CD32_DIR,&entry)) return entry.is_dir ? 0 : -1;
    if (!bm_fat_find("amiga/cd",&entry) && entry.is_dir)
        return bm_fat_rename("amiga/cd","amiga",CD32_FOLDER);
    return bm_fat_create("amiga",CD32_FOLDER,1,&entry);
}
