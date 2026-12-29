/* SPDX-License-Identifier: GPL-3.0-only */
#include "player.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {BLOCKS=70000,FAT=1,DATA=601,FILE_SIZE=2100,PCM_OFF=64};
typedef struct {
    uint8_t wav[FILE_SIZE],dir[512],table[512];
    uint32_t ticks,reads,fail_lba;
} disk;
static void le(uint8_t *p,uint32_t v,unsigned n){while(n--){*p++=(uint8_t)v;v>>=8;}}
static const uint32_t chain[]={3,8,4,120,7};
static int read_sector(void *ctx,uint32_t lba,uint8_t *out){
    disk *d=ctx;d->reads++;d->ticks+=120;
    if(lba==d->fail_lba)return -1;
    memset(out,0,512);
    if(lba==0){
        le(out+11,512,2);out[13]=1;le(out+14,1,2);out[16]=1;
        le(out+32,BLOCKS,4);le(out+36,600,4);le(out+44,2,4);
        out[510]=0x55;out[511]=0xaa;return 0;
    }
    if(lba==FAT){memcpy(out,d->table,512);return 0;}
    if(lba==DATA){memcpy(out,d->dir,512);return 0;}
    for(unsigned i=0;i<5;i++){
        if(lba==DATA+chain[i]-2){
            uint32_t n=FILE_SIZE-i*512u;if(n>512)n=512;
            memcpy(out,d->wav+i*512u,n);return 0;
        }
    }
    return -1;
}
static uint32_t ticks(void *ctx){return ((disk *)ctx)->ticks;}
static int16_t sample(uint32_t i){return (int16_t)(i*91u+123u);}
static void init_disk(disk *d){
    memset(d,0,sizeof *d);d->fail_lba=UINT32_MAX;d->ticks=UINT32_MAX-100;
    memcpy(d->dir,"SAMPLE  WAV",11);d->dir[11]=32;le(d->dir+26,3,2);le(d->dir+28,FILE_SIZE,4);
    le(d->table+2*4,0x0fffffff,4);
    for(unsigned i=0;i<5;i++)le(d->table+chain[i]*4,i==4?0x0fffffff:chain[i+1],4);
    memcpy(d->wav,"RIFF",4);le(d->wav+4,FILE_SIZE-8,4);
    memcpy(d->wav+8,"WAVEfmt ",8);le(d->wav+16,16,4);
    le(d->wav+20,1,2);le(d->wav+22,1,2);le(d->wav+24,22050,4);
    le(d->wav+28,44100,4);le(d->wav+32,2,2);le(d->wav+34,16,2);
    memcpy(d->wav+36,"JUNK",4);le(d->wav+40,12,4);
    memcpy(d->wav+56,"data",4);le(d->wav+60,FILE_SIZE-PCM_OFF,4);
    for(uint32_t i=0;i<(FILE_SIZE-PCM_OFF)/2;i++)le(d->wav+PCM_OFF+2*i,(uint16_t)sample(i),2);
}
static void test_player(void){
    disk d;init_disk(&d);mf_volume v;mf_dir dir;mf_entry e;
    uint8_t ring[256];mp_player p={0};
    assert(!mf_mount(&v,read_sector,ticks,&d,BLOCKS));mf_root(&v,&dir);
    assert(mf_next_wav(&dir,&e)==1&&!strcmp(e.name,"SAMPLE.WAV"));
    assert(!mf_next_wav(&dir,&(mf_entry){0}));
    assert(!mp_open(&p,&v,&e,ring,sizeof ring,44100));ms_start(&p.stream);
    for(uint32_t i=0;i<(FILE_SIZE-PCM_OFF);i++){
        int16_t out[2];ms_render(&p.stream,out,1);
        assert(out[0]==sample(i/2)&&out[1]==out[0]);
        if(i%32==31)mp_service(&p);
    }
    assert(p.stream.eof&&!p.stream.underruns&&p.stream.consumed==FILE_SIZE-PCM_OFF);
    /* Exactly one boot, one directory, five data reads, one FAT read. */
    assert(v.reads==8&&d.reads==8&&v.max_read_ticks==120);
    assert(!mp_open(&p,&v,&e,ring,sizeof ring,44100));ms_start(&p.stream);
    int16_t out[2];ms_render(&p.stream,out,1);assert(out[0]==sample(0));
}
static void test_media_failure(void){
    disk d;init_disk(&d);mf_volume v;mf_dir dir;mf_entry e;
    uint8_t ring[256];mp_player p={0};int16_t out[256];
    assert(!mf_mount(&v,read_sector,ticks,&d,BLOCKS));mf_root(&v,&dir);
    assert(mf_next_wav(&dir,&e)==1);
    assert(!mp_open(&p,&v,&e,ring,sizeof ring,22050));ms_start(&p.stream);
    d.fail_lba=DATA+chain[1]-2;
    for(unsigned i=0;i<5&&p.stream.running;i++){ms_render(&p.stream,out,128);mp_service(&p);}
    assert(p.stream.io_failed&&p.stream.read_errors==1&&!p.stream.running&&!p.stream.eof);
    assert(v.errors==1);
}
static void test_corrupt_chain(void){
    disk d;init_disk(&d);mf_volume v;mf_dir dir;mf_entry e;mf_file f;uint8_t b[2];
    le(d.table+chain[0]*4,chain[0],4);
    assert(!mf_mount(&v,read_sector,ticks,&d,BLOCKS));mf_root(&v,&dir);
    assert(mf_next_wav(&dir,&e)==1&&!mf_open(&v,&f,&e));
    assert(mf_read_at(&f,512,b,2)==-1);
}
int main(void){test_player();test_media_failure();test_corrupt_chain();puts("MASHINA STREAM FAT/WAV player tests PASS");}
