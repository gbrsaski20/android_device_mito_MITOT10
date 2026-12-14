/*
 * mtkrepart - MT6582 MBR/EBR dump + strictly-verified sector patcher
 *
 * The device-side tool deliberately contains NO repartition "logic". It only:
 *   dump    <dir>            copy live MBR/EBR sectors + dumchar_info (READ ONLY)
 *   scan                     list valid 55AA BR sectors and their offsets (READ ONLY)
 *   verify  <dir>            confirm live sectors still equal the dumped baseline
 *   check   <patchfile>      validate every patch against live bytes (NO WRITES)
 *   apply   <dir> <patchfile> backup, re-validate, write patches, verify readback
 *   restore <dir>            restore original sectors from backup
 *
 * Patch file format (one patch per line, '#' comments):
 *   <sector_dec> <offset_dec> <expected_hex> <new_hex>
 * Every byte range must match expected_hex on the live device or apply aborts
 * before any write. Each patch is at most 64 bytes.
 */
#define _LARGEFILE64_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include <inttypes.h>
#include <dirent.h>

#define DEV "/dev/block/mmcblk0"
#define SECTOR 512
#define PT_OFF 446
#define NENT 4
#define MBR_LBA 12288ULL
#define EBR1_LBA 13312ULL
#define MAXB 64

typedef struct { uint8_t flag,type; uint32_t lba,sec; int present; } ent_t;
typedef struct { uint8_t buf[SECTOR]; ent_t e[NENT]; } br_t;

typedef struct { off64_t sec; int off; int len; uint8_t exp[MAXB], nw[MAXB]; } patch_t;

