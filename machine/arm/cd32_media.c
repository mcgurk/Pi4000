/* SPDX-License-Identifier: MIT */
#include "cd32.h"
#include "cd32_media.h"
#include "bm_fat.h"
#include <string.h>

struct cd32_media cd32_disc;
static bm_file_t file;
static unsigned stride;
static char cue[16385];

static char *space(char *s)
{
    while (*s==' ' || *s=='\t') s++;
    return s;
}

static int word(char **at, const char *w)
{
    char *s = space(*at);
    while (*w) {
        char c = *s++;
        if (c>='a' && c<='z') c -= 32;
        if (c != *w++) return 0;
    }
    if (*s && *s!=' ' && *s!='\t') return 0;
    *at = space(s);
    return 1;
}

static int pair(char **at)
{
    char *s = *at;
    if (*s<'0' || *s>'9' || s[1]<'0' || s[1]>'9') return -1;
    *at += 2;
    return 10*(s[0]-'0') + s[1]-'0';
}

/* One local BINARY file. Track 1 is data, later tracks may be audio.
 * Reject unsupported layouts rather than guessing sector offsets. */
static int layout(char *s)
{
    unsigned tracks=0, indexed=0;
    char path[112]="amiga/cd/";
    int found=0;
    while (*s) {
        char *p=s;
        while (*s && *s!='\n' && *s!='\r') s++;
        if (*s) *s++=0;
        p=space(p);
        if (!*p || word(&p,"REM") || word(&p,"TITLE") || word(&p,"PERFORMER")) continue;
        if (word(&p,"FILE")) {
            if (found || tracks) return 0;
            int quoted=*p=='"';
            p+=quoted;
            unsigned n=9;
            while (*p && (quoted ? *p!='"' : *p!=' ' && *p!='\t')) {
                if (*p=='/' || *p=='\\' || *p==':' || n>=sizeof path-1) return 0;
                path[n++]=*p++;
            }
            if (n==9 || (quoted && *p++!='"') || !word(&p,"BINARY") || *p) return 0;
            if (bm_fat_find(path,&file) || file.is_dir) return 0;
            found=1;
        } else if (word(&p,"TRACK")) {
            if (!found || tracks!=indexed || tracks>=99 || pair(&p)!=(int)tracks+1) return 0;
            if (tracks) {
                if (stride!=2352 || !word(&p,"AUDIO")) return 0;
            } else if (word(&p,"MODE1/2352")) stride=2352;
            else if (word(&p,"MODE1/2048")) stride=2048;
            else return 0;
            if (*p) return 0;
            tracks++;
        } else if (word(&p,"INDEX")) {
            int id=pair(&p);
            if (tracks!=indexed+1 || (id!=0 && id!=1)) return 0;
            p=space(p);
            int m=pair(&p);
            if (m<0 || *p++!=':') return 0;
            int sec=pair(&p);
            if (sec<0 || sec>=60 || *p++!=':') return 0;
            int f=pair(&p);
            if (f<0 || f>=75 || *space(p)) return 0;
            unsigned lba=m*4500+sec*75+f;
            if (id==0) continue;
            if (indexed ? lba<=cd32_disc.start[indexed-1] : lba!=0) return 0;
            cd32_disc.start[indexed++]=lba;
        } else return 0;
    }
    return indexed==tracks ? tracks : 0;
}

void cd32_media_load(void)
{
    bm_file_t desc;
    memset(&cd32_disc,0,sizeof cd32_disc);
    unsigned tracks=1;
    stride=2048;
    if (!bm_fat_find("amiga/cd/disc.cue",&desc)) {
        if (desc.is_dir || !desc.size || desc.size>=sizeof cue ||
            bm_fat_read(&desc,cue,desc.size)!=(int)desc.size) goto bad;
        cue[desc.size]=0;
        tracks=layout(cue);
        if (!tracks) goto bad;
    } else if (bm_fat_find("amiga/cd/disc.iso",&file)) {
        cd32_event("CD empty",0,0,0,0);
        return;
    }
    if (file.is_dir || file.size%stride || file.size/stride>=450000-150 ||
        file.size/stride<=cd32_disc.start[tracks-1]) goto bad;
    cd32_disc.sectors=file.size/stride;
    cd32_disc.tracks=tracks;
    cd32_event("CD mounted",0,tracks,stride,cd32_disc.sectors);
    return;
bad:
    cd32_event("CD invalid",0,0,0,0);
}

void cd32_media_service(void)
{
    struct cd32_media *m=&cd32_disc;
    if (__atomic_load_n(&m->state,__ATOMIC_ACQUIRE)!=1) return;
    unsigned lba=m->lba;
    int ok=lba<(m->tracks>1 ? m->start[1] : m->sectors);
    if (stride==2048) {
        memset(m->raw,0,2352);
        memset(m->raw+1,255,10);
        cd_msf(m->raw+12,lba+150);
        m->raw[15]=1;
    }
    if (ok) ok=bm_fat_read_at(&file,(uint64_t)lba*stride,
        m->raw+(stride==2048 ? 16 : 0),stride)==(int)stride && m->raw[15]==1;
    if (!ok) cd32_event("CD read failed",0,lba,stride,0);
    __atomic_store_n(&m->state,ok ? 2 : 3,__ATOMIC_RELEASE);
}
