/* SPDX-License-Identifier: MIT */
#include "cd32.h"
#include "cd32_media.h"
#include "cd32_paths.h"
#include "bm_hd.h"
#include <string.h>

struct cd32_media cd32_disc;
static char selected[256];
static unsigned selection;
unsigned cd32_mount_error;
static uint64_t active;
static int failed;

/* F11 producer. Do not expose a half-written filename to core 2. */
int cd32_media_select(const char *path)
{
    if (strlen(path)>=sizeof selected || __atomic_load_n(&selection,__ATOMIC_ACQUIRE)) return -1;
    memcpy(selected,path,strlen(path)+1);
    __atomic_store_n(&selection,1,__ATOMIC_RELEASE);
    return 0;
}

static void mount_cd(const char *path, struct cd32_toc *toc)
{
    unsigned stride=cd32_open(path,toc);
    __atomic_store_n(&cd32_mount_error,!stride && *path,__ATOMIC_RELEASE);
    cd32_event(stride ? "CD mounted" : *path ? "CD invalid" : "CD empty",
               0,toc->tracks,stride,toc->sectors);
}

void cd32_media_load(void)
{
    bm_file_t f;
    memset(&cd32_disc,0,sizeof cd32_disc);
    active=0;
    mount_cd(!bm_fat_find(CD32_DIR "/disc.cue",&f) ? CD32_DIR "/disc.cue" :
             !bm_fat_find(CD32_DIR "/disc.iso",&f) ? CD32_DIR "/disc.iso" : "",
             &cd32_disc.toc);
}

static void music_service(struct cd32_media *m)
{
    uint64_t next=__atomic_load_n(&m->transport,__ATOMIC_ACQUIRE);
    if (next!=active) {
        unsigned from=(next>>20)&0xfffff, end=next&0xfffff;
        int pause=(next>>40)&1;
        if (!next) bm_cd_play(BMHD_CD_STOP,0,0);
        else {
            if ((next>>41)!=(active>>41)) {
                bm_cd_play(BMHD_CD_STOP,0,0);
                failed=bm_cd_play(BMHD_CD_PLAY,from-1,end-(from-1))<0;
            }
            if (!failed && (pause || (active>>41)==(next>>41)))
                bm_cd_play(BMHD_CD_PAUSE,pause,0);
        }
        active=next;
    }
    if (!active) return;
    if (!failed) bm_cdda_service();
    unsigned pos=0, state=failed ? CD_AUDIO_ERROR : cd32_progress(&pos);
    uint64_t report=((active>>41)<<41) | ((uint64_t)state<<32) | pos;
    __atomic_store_n(&m->report,report,__ATOMIC_RELEASE);
}

void cd32_media_service(void)
{
    struct cd32_media *m=&cd32_disc;
    if (__atomic_load_n(&selection,__ATOMIC_ACQUIRE)) {
        struct cd32_toc toc;
        mount_cd(selected,&toc);
        active=0;
        cd32_replace(&toc);
        __atomic_store_n(&selection,0,__ATOMIC_RELEASE);
        return;
    }
    music_service(m);
    if (__atomic_load_n(&m->state,__ATOMIC_ACQUIRE)!=1) return;
    int ok=cd32_fetch(m->lba,m->raw);
    if (!ok) cd32_event("CD read failed",0,m->lba,2352,0);
    __atomic_store_n(&m->state,ok ? 2 : 3,__ATOMIC_RELEASE);
}
