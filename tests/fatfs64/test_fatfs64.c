/* Test only: sparse virtual disk in heap. NEVER opens any physical drive. */
#include "ff.h"
#include "diskio.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define SECTORS ((DWORD)134217728UL) /* 64 GiB, deliberately above 32 GiB */
#define BUCKETS 65536
struct Sector { DWORD lba; BYTE data[512]; struct Sector *next; };
static struct Sector *disk[BUCKETS];
static int fail_write;
DSTATUS disk_initialize(BYTE p) { return p ? STA_NOINIT : 0; }
DSTATUS disk_status(BYTE p) { return disk_initialize(p); }
static struct Sector *sector(DWORD lba, int create) {
 unsigned h=lba % BUCKETS; struct Sector *s=disk[h];
 for(;s;s=s->next) if(s->lba==lba) return s;
 if(!create) return NULL;
 s=calloc(1,sizeof(*s)); assert(s); s->lba=lba; s->next=disk[h]; disk[h]=s; return s;
}
DRESULT disk_read(BYTE p,BYTE *b,DWORD lba,UINT n) {
 if(p || lba>=SECTORS || !n || n>SECTORS-lba) return RES_PARERR;
 for(UINT i=0;i<n;i++) { struct Sector*s=sector(lba+i,0); if(s) memcpy(b+i*512,s->data,512); else memset(b+i*512,0,512); } return RES_OK;
}
DRESULT disk_write(BYTE p,const BYTE*b,DWORD lba,UINT n) {
 if(fail_write) return RES_ERROR;
 if(p || lba>=SECTORS || !n || n>SECTORS-lba) return RES_PARERR;
 for(UINT i=0;i<n;i++) memcpy(sector(lba+i,1)->data,b+i*512,512); return RES_OK;
}
DRESULT disk_ioctl(BYTE p,BYTE cmd,void*b) {
 if(p) return RES_PARERR;
 switch(cmd) { case CTRL_SYNC:return fail_write?RES_ERROR:RES_OK; case GET_SECTOR_COUNT:*(DWORD*)b=SECTORS;return RES_OK;case GET_SECTOR_SIZE:*(WORD*)b=512;return RES_OK;case GET_BLOCK_SIZE:*(DWORD*)b=1;return RES_OK;default:return RES_PARERR; }
}
DWORD get_fattime(void) { return (DWORD)(2026-1980)<<25 | 1<<21 | 1<<16; }
static void clear_disk(void) { for(unsigned i=0;i<BUCKETS;i++){struct Sector*s=disk[i];while(s){struct Sector*n=s->next;free(s);s=n;}disk[i]=NULL;} }
#define OK(expr) do{FRESULT r=(expr);if(r!=FR_OK){fprintf(stderr,"line %d: %s -> %d\n",__LINE__,#expr,r);exit(1);}}while(0)
static void test(BYTE format,BYTE expected) {
 FATFS fs; FIL f; FILINFO info; BYTE work[4096],data[49192],out[49192]; UINT n;
 clear_disk(); memset(&fs,0,sizeof fs);
 for(unsigned i=0;i<sizeof data;i++) data[i]=(BYTE)(i*37+11);
 /* Test mock LBA size at 48 GiB separately from filesystem placement. */
 assert(disk_write(0,data,100663296,1)==RES_OK);assert(disk_read(0,out,100663296,1)==RES_OK);assert(!memcmp(data,out,512));
 OK(f_mkfs("0:",format,0,work,sizeof work)); OK(f_mount(&fs,"0:",1)); assert(fs.fs_type==expected);
 OK(f_mkdir("0:/tracks"));OK(f_mkdir("0:/tracks/custom"));
 const char *tmp="0:/tracks/custom/Custom_001.tmp",*bin="0:/tracks/custom/Custom_001.bin";
 OK(f_open(&f,tmp,FA_CREATE_NEW|FA_WRITE)); OK(f_write(&f,data,sizeof data,&n));assert(n==sizeof data);OK(f_sync(&f));OK(f_close(&f));
 OK(f_open(&f,tmp,FA_READ));OK(f_read(&f,out,sizeof out,&n));assert(n==sizeof out&&!memcmp(data,out,n));OK(f_close(&f));OK(f_rename(tmp,bin));
 assert(f_open(&f,bin,FA_CREATE_NEW|FA_WRITE)==FR_EXIST);
 OK(f_mount(NULL,"0:",0));memset(&fs,0,sizeof fs);OK(f_mount(&fs,"0:",1));
 OK(f_stat(bin,&info));assert(info.fsize==sizeof data);
 OK(f_open(&f,bin,FA_READ));OK(f_read(&f,out,sizeof out,&n));assert(n==sizeof data&&!memcmp(data,out,n));OK(f_close(&f));
 OK(f_open(&f,"0:/tracks/custom/fail.tmp",FA_CREATE_NEW|FA_WRITE));fail_write=1;FRESULT failed=f_write(&f,data,sizeof data,&n);assert(failed!=FR_OK||n!=sizeof data);fail_write=0; (void)f_close(&f);
 OK(f_unlink(bin));assert(f_stat(bin,&info)==FR_NO_FILE);OK(f_mount(NULL,"0:",0));
 printf("PASS filesystem=%s virtual_sectors=%lu payload=%u create/sync/reopen/rename/remount/read/no-overwrite/io-error/delete\n",expected==FS_EXFAT?"exFAT":"FAT32",(unsigned long)SECTORS,(unsigned)sizeof data);
 clear_disk();
}
int main(void){assert(sizeof(DWORD)==4&&sizeof(QWORD)==8);test(FM_FAT32,FS_FAT32);test(FM_EXFAT,FS_EXFAT);puts("Virtual disk only; no SDIO/card/hardware tested.");return 0;}
