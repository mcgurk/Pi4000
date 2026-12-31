/* bm_cd.c — Pi4000 v1.42: a CD-ROM drive for the Amiga (see bm_hd.h).
 *
 * The disc is an image file in amiga/iso:
 *   .iso   2048-byte sectors (a raw image with 2352-byte sectors works too)
 *   .bin   2352-byte raw sectors (MODE1 or MODE2/XA form 1), or 2048
 *   .cue   a cue sheet: one or more .bin files, data and audio tracks
 * Each file's place on the card is noted as runs of card sectors when the
 * disc goes in; after that a read is a sector number inside the disc.
 * Audio tracks are played by bm_cdda.h (v1.68).
 *
 * The menu asks for a change (bm_cd_insert, any core); core 2 does it
 * between two requests of the Amiga (bm_cd_poll), as a drive would.
 *
 * SPDX-License-Identifier: MIT
 */
#include "bm_hd.h"
#include "bm_fat.h"
#include "bm_sd.h"
#include <stddef.h>
#include <string.h>
#include <support.h>
#include <tlsf.h>

extern void *tlsf;

#define CDF_MAX   99
#define PATH_N    256
#define BUF_BYTES (BMHD_CD_MAXSEC * 2352u + 2048u)

struct cdfile {
    char      path[PATH_N];
    uint64_t  size;
    uint32_t  ss;            /* its sector size (of its first track) */
    int       nrun, wave;
    uint32_t *start, *count;
};
struct cdtrack {
    int      file;
    uint32_t lba;            /* INDEX 01 on the disc */
    uint32_t fsec;           /* the same sector, counted in its file */
    uint32_t ss, doff;       /* bytes a sector, user data inside it */
    uint32_t zero, gap;
    uint8_t  has_zero;
    uint8_t  ctl;
};

static struct cdfile  cf[CDF_MAX];
static int            ncf;
static struct cdtrack tr[BMHD_CD_TRACKS];
static int            ntr;
static uint32_t       leadout;
static char           cur[PATH_N];        /* the image the user picked */
static struct bmhd_cd ki;                 /* the kernel's own copy */
static volatile struct bmhd_cd *pg;       /* the 68k's, once mapped */
static uint8_t       *buf;
static uint32_t       nchanges;

static volatile uint32_t req_seq, done_seq;
static char req_path[PATH_N];

