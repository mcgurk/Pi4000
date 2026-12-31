/* SPDX-License-Identifier: MIT
 * Exercise the SMB directory handler on the same disposable card as fat_test. */
#include <assert.h>
#include <stdio.h>
#define BM_SMB_HOST_TEST
#include "../../../machine/arm/bm_smb.c"
extern FILE *sd_img;
uint64_t bm_smb_unix_now(void) { return 0; }

static int listed(const char *dir, const char *entry)
{
    static smb_conn_t conn;
    uint8_t rq[96]={0}, rs[8192]={0}, want[256];
    ctx_t x={.c=&conn,.rq=rq,.rqn=sizeof rq,.rs=rs,.cap=sizeof rs-64};
    handle_t *h=&conn.h[0];
    memset(h,0,sizeof *h);
    h->used=1;
    h->kind=strcmp(dir,"amiga")!=0;
    strcpy(h->path,dir);
    rq[66]=12;
    put_fid(rq+72,&conn,h);
    p32(rq+92,x.cap-8);
    assert(do_query_directory(&x)>8 && !x.status);
    free(h->ents);
    unsigned n=u16_out(want,entry);
    for (uint8_t *p=rs+72;;p+=g32(p)) {
        if (g32(p+8)==n && !memcmp(p+12,want,n)) return 1;
        if (!g32(p)) return 0;
    }
}

int main(int argc,char **argv)
{
    assert(argc==2);
    sd_img=fopen(argv[1],"r+b");
    assert(sd_img && !bm_fat_mount(1));
    bm_file_t f;
    assert(!cd32_prepare_dir());
    assert(listed("amiga","CD32") && listed("amiga","hdd"));
    assert(!bm_fat_rename("amiga/CD32","amiga","cd"));
    assert(!cd32_prepare_dir() && !bm_fat_find("amiga/cd",&f));
    assert(!bm_fat_create("amiga/CD32","AudioTest",1,&f));
    assert(!bm_fat_create("amiga/CD32/AudioTest","disc.cue",0,&f));
    assert(!bm_fat_write_at(&f,0,"cue",3));
    assert(!cd32_prepare_dir() && !cd32_prepare_dir());
    assert(!bm_fat_find("amiga/cd",&f));
    assert(listed("amiga","CD32") && listed("amiga/CD32","AudioTest"));
    assert(listed("amiga/CD32/AudioTest","disc.cue"));
    uint8_t w[256]; char path[256]; int root;
    assert(!name_in(w,u16_out(w,"cD32\\AudioTest\\disc.cue"),path,sizeof path,&root));
    assert(!root && !strcmp(path,"amiga/CD32/AudioTest/disc.cue"));
    char data[3];
    assert(!bm_fat_find(path,&f) && bm_fat_read(&f,data,3)==3 && !memcmp(data,"cue",3));
    assert(!bm_fat_find("amiga/cd",&f) && !bm_fat_find(path,&f));
    assert(!listed("amiga","cd"));
    assert(name_in(w,u16_out(w,"cd"),path,sizeof path,&root)==-2);
    assert(name_in(w,u16_out(w,"CD32extra"),path,sizeof path,&root)==-2);
    assert(name_in(w,u16_out(w,"CD32/../dat"),path,sizeof path,&root)<0);
    fclose(sd_img);
    puts("CD32 folder isolation and SMB QUERY_DIRECTORY OK");
}
