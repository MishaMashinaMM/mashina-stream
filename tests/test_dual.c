/* SPDX-License-Identifier: GPL-3.0-only */
#include "dual.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {BLOCKS=70000, FAT=1, DATA=601, OUT_RATE=44100, RING=16384};
typedef struct {
    md_player *d;
    uint32_t rate[2],samples[2],bytes[2],clusters[2];
    uint32_t reads,ticks,frames,fail_after;
    uint64_t frac;
    unsigned active,mask,stalls;
} disk;
static void le(uint8_t *p,uint32_t v,unsigned n){while(n--){*p++=(uint8_t)v;v>>=8;}}
static int16_t sample(unsigned lane,uint32_t i){
    return lane?(int16_t)(-3000+(int)(i%997)):(int16_t)(1000+(int)(i%991));
}
static int16_t expected(disk *d,unsigned lane,uint32_t frame){
    uint32_t i=frame/(OUT_RATE/d->rate[lane]);
    return i<d->samples[lane]?sample(lane,i):0;
}
static void advance(disk *d,uint32_t us){
    if(!d->active)return;
    d->frac+=(uint64_t)us*OUT_RATE;
    uint32_t frames=(uint32_t)(d->frac/1000000u);d->frac%=1000000u;
    while(frames){
        int16_t out[256],scratch[256];
        uint32_t n=frames>128?128:frames;
        md_render(d->d,out,scratch,n);
        for(uint32_t i=0;i<n;i++){
            int16_t a=expected(d,0,d->frames+i);
            int16_t b=(d->mask&MD_B)?expected(d,1,d->frames+i):a;
            assert(out[2*i]==a&&out[2*i+1]==b);
        }
        d->frames+=n;frames-=n;
    }
}
static void wav_header(disk *d,unsigned lane,uint8_t *h){
    memset(h,0,44);memcpy(h,"RIFF",4);le(h+4,d->bytes[lane]-8,4);
    memcpy(h+8,"WAVEfmt ",8);le(h+16,16,4);le(h+20,1,2);le(h+22,1,2);
    le(h+24,d->rate[lane],4);le(h+28,d->rate[lane]*2,4);le(h+32,2,2);le(h+34,16,2);
    memcpy(h+36,"data",4);le(h+40,d->samples[lane]*2,4);
}
static int read_sector(void *ctx,uint32_t lba,uint8_t *out){
    disk *d=ctx;
    uint32_t us=(++d->reads%173==0&&d->stalls)?18000:920;
    if(d->active&&d->fail_after&&d->reads>=d->fail_after)return -1;
    d->ticks+=us;advance(d,us); /* ISR may consume both rings mid-refill */
    memset(out,0,512);
    if(lba==0){
        le(out+11,512,2);out[13]=1;le(out+14,1,2);out[16]=1;
        le(out+32,BLOCKS,4);le(out+36,600,4);le(out+44,2,4);
        out[510]=0x55;out[511]=0xaa;return 0;
    }
    if(lba>=FAT&&lba<DATA){
        uint32_t first=(lba-FAT)*128;
        for(unsigned j=0;j<128;j++){
            uint32_t c=first+j,n=0;
            if(c==2)n=0x0fffffff;
            if(c>=3){
                unsigned lane=(c-3)&1u;
                uint32_t i=(c-3)/2;
                if(i<d->clusters[lane])n=i+1==d->clusters[lane]?0x0fffffff:c+2;
            }
            le(out+4*j,n,4);
        }
        return 0;
    }
    if(lba==DATA){
        for(unsigned i=0;i<2;i++){
            uint8_t *e=out+32*i;
            memcpy(e,i?"RIGHT   WAV":"LEFT    WAV",11);e[11]=32;
            le(e+26,3+i,2);le(e+28,d->bytes[i],4);
        }
        return 0;
    }
    if(lba>DATA){
        uint32_t c=lba-DATA+2;
        unsigned lane=(c-3)&1u;
        uint32_t i=(c-3)/2;
        if(i>=d->clusters[lane])return -1;
        uint8_t h[44];wav_header(d,lane,h);
        for(unsigned j=0;j<512;j++){
            uint32_t off=i*512u+j;
            if(off<44)out[j]=h[off];
            else if(off<d->bytes[lane]){
                uint32_t p=off-44;
                uint16_t v=(uint16_t)sample(lane,p/2);
                out[j]=(uint8_t)(v>>(8*(p&1u)));
            }
        }
        return 0;
    }
    return -1;
}
static uint32_t ticks(void *ctx){return ((disk *)ctx)->ticks;}
static void run(unsigned mask,uint32_t r0,uint32_t r1,uint32_t t0,uint32_t t1,int failure){
    disk d={0};md_player pair={0};d.d=&pair;d.mask=mask;d.rate[0]=r0;d.rate[1]=r1;d.stalls=1;
    uint32_t lengths[2]={t0,t1};
    mf_entry e[2];mf_volume v[2];mf_dir dir;
    static uint8_t storage[2][RING];uint8_t *ring[2]={storage[0],storage[1]};
    for(unsigned i=0;i<2;i++){
        d.samples[i]=d.rate[i]*lengths[i];d.bytes[i]=44+2*d.samples[i];
        d.clusters[i]=(d.bytes[i]+511)/512;
    }
    assert(!mf_mount(&v[0],read_sector,ticks,&d,BLOCKS));
    v[1]=v[0];mf_root(&v[0],&dir);
    assert(mf_next_wav(&dir,&e[0])==1&&mf_next_wav(&dir,&e[1])==1);
    assert(!strcmp(e[0].name,"LEFT.WAV")&&!strcmp(e[1].name,"RIGHT.WAV"));
    assert(!md_prepare(&pair,v,e,mask,ring,RING,OUT_RATE));
    while(!md_prefilled(&pair))assert(md_service(&pair,1)>0);
    if(mask&MD_B)assert(v[1].reads>1);
    md_start(&pair);d.active=1;
    if(failure)d.fail_after=d.reads+8;
    uint32_t end=(t0>((mask&MD_B)?t1:0)?t0:((mask&MD_B)?t1:0))*OUT_RATE;
    while(!md_finished(&pair)&&!md_failed(&pair)){
        if(!md_service(&pair,0)&&!md_failed(&pair))advance(&d,1000);
        assert(d.frames<end+OUT_RATE);
    }
    if(failure){
        assert(md_failed(&pair)&&!md_finished(&pair));
        md_stop(&pair);assert(!pair.lane[0].stream.running&&!pair.lane[1].stream.running);
    }else{
        assert(md_finished(&pair)&&d.frames>=end);
        assert(pair.lane[0].stream.underruns==0);
        if(mask&MD_B)assert(pair.lane[1].stream.underruns==0);
        assert(v[0].max_read_ticks>=920);
        /* One lane can finish early and remain silent while the other plays. */
        int16_t out[2],scratch[2];md_render(&pair,out,scratch,1);assert(!out[0]&&!out[1]);
    }
}
int main(void){
    run(MD_A|MD_B,44100,44100,30,30,0);
    run(MD_A|MD_B,44100,11025,7,3,0);
    run(MD_A|MD_B,22050,44100,3,7,0);
    run(MD_A,22050,44100,3,7,0);
    run(MD_A|MD_B,44100,44100,5,5,1);
    puts("MASHINA STREAM dual-file timing, routing, EOF and failure tests PASS");
}