static char lc(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
static int ieq_end(const char *s, const char *e)
{
    size_t a = strlen(s), b = strlen(e);
    if (a < b) return 0;
    for (size_t i = 0; i < b; i++) if (lc(s[a - b + i]) != lc(e[i])) return 0;
    return 1;
}
static void scopy(char *d, const char *s, size_t n, size_t max)
{
    size_t i = 0;
    for (; i < n && s[i] && i + 1 < max; i++) d[i] = s[i];
    d[i] = 0;
}

/* ---- files on the card -------------------------------------------------- */

static void file_free(struct cdfile *f)
{
    if (f->start) tlsf_free(tlsf, f->start);
    if (f->count) tlsf_free(tlsf, f->count);
    memset(f, 0, sizeof *f);
}

static int file_open(struct cdfile *f, const char *path)
{
    memset(f, 0, sizeof *f);
    scopy(f->path, path, PATH_N, PATH_N);
    bm_file_t e;
    if (bm_fat_find(path, &e) || e.is_dir) { kprintf("[BM-CD] %s: not found\n", path); return -1; }
    f->size = e.size;
    if (!e.size) return -2;
    int nr = bm_fat_runs(&e, NULL, NULL, 0);
    if (nr <= 0) { kprintf("[BM-CD] %s: cannot map its sectors (%d)\n", path, nr); return -3; }
    f->start = tlsf_malloc(tlsf, (uint32_t)nr * sizeof(uint32_t));
    f->count = tlsf_malloc(tlsf, (uint32_t)nr * sizeof(uint32_t));
    if (!f->start || !f->count) { file_free(f); return -4; }
    f->nrun = bm_fat_runs(&e, f->start, f->count, nr);
    if (f->nrun <= 0) { file_free(f); return -3; }
    return 0;
}

/* bytes off .. off+len-1 of the file into dst (whole card sectors);
   returns where the first byte landed, NULL on an error */
static uint8_t *file_read(const struct cdfile *f, uint64_t off, uint32_t len, uint8_t *dst)
{
    if (off + len > f->size) return NULL;
    uint64_t s0 = off / 512u, s1 = (off + len + 511u) / 512u, base = 0;
    uint32_t got = 0, n = (uint32_t)(s1 - s0);
    for (int r = 0; r < f->nrun && got < n; r++) {
        uint32_t c = f->count[r];
        if (s0 + got < base + c) {
            uint32_t in = (uint32_t)(s0 + got - base), k = c - in;
            if (k > n - got) k = n - got;
            if (bm_sd_read(f->start[r] + in, k, dst + got * 512u)) return NULL;
            got += k;
        }
        base += c;
    }
    return got == n ? dst + (off % 512u) : NULL;
}

/* ---- what kind of image ------------------------------------------------- */

static const uint8_t sync12[12] = { 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0 };

/* a single file: raw (2352) with its mode, or plain 2048 */
static void probe(struct cdfile *f, struct cdtrack *t)
{
    memset(t,0,sizeof *t);
    t->file = (int)(f - cf);
    t->lba = 0; t->fsec = 0;
    t->ss = 2048; t->doff = 0; t->ctl = 4;
    uint8_t *p = buf ? file_read(f, 0, 2352u <= f->size ? 2352u : 16u <= f->size ? 16u : 0u, buf) : NULL;
    if (p && f->size >= 2352u && !memcmp(p, sync12, 12)) {
        t->ss = 2352;
        t->doff = p[15] == 2 ? 24u : 16u;           /* MODE2 (XA form 1): subheader */
    } else if (f->size % 2048u && !(f->size % 2352u)) {
        t->ss = 2352; t->doff = 0; t->ctl = 0;     /* no sync: an audio track */
    }
    f->ss = t->ss;
}

static int skip_sp(const char *s, int i, int n) { while (i < n && (s[i] == ' ' || s[i] == '\t')) i++; return i; }
static int word_is(const char *s, int i, int n, const char *w)
{
    int k = 0;
    for (; w[k]; k++) if (i + k >= n || lc(s[i + k]) != lc(w[k])) return 0;
    return i + k >= n || s[i + k] == ' ' || s[i + k] == '\t';
}
/* Native media uses a two-digit BCD minute field. Keep the existing
 * permissive CD0 time parser for ordinary configurations. */
static int valid_msf(const char *s, int i, int n)
{
    const unsigned limit[] = {99, 59, 74};
    for (unsigned k = 0; k < 3; k++) {
        unsigned v = 0;
        if (k && (i >= n || s[i++] != ':')) return 0;
        int first = i;
        while (i < n && s[i] >= '0' && s[i] <= '9') {
            v = v * 10 + (s[i++] - '0');
            if (v > limit[k]) return 0;
        }
        if (i == first) return 0;
    }
    return skip_sp(s, i, n) == n;
}

static uint32_t msf(const char *s, int i, int n)
{
    uint32_t v[3] = { 0, 0, 0 };
    int k = 0;
    for (; i < n && k < 3; i++) {
        if (s[i] >= '0' && s[i] <= '9') v[k] = v[k] * 10u + (uint32_t)(s[i] - '0');
        else if (s[i] == ':') k++;
        else break;
    }
    return (v[0] * 60u + v[1]) * 75u + v[2];
}

/* a cue sheet: FILE, TRACK, INDEX 01, PREGAP. dir: "amiga/iso/Game" */
static int parse_cue(const char *text, int len, const char *dir, int console)
{
    uint32_t file_base = 0, file_secs = 0, gap = 0;
    int cur_file = -1, want_track = 0;
    struct cdtrack pend;
    memset(&pend, 0, sizeof pend);
    for (int p = 0; p < len; ) {
        int e = p;
        while (e < len && text[e] != '\n' && text[e] != '\r') e++;
        int i = skip_sp(text, p, e);
        if (word_is(text, i, e, "FILE")) {
            if (ncf >= CDF_MAX) return -10;
            i = skip_sp(text, i + 4, e);
            int a, b;
            if (i < e && text[i] == '"') { a = ++i; while (i < e && text[i] != '"') i++; b = i; }
            else { a = i; while (i < e && text[i] != ' ' && text[i] != '\t') i++; b = i; }
            int s = a;                               /* its name alone: next to the .cue */
            for (int k = a; k < b; k++) if (text[k] == '/' || text[k] == '\\' || text[k] == ':') s = k + 1;
            char path[PATH_N];
            scopy(path, dir, PATH_N, PATH_N);
            size_t l = strlen(path);
            if (console && (want_track || s == b || l + 1 + (b - s) >= PATH_N)) return -14;
            if (l + 1 < PATH_N) { path[l++] = '/'; path[l] = 0; }
            scopy(path + l, text + s, (size_t)(b - s), PATH_N - l);
            if (cur_file >= 0) file_base += file_secs;
            if (file_open(&cf[ncf], path)) return -11;
            cur_file = ncf++;
            int type=skip_sp(text,b+(b<e && text[b]=='"'),e);
            cf[cur_file].wave=word_is(text,type,e,"WAVE");
            if (console && !cf[cur_file].wave && !word_is(text,type,e,"BINARY")) return -13;
            cf[cur_file].ss = 0;
            file_secs = 0;
        } else if (word_is(text, i, e, "TRACK")) {
            if (console && want_track) return -14;
            if (cur_file < 0 || ntr >= (int)BMHD_CD_TRACKS) return -12;
            i = skip_sp(text, i + 5, e);
            while (i < e && text[i] >= '0' && text[i] <= '9') i++;
            i = skip_sp(text, i, e);
            memset(&pend, 0, sizeof pend);
            pend.file = cur_file;
            if (word_is(text, i, e, "AUDIO"))            { pend.ss = 2352; pend.doff = 0;  pend.ctl = 0; }
            else if (word_is(text, i, e, "MODE1/2048"))  { pend.ss = 2048; pend.doff = 0;  pend.ctl = 4; }
            else if (word_is(text, i, e, "MODE1/2352"))  { pend.ss = 2352; pend.doff = 16; pend.ctl = 4; }
            else if (word_is(text, i, e, "MODE2/2352"))  { pend.ss = 2352; pend.doff = 24; pend.ctl = 4; }
            else if (word_is(text, i, e, "MODE2/2336"))  { pend.ss = 2336; pend.doff = 8;  pend.ctl = 4; }
            else if (word_is(text, i, e, "MODE2/2048"))  { pend.ss = 2048; pend.doff = 0;  pend.ctl = 4; }
            else return -13;                             /* CDG, CDI ...: not for the Amiga */
            if (console && word_is(text,i,e,"MODE2/2048")) return -13;
            if (!cf[cur_file].ss) {
                cf[cur_file].ss = pend.ss;
                file_secs = (uint32_t)(cf[cur_file].size / pend.ss);
            }
            want_track = 1;
        } else if (word_is(text, i, e, "PREGAP") && want_track) {
            if (console && !valid_msf(text, skip_sp(text, i + 6, e), e)) return -14;
            pend.gap = msf(text, skip_sp(text, i + 6, e), e);
            gap += pend.gap;
        } else if (word_is(text, i, e, "INDEX") && want_track) {
            i = skip_sp(text, i + 5, e);
            int idx = 0;
            int first = i;
            while (i < e && text[i] >= '0' && text[i] <= '9') {
                idx = idx * 10 + (text[i++] - '0');
                if (idx > 99) return -14;
            }
            if (console && (first == i || !valid_msf(text, skip_sp(text, i, e), e))) return -14;
            if (idx == 0) {
                pend.has_zero=1;
                pend.zero=msf(text,skip_sp(text,i,e),e);
            }
            if (idx == 1) {
                pend.fsec = msf(text, skip_sp(text, i, e), e);
                pend.lba = file_base + pend.fsec + gap;
                tr[ntr++] = pend;
                want_track = 0;
            }
        }
        p = e;
        while (p < len && (text[p] == '\n' || text[p] == '\r')) p++;
    }
    if (!ntr || (console && want_track)) return -14;
    leadout = file_base + file_secs + gap;
    return 0;
}

#if defined(FRF_VIRTUAL_AGA) || defined(CD32_MEDIA_TEST)
#include "cd32_layout.h"
unsigned cd32_audio_muted;
#endif
#include "bm_cdda.h"

/* ---- in and out --------------------------------------------------------- */

static void publish(void)
{
    volatile struct bmhd_cd *c = pg;
    if (!c) return;
    c->present = 0;
    __asm__ volatile("dmb ish" ::: "memory");
    c->blocks = ki.blocks;
    c->ntracks = ki.ntracks;
    for (uint32_t i = 0; i <= BMHD_CD_TRACKS; i++) { c->start[i] = ki.start[i]; c->ctl[i] = ki.ctl[i]; }
    for (int i = 0; i < 64; i++) c->name[i] = ki.name[i];
    __asm__ volatile("dmb ish" ::: "memory");
    c->changes = ki.changes;
    __asm__ volatile("dmb ish" ::: "memory");
    c->present = ki.present;
    __asm__ volatile("dsb ish" ::: "memory");
}

static void unload(void)
{
    cdda_stop();
#if defined(FRF_VIRTUAL_AGA) || defined(CD32_MEDIA_TEST)
    native_layout=0;
#endif
    if (pg) { pg->present = 0; __asm__ volatile("dsb ish" ::: "memory"); }
    for (int i = 0; i < ncf; i++) file_free(&cf[i]);
    ncf = 0; ntr = 0; leadout = 0;
    memset(&ki, 0, sizeof ki);
    cur[0] = 0;
}

static int load(const char *path, int console)
{
    if (!buf) buf = tlsf_malloc(tlsf, BUF_BYTES);
    if (!buf) return -1;
    if (ieq_end(path, ".cue")) {
        bm_file_t e;
        if (bm_fat_find(path, &e) || e.is_dir || !e.size || e.size > 16384u) return -2;
        char *t = tlsf_malloc(tlsf, (uint32_t)e.size + 1u);
        if (!t) return -1;
        int n = bm_fat_read(&e, t, (uint32_t)e.size);
        int rc = -3;
        if (n > 0 && (!console || (uint32_t)n == e.size)) {
            char dir[PATH_N];
            scopy(dir, path, PATH_N, PATH_N);
            char *sl = strrchr(dir, '/');
            if (sl) *sl = 0;
            rc = parse_cue(t, n, dir, console);
        }
        tlsf_free(tlsf, t);
        if (rc) return rc;
    } else {
        if (file_open(&cf[0], path)) return -4;
        ncf = 1;
        probe(&cf[0], &tr[0]);
        ntr = 1;
        leadout = (uint32_t)(cf[0].size / tr[0].ss);
    }
#if defined(FRF_VIRTUAL_AGA) || defined(CD32_MEDIA_TEST)
    if (console) {
        if (!cd32_layout()) return -15;
        native_layout=1;
    }
#else
    (void)console;
#endif
    if (!leadout) return -5;
    ki.blocks = leadout;
    ki.ntracks = (uint32_t)ntr;
    for (int i = 0; i < ntr; i++) { ki.start[i] = tr[i].lba; ki.ctl[i] = tr[i].ctl; }
    ki.start[ntr] = leadout;
    const char *b = strrchr(path, '/');
    scopy(ki.name, b ? b + 1 : path, 64, 64);
    ki.present = 1;
    scopy(cur, path, PATH_N, PATH_N);
    return 0;
}

static void change(const char *path, int console)
{
    unload();
    int rc = 0;
    if (path && path[0]) {
        rc = load(path,console);
        if (rc) {
            kprintf("[BM-CD] %s: cannot use it (%d)\n", path, rc);
            unload();
        } else {
            kprintf("[BM-CD] CD0: %s, %u sectors, %d track(s)", path, leadout, ntr);
            for (int i = 0; i < ntr && i < 4; i++)
                kprintf("%s%u%s", i ? ", " : " (", tr[i].ss, tr[i].ctl ? " data" : " audio");
            kprintf("%s\n", ntr > 4 ? " ...)" : ")");
        }
    } else kprintf("[BM-CD] CD0: empty\n");
    ki.changes = ++nchanges;
    publish();
}

/* ---- the outside -------------------------------------------------------- */

/* cdimage0=amiga/iso/x.iso,image  (WinUAE: cdimage0=C:\CDs\x.cue,image) */
void bm_cd_boot(const char *t)
{
    if (!t) return;
    for (const char *p = t; *p; ) {
        const char *le = p;
        while (*le && *le != '\n') le++;
        const char *q = p;
        while (q < le && (*q == ' ' || *q == '\t')) q++;
        if (le - q > 10 && !strncmp(q, "cdimage0=", 9)) {
            const char *v = q + 9, *e;
            if (*v == '"') { v++; e = v; while (e < le && *e != '"') e++; }
            else { e = v; while (e < le && *e != ',' && *e != '\r') e++; }
            while (e > v && e[-1] == ' ') e--;
            const char *b = v;                       /* the name alone, in amiga/iso */
            int in_iso = e - v > 10 && !strncmp(v, "amiga/iso/", 10);
            if (!in_iso) for (const char *s = v; s < e; s++) if (*s == '/' || *s == '\\' || *s == ':') b = s + 1;
            char path[PATH_N] = "amiga/iso/";
            if (in_iso) scopy(path, v, (size_t)(e - v), PATH_N);
            else scopy(path + 10, b, (size_t)(e - b), PATH_N - 10);
            if (e > b) change(path,0);
        }
        p = *le ? le + 1 : le;
    }
}

void bm_cd_attach(volatile struct bmhd_cd *c)
{
    pg = c;
    cp.halt = 1;                         /* v1.68: the Amiga was reset - the music ends */
    c->play_state = BMHD_PLAY_NONE;
    publish();
}

void bm_cd_insert(const char *path)
{
    scopy(req_path, path ? path : "", PATH_N, PATH_N);
    __asm__ volatile("dmb ish" ::: "memory");
    req_seq++;
}

void bm_cd_poll(void)
{
    uint32_t s = req_seq;
    if (s == done_seq) return;
    __asm__ volatile("dmb ish" ::: "memory");
    char p[PATH_N];
    scopy(p, req_path, PATH_N, PATH_N);
    done_seq = s;
    change(p,0);
}

const char *bm_cd_path(int which)
{
    if (!ki.present) return "";
    if (which == 0) return cur;
    return which >= 1 && which <= ncf && strcmp(cf[which - 1].path, cur) ? cf[which - 1].path : "";
}

/* the SMB server and the file page: is this file part of the disc? */
int bm_cd_in_use(const char *path)
{
    if (!ki.present || !path) return 0;
    for (int i = 0; i <= ncf; i++) {
        const char *a = i ? cf[i - 1].path : cur, *b = path;
        while (*a && lc(*a) == lc(*b)) { a++; b++; }
        if (!*a && !*b) return 1;
    }
    return 0;
}

int32_t bm_cd_read(uint32_t lba, uint32_t n, volatile uint8_t *out)
{
    if (!ki.present) return -1;
    if (!n || n > BMHD_CD_MAXSEC || lba >= leadout || n > leadout - lba) return -2;
    cdda_stop();                         /* v1.68: one head - reading ends the music */
    uint32_t done = 0;
    while (done < n) {
        uint32_t s = lba + done;
        int t = 0;
        while (t + 1 < ntr && tr[t + 1].lba <= s) t++;
        const struct cdtrack *k = &tr[t];
        if (k->ctl != 4) return -3;
        uint32_t end = t + 1 < ntr ? tr[t + 1].lba : leadout;
        uint32_t m = n - done;
        if (m > end - s) m = end - s;
        uint32_t fs = k->fsec + (s >= k->lba ? s - k->lba : 0);
        const struct cdfile *f = &cf[k->file];
        uint64_t off = (uint64_t)fs * k->ss + k->doff;
        uint8_t *src = file_read(f, off, (m - 1u) * k->ss + 2048u, buf);
        if (!src) return f->size < off + 2048u ? -2 : -4;
        for (uint32_t j = 0; j < m; j++)
            memcpy((void *)(out + (done + j) * 2048u), src + j * k->ss, 2048);
        done += m;
    }
    {   /* log.txt: the first reads, to see a file system at work */
        static uint32_t nlog;
        if (nlog < 40) { nlog++; kprintf("[BM-CD] read %u + %u ok\n", lba, n); }
    }
    return (int32_t)n;
}

/* v1.68: an audio track's samples as data (READ CD, "CDDA as files") */
int32_t bm_cd_raw(uint32_t lba, uint32_t n, volatile uint8_t *out)
{
    if (!ki.present) return -1;
    if (!n || n > BMHD_CD_RAWSEC || lba >= leadout || n > leadout - lba) return -2;
    for (int t = 0; t < ntr; t++) {
        uint32_t end = t + 1 < ntr ? tr[t + 1].lba : leadout;
        if (tr[t].ctl && tr[t].lba < lba + n && end > lba) return -3;
    }
    cdda_stop();
    return cdda_read(lba, n, (uint8_t *)out) ? -4 : (int32_t)n;
}

#if defined(FRF_VIRTUAL_AGA) || defined(CD32_MEDIA_TEST)
/* CD32 owns the drive instead of CD0 in console mode. Storage core only
 * after boot. Keep raw Mode 1 headers and the original parity bytes. */
#include "cd32_media.h"
unsigned cd32_open(const char *path, struct cd32_toc *toc)
{
    memset(toc,0,sizeof *toc);
    change(path,1);
    if (!ki.present) return 0;
    for (int i=0;i<ntr;i++) {
        const struct cdtrack *k=&tr[i];
        toc->data[i]=k->ctl==4;
        toc->start[i]=k->lba;
        toc->pregap[i]=k->lba-spans[i].begin+k->gap;
    }
    toc->tracks=ntr;
    toc->sectors=leadout;
    return tr[0].ss;
}

int cd32_fetch(unsigned lba, uint8_t *raw)
{
    if (lba>=leadout || !ntr) return 0;
    int t=0;
    while (t+1<ntr && tr[t+1].lba<=lba) t++;
    const struct cdtrack *k=&tr[t];
    if (!k->ctl) return 0;
    const struct cd_span *span=&spans[t];
    if (lba<span->begin || lba-span->begin>=span->frames) return 0;
    uint64_t off=span->offset+(uint64_t)(lba-span->begin)*k->ss;
    uint8_t *p=file_read(&cf[k->file],off,k->ss,buf);
    if (!p) return 0;
    if (k->ss==2352) {
        if (p[15]!=1) return 0;
        memcpy(raw,p,2352);
    } else {
        memset(raw,0,2352);
        memset(raw+1,255,10);
        cd_msf(raw+12,lba+150);
        raw[15]=1;
        memcpy(raw+16,p,2048);
    }
    return 1;
}

unsigned cd32_progress(unsigned *lba)
{
    cdda_lock();
    unsigned state=cp.state;
    *lba=cp.rd;
    cdda_unlock();
    return state==BMHD_PLAY_ON ? CD_AUDIO_ON :
           state==BMHD_PLAY_PAUSED ? CD_AUDIO_PAUSE :
           state==BMHD_PLAY_DONE ? CD_AUDIO_END : CD_AUDIO_ERROR;
}
#endif
