/* SPDX-License-Identifier: MIT
 * Included by bm_cd.c. CUE times are frames, not byte offsets. Each span
 * includes stored INDEX 00 audio but excludes synthetic PREGAP silence. */
#pragma once
struct cd_span {
    uint64_t offset, bytes;
    unsigned begin, frames;
};
static struct cd_span spans[BMHD_CD_TRACKS];
static int native_layout;

static unsigned wave_le(const uint8_t *p)
{
    return p[0] | (unsigned)p[1]<<8 | (unsigned)p[2]<<16 | (unsigned)p[3]<<24;
}

/* Return data payload boundaries without loading whole tracks. */
static int wave_bounds(struct cdfile *f, uint64_t *offset, uint64_t *bytes)
{
    uint8_t *p=file_read(f,0,12,buf);
    if (!p || memcmp(p,"RIFF",4) || memcmp(p+8,"WAVE",4)) return 0;
    uint64_t end=8ull+wave_le(p+4);
    if (end>f->size) return 0;
    int fmt=0, data=0;
    unsigned chunks=0;
    for (uint64_t at=12; at+8<=end && ++chunks<=256; ) {
        p=file_read(f,at,8,buf);
        if (!p) return 0;
        unsigned len=wave_le(p+4);
        at+=8;
        if (len>end-at) return 0;
        if (!memcmp(p,"fmt ",4)) {
            if (fmt || len<16 || !(p=file_read(f,at,16,buf))) return 0;
            /* PCM tag 1, two channels, 44100 frames/s, 4 bytes/frame. */
            if (wave_le(p)!=0x00020001 || wave_le(p+4)!=44100 ||
                wave_le(p+8)!=176400 || wave_le(p+12)!=0x00100004) return 0;
            fmt=1;
        } else if (!memcmp(p,"data",4)) {
            if (data || !len || len%4) return 0;
            *offset=at;
            *bytes=len;
            data=1;
        }
        if (data && fmt) return 1;
        at+=(uint64_t)len+(len&1u);
    }
    return 0;
}

static int cd32_layout(void)
{
    unsigned disc=0;
    int i=0;
    for (int file=0;file<ncf;file++) {
        struct cdfile *f=&cf[file];
        uint64_t off=0, left=f->size;
        if (i>=ntr || tr[i].file!=file) return 0;
        if (f->wave && !wave_bounds(f,&off,&left)) {
            kprintf("[CD32] unsupported or damaged WAV: %s\n",f->path);
            return 0;
        }
        unsigned cursor=0;
        for (;i<ntr && tr[i].file==file;i++) {
            struct cdtrack *k=&tr[i];
            int more=i+1<ntr && tr[i+1].file==file;
            if ((k->ss!=2048 && k->ss!=2352) || k->doff>16 ||
                (f->wave && k->ctl) || k->fsec<cursor || k->fsec>=449850 ||
                k->gap>=449850 || (k->has_zero && k->zero!=cursor)) return 0;
            uint64_t bytes=left;
            if (more) {
                const struct cdtrack *next=&tr[i+1];
                unsigned boundary=next->has_zero ? next->zero : next->fsec;
                if (boundary<=k->fsec || boundary>=449850) return 0;
                bytes=(uint64_t)(boundary-cursor)*k->ss;
            }
            if (!bytes || bytes>left || (!f->wave && bytes%k->ss)) return 0;
            uint64_t frames=(bytes+k->ss-1)/k->ss;
            if (k->fsec-cursor>=frames || disc+k->gap+frames>=449850) return 0;
            disc+=k->gap;
            spans[i]=(struct cd_span){off,bytes,disc,(unsigned)frames};
            k->lba=disc+(k->fsec-cursor);
            if (!i && k->lba) return 0;
            kprintf("[CD32] track %d %s LBA %u, file %d byte %u, %u frames x %u\n",
                    i+1,k->ctl ? "data" : f->wave ? "WAV" : "audio",
                    k->lba,file+1,(unsigned)off,(unsigned)frames,k->ss);
            disc+=frames;
            cursor+=frames;
            off+=bytes;
            left-=bytes;
        }
    }
    if (i!=ntr) return 0;
    leadout=disc;
    return 1;
}

/* Split batches at span boundaries. Stored pregaps are read normally.
 * Silence covers virtual gaps and a partial final PCM sector. */
static int cd32_audio_read(unsigned s,unsigned n,uint8_t *dst)
{
    while (n) {
        int i=0;
        while (i<ntr && s>=spans[i].begin+spans[i].frames) i++;
        if (i==ntr) return -4;
        const struct cd_span *span=&spans[i];
        unsigned count=span->begin+span->frames-s;
        if (s<span->begin) count=span->begin-s;
        if (count>n) count=n;
        if (count>8) count=8;
        unsigned len=count*2352;
        if (s<span->begin || tr[i].ctl) memset(dst,0,len);
        else {
            uint64_t rel=(uint64_t)(s-span->begin)*2352;
            unsigned take=span->bytes-rel<len ? (unsigned)(span->bytes-rel) : len;
            uint8_t *p=file_read(&cf[tr[i].file],span->offset+rel,take,buf);
            if (!p) return -4;
            memcpy(dst,p,take);
            if (take<len) memset(dst+take,0,len-take);
        }
        s+=count; n-=count; dst+=len;
    }
    return 0;
}