static uint32_t rd32(const uint8_t *p){ return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
static void wr32(uint8_t *p,uint32_t v){ p[0]=v&0xff; p[1]=(v>>8)&0xff; p[2]=(v>>16)&0xff; p[3]=(v>>24)&0xff; }
static int hexval(int c){ if(c>='0'&&c<='9')return c-'0'; if(c>='a'&&c<='f')return c-'a'+10; if(c>='A'&&c<='F')return c-'A'+10; return -1; }
static int parse_hex(const char *s,uint8_t *out,int max){
    int n=strlen(s); if(n%2||n/2>max) return -1;
    for(int i=0;i<n/2;i++){ int a=hexval(s[2*i]),b=hexval(s[2*i+1]); if(a<0||b<0)return -1; out[i]=(a<<4)|b; }
    return n/2;
}
static int mkdir_p(const char *p){ if(mkdir(p,0755)==0) return 0; return errno==EEXIST?0:-1; }
static void mkpath(char *out,size_t n,const char *dir,const char *name){ snprintf(out,n,"%s/%s",dir,name); }

static int read_sector(off64_t lba,uint8_t *buf){
    int fd=open(DEV,O_RDONLY);
    if(fd<0){ fprintf(stderr,"open %s: %s\n",DEV,strerror(errno)); return -1; }
    if(lseek64(fd,lba*SECTOR,SEEK_SET)<0){ perror("lseek64"); close(fd); return -1; }
    ssize_t n=read(fd,buf,SECTOR); close(fd);
    if(n!=SECTOR){ fprintf(stderr,"short read at sector %" PRIu64 "\n",lba); return -1; }
    return 0;
}
static int write_sector(off64_t lba,const uint8_t *buf){
    int fd=open(DEV,O_WRONLY);
    if(fd<0){ fprintf(stderr,"open %s: %s\n",DEV,strerror(errno)); return -1; }
    if(lseek64(fd,lba*SECTOR,SEEK_SET)<0){ perror("lseek64"); close(fd); return -1; }
    ssize_t n=write(fd,buf,SECTOR); fsync(fd); close(fd);
    if(n!=SECTOR){ fprintf(stderr,"short write at sector %" PRIu64 "\n",lba); return -1; }
    return 0;
}
static void parse_br(br_t *br){
    const uint8_t *p=br->buf+PT_OFF;
    for(int i=0;i<NENT;i++){
        const uint8_t *e=p+i*16; ent_t *o=&br->e[i];
        o->flag=e[0]; o->type=e[4]; o->lba=rd32(e+8); o->sec=rd32(e+12);
        o->present=(e[0]!=0||e[4]!=0);
    }
}
static void print_br(const char *label,const br_t *br){
    printf("%s:\n",label);
    for(int i=0;i<NENT;i++){ ent_t *e=&br->e[i];
        if(!e->present){ printf("  slot%d: <empty>\n",i+1); continue; }
        printf("  slot%d: type=0x%02x lba=%u sec=%u (%.1f MiB @ %.1f MiB)\n",i+1,e->type,
               e->lba,e->sec,e->sec/2048.0,e->lba/2048.0);
    }
}
/* A real MTK MBR/EBR ends with 55 AA and has at least one nonempty entry.
 * An all-zero sector is NOT a partition table - refuse to call it a dump. */
static int is_valid_br(const uint8_t *b){
    if(b[510]!=0x55 || b[511]!=0xaa) return 0;
    const uint8_t *p=b+PT_OFF; int n=0;
    for(int i=0;i<NENT;i++){
        const uint8_t *e=p+i*16;
        uint32_t lba=rd32(e+8), sec=rd32(e+12);
        if(e[4]!=0 && sec!=0 && lba!=0) n++;
    }
    return n>0;
}
/* Scan a sector range once (single open) for valid BR sectors. */
static int scan_brs(off64_t start,off64_t end,off64_t *found,int max,uint8_t *store){
    int fd=open(DEV,O_RDONLY);
    if(fd<0){ fprintf(stderr,"open %s: %s\n",DEV,strerror(errno)); return -1; }
    int n=0;
    for(off64_t l=start;l<=end && n<max;l++){
        if(lseek64(fd,l*SECTOR,SEEK_SET)<0) break;
        uint8_t *s=store+(size_t)n*SECTOR;
        if(read(fd,s,SECTOR)!=SECTOR) break;
        if(is_valid_br(s)) found[n++]=l;
    }
    close(fd); return n;
}
/* Read actual sector locations recorded by dump, so verify/apply stay consistent. */
static void report_lbas(const char *dir,off64_t *m,off64_t *e){
    char p[1024]; mkpath(p,sizeof p,dir,"dump_report.txt");
    FILE *f=fopen(p,"r"); if(!f) return;
    char line[256];
    while(fgets(line,sizeof line,f)){
        off64_t v;
        if(sscanf(line,"mbr_lba=%" SCNd64,&v)==1) *m=v;
        else if(sscanf(line,"ebr1_lba=%" SCNd64,&v)==1) *e=v;
    }
    fclose(f);
}
static void save_file(const char *dir,const char *name,const uint8_t *buf,int len){
    char p[1024]; mkpath(p,sizeof p,dir,name); FILE *f=fopen(p,"wb");
    if(f){ fwrite(buf,1,len,f); fclose(f); }
}
static int load_file(const char *dir,const char *name,uint8_t *buf,int max){
    char p[1024]; mkpath(p,sizeof p,dir,name); FILE *f=fopen(p,"rb");
    if(!f){ fprintf(stderr,"missing baseline: %s\n",p); return -1; }
    int n=fread(buf,1,max,f); fclose(f);
    if(n!=max){ fprintf(stderr,"bad baseline size: %s\n",p); return -1; }
    return 0;
}
static int load_patches(const char *path,patch_t *out,int max){
    FILE *f=fopen(path,"r"); if(!f){ fprintf(stderr,"cannot open %s\n",path); return -1; }
    char line[512]; int n=0;
    while(fgets(line,sizeof line,f)){
        if(line[0]=='#'||line[0]=='\n') continue;
        off64_t sec; int off; char ex[MAXB*2+2],nw[MAXB*2+2];
        if(sscanf(line,"%" SCNd64 " %d %511s %511s",&sec,&off,ex,nw)!=4){
            fprintf(stderr,"bad patch line: %s",line); fclose(f); return -1;
        }
        if(n>=max){ fprintf(stderr,"too many patches\n"); fclose(f); return -1; }
        patch_t *p=&out[n]; p->sec=sec; p->off=off;
        p->len=parse_hex(ex,p->exp,MAXB);
        int l2=parse_hex(nw,p->nw,MAXB);
        if(p->len<1||l2!=p->len||off<0||off+p->len>SECTOR){ fprintf(stderr,"invalid patch: %s",line); fclose(f); return -1; }
        n++;
    }
    fclose(f); return n;
}
static int cache_patch_sector(patch_t *ps,int n,off64_t sec,uint8_t *buf){
    /* load live sector into buf if it is referenced; used by check/apply */
    int used=0; for(int i=0;i<n;i++) if(ps[i].sec==sec) used=1;
    if(!used) return 0;
    return read_sector(sec,buf);
}

int main(int argc,char **argv){
    if(argc<2){ fprintf(stderr,"usage: mtkrepart <mode> ...\n"); return 2; }
    const char *mode=argv[1];
    uint8_t tmp[SECTOR]; br_t mbr,ebr1,ebr2;

    if(!strcmp(mode,"dump")){
        if(argc<3){ fprintf(stderr,"dump <out-dir>\n"); return 2; }
        mkdir_p(argv[2]);
        off64_t mbr_lba=MBR_LBA, ebr1_lba=EBR1_LBA;
        static uint8_t scanbuf[64*SECTOR]; off64_t found[64];

        /* MBR: prefer the MT6582 standard LBA, but accept a discovered one. */
        int mbr_ok = (read_sector(MBR_LBA,tmp)==0 && is_valid_br(tmp));
        if(!mbr_ok){
            fprintf(stderr,"No valid MBR at LBA %" PRIu64 " - scanning 0..131072 ...\n",MBR_LBA);
            int n=scan_brs(0,131072,found,64,scanbuf);
            if(n<1){ fprintf(stderr,"ABORT: no sector with 55 AA signature + partition entries found.\n"); return 4; }
            mbr_lba=found[0]; memcpy(tmp,scanbuf,SECTOR);
            fprintf(stderr,"Using MBR candidate at LBA %" PRIu64 "\n",mbr_lba);
        }
        memcpy(mbr.buf,tmp,SECTOR); parse_br(&mbr);

        /* EBR1: normally MBR+1024 sectors; otherwise next valid BR after MBR. */
        int ebr_ok = (read_sector(mbr_lba+1024,tmp)==0 && is_valid_br(tmp));
        if(ebr_ok) ebr1_lba=mbr_lba+1024;
        else {
            fprintf(stderr,"No valid EBR1 at LBA %" PRIu64 " - scanning nearby ...\n",mbr_lba+1024);
            int n=scan_brs(mbr_lba+1,mbr_lba+8192,found,64,scanbuf);
            int pick=-1; for(int i=0;i<n;i++) if(found[i]!=mbr_lba){ pick=i; break; }
            if(pick<0){ fprintf(stderr,"WARNING: no EBR1 found; EBR1.bin will mirror MBR.\n"); }
            else { ebr1_lba=found[pick]; memcpy(tmp,scanbuf+(size_t)pick*SECTOR,SECTOR); }
        }
        memcpy(ebr1.buf,tmp,SECTOR); parse_br(&ebr1);

        save_file(argv[2],"MBR.bin",mbr.buf,SECTOR);
        save_file(argv[2],"EBR1.bin",ebr1.buf,SECTOR);
        { char cmd[1024]; snprintf(cmd,sizeof cmd,"cp /proc/dumchar_info %s/dumchar_info.txt 2>/dev/null",argv[2]); system(cmd); }
        { char cmd[1024]; snprintf(cmd,sizeof cmd,"cp /proc/partitions %s/proc_partitions.txt 2>/dev/null",argv[2]); system(cmd); }
        char rp[1024]; mkpath(rp,sizeof rp,argv[2],"dump_report.txt");
        FILE *rep=fopen(rp,"w");
        if(rep){
            fprintf(rep,"mbr_lba=%" PRIu64 "\n",mbr_lba);
            fprintf(rep,"ebr1_lba=%" PRIu64 "\n",ebr1_lba);
            fprintf(rep,"mbr_sig=%02x%02x\n",mbr.buf[510],mbr.buf[511]);
            fprintf(rep,"ebr1_sig=%02x%02x\n",ebr1.buf[510],ebr1.buf[511]);
            fclose(rep);
        }
        printf("Baseline dumped to %s\n",argv[2]);
        printf("MBR LBA=%" PRIu64 "\n",mbr_lba); print_br("MBR",&mbr);
        printf("EBR1 LBA=%" PRIu64 "\n",ebr1_lba); print_br("EBR1",&ebr1);
        return 0;
    }

    if(!strcmp(mode,"scan")){
        static uint8_t sb[64*SECTOR]; off64_t found[64];
        int n=scan_brs(0,131072,found,64,sb);
        if(n<0) return 1;
        printf("Found %d valid BR sector(s):\n",n);
        for(int i=0;i<n;i++){
            br_t b; memcpy(b.buf,sb+(size_t)i*SECTOR,SECTOR); parse_br(&b);
            printf("--- LBA %" PRIu64 " (sig %02x%02x) ---\n",found[i],b.buf[510],b.buf[511]);
            print_br("BR",&b);
        }
        if(n==0) fprintf(stderr,"None found: sector 0..131072 has no 55 AA + entries.\n");
        return 0;
    }

    if(!strcmp(mode,"verify")){
        if(argc<3){ fprintf(stderr,"verify <dump-dir>\n"); return 2; }
        uint8_t a[SECTOR],b[SECTOR];
        if(load_file(argv[2],"MBR.bin",a,SECTOR)||load_file(argv[2],"EBR1.bin",b,SECTOR)) return 1;
        off64_t ml=MBR_LBA,el=EBR1_LBA; report_lbas(argv[2],&ml,&el);
        if(read_sector(ml,tmp)||memcmp(tmp,a,SECTOR)){ fprintf(stderr,"MBR MISMATCH at LBA %" PRIu64 "\n",ml); return 3; }
        if(read_sector(el,tmp)||memcmp(tmp,b,SECTOR)){ fprintf(stderr,"EBR1 MISMATCH at LBA %" PRIu64 "\n",el); return 3; }
        printf("Live partition table matches baseline.\n"); return 0;
    }

    if(!strcmp(mode,"check")){
        if(argc<3){ fprintf(stderr,"check <patchfile>\n"); return 2; }
        patch_t ps[256]; int n=load_patches(argv[2],ps,256); if(n<0) return 1;
        printf("Checking %d patch(es) against live device (NO WRITES)...\n",n);
        for(int i=0;i<n;i++){
            uint8_t s[SECTOR]; if(read_sector(ps[i].sec,s)) return 1;
            if(memcmp(s+ps[i].off,ps[i].exp,ps[i].len)){
                fprintf(stderr,"MISMATCH patch %d @ sector %" PRIu64 " +%d: expected ",i+1,ps[i].sec,ps[i].off);
                for(int k=0;k<ps[i].len;k++) fprintf(stderr,"%02x",ps[i].exp[k]);
                fprintf(stderr," got ");
                for(int k=0;k<ps[i].len;k++) fprintf(stderr,"%02x",s[ps[i].off+k]);
                fprintf(stderr,"\n"); return 3;
            }
            printf("  patch %d OK (sector %" PRIu64 " +%d)\n",i+1,ps[i].sec,ps[i].off);
        }
        printf("ALL PATCHES VALID - safe to apply.\n"); return 0;
    }

    if(!strcmp(mode,"apply")){
        if(argc<4){ fprintf(stderr,"apply <backup-dir> <patchfile>\n"); return 2; }
        const char *bk=argv[2]; patch_t ps[256]; int n=load_patches(argv[3],ps,256); if(n<0) return 1;
        mkdir_p(bk); mkdir_p("/sdcard/mito-repart/backup");
        /* Pass 1: validate every patch before any write */
        for(int i=0;i<n;i++){
            uint8_t s[SECTOR]; if(read_sector(ps[i].sec,s)) return 1;
            if(memcmp(s+ps[i].off,ps[i].exp,ps[i].len)){
                fprintf(stderr,"MISMATCH at patch %d - ABORT, nothing written\n",i+1); return 3;
            }
        }
        printf("All %d patches verified against live device.\n",n);
        /* Pass 2: back up each distinct affected sector */
        for(int i=0;i<n;i++){
            int seen=0; for(int j=0;j<i;j++) if(ps[j].sec==ps[i].sec) seen=1;
            if(seen) continue;
            uint8_t s[SECTOR]; if(read_sector(ps[i].sec,s)) return 1;
            char name[64]; snprintf(name,sizeof name,"sector_%" PRIu64 ".bin",ps[i].sec);
            save_file(bk,name,s,SECTOR);
        }
        printf("Original sectors backed up to %s\n",bk);
        /* Pass 3: write patched sectors */
        for(int i=0;i<n;i++){
            uint8_t s[SECTOR]; if(read_sector(ps[i].sec,s)) return 1;
            memcpy(s+ps[i].off,ps[i].nw,ps[i].len);
            if(write_sector(ps[i].sec,s)) return 1;
        }
        /* Pass 4: verify all patches landed */
        for(int i=0;i<n;i++){
            uint8_t s[SECTOR]; if(read_sector(ps[i].sec,s)) return 1;
            if(memcmp(s+ps[i].off,ps[i].nw,ps[i].len)){ fprintf(stderr,"VERIFY FAILED patch %d\n",i+1); return 7; }
        }
        printf("APPLIED and verified (%d patches).\n",n);
        off64_t ml=MBR_LBA,el=EBR1_LBA; report_lbas("/sdcard/mito-repart/dump",&ml,&el);
        if(read_sector(ml,tmp)==0){ br_t now; memcpy(now.buf,tmp,SECTOR); parse_br(&now); print_br("MBR (now)",&now); }
        return 0;
    }

    if(!strcmp(mode,"restore")){
        if(argc<3){ fprintf(stderr,"restore <backup-dir>\n"); return 2; }
        const char *bk=argv[2];
        /* restore every sector_*.bin in backup dir */
        char cmd[1024];
        snprintf(cmd,sizeof cmd,"ls %s/sector_*.bin 2>/dev/null | wc -l",bk);
        /* do it in C via dir scan */
        DIR *d=opendir(bk); if(!d){ perror("opendir"); return 1; }
        struct dirent *de; int cnt=0;
        while((de=readdir(d))){
            off64_t sec; char rest[64];
            if(sscanf(de->d_name,"sector_%" SCNd64 ".bin%63s",&sec,rest)!=1) continue;
            uint8_t s[SECTOR];
            char p[1024]; snprintf(p,sizeof p,"%s/%s",bk,de->d_name);
            FILE *f=fopen(p,"rb"); if(!f) continue;
            int got=fread(s,1,SECTOR,f); fclose(f);
            if(got!=SECTOR) continue;
            if(write_sector(sec,s)) { closedir(d); return 1; }
            printf("restored sector %" PRIu64 "\n",sec); cnt++;
        }
        closedir(d); printf("Restored %d sector(s).\n",cnt); return 0;
    }

    fprintf(stderr,"unknown mode: %s\n",mode); return 2;
}
