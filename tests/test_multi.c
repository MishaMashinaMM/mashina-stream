/* SPDX-License-Identifier: GPL-3.0-only */
#include "multi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {BLOCKS=70000, FAT=1, DATA=601, OUT_RATE=44100, RING=8192};
typedef struct {
    md_player *d;
    uint32_t rate[MD_LANES],samples[MD_LANES],bytes[MD_LANES],clusters[MD_LANES];
    uint32_t reads,ticks,frames,fail_after;
    uint64_t frac;
    unsigned active,mask,stalls,overload;
} disk;
static void le(uint8_t *p,uint32_t v,unsigned n){while(n--){*p++=(uint8_t)v;v>>=8;}}
static int16_t sample(unsigned lane,uint32_t i){
    return (int16_t)((lane&1u? -30000:25000)+(int)(lane*401u+i%991));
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
        int16_t out[256],scratch[256];int32_t mix[256];
        uint32_t n=frames>128?128:frames;
        md_render(d->d,out,scratch,mix,n);
        if(!d->overload)for(uint32_t i=0;i<n;i++){
            int sum[2]={0,0},count[2]={0,0};
            for(unsigned j=0;j<MD_LANES;j++)if(d->mask&(1u<<j)){
                sum[j&1u]+=expected(d,j,d->frames+i);count[j&1u]++;
            }
            int a=sum[0]/count[0],b=count[1]?sum[1]/count[1]:0;
            if(d->mask==MD_A)b=a;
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
    uint32_t us=(++d->reads%173==0&&d->stalls)?18000:d->overload?1300:920;
    if(d->active&&d->fail_after&&d->reads>=d->fail_after)return -1;
    d->ticks+=us;advance(d,us); /* ISR may consume all rings mid-refill */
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
                unsigned lane=(c-3)%MD_LANES;
                uint32_t i=(c-3)/MD_LANES;
                if(i<d->clusters[lane])n=i+1==d->clusters[lane]?0x0fffffff:c+MD_LANES;
            }
            le(out+4*j,n,4);
        }
        return 0;
    }
    if(lba==DATA){
        for(unsigned i=0;i<MD_LANES;i++){
            uint8_t *e=out+32*i;
            memcpy(e,"TRACKA  WAV",11);e[5]=(uint8_t)('A'+i);e[11]=32;
            le(e+26,3+i,2);le(e+28,d->bytes[i],4);
        }
        return 0;
    }
    if(lba>DATA){
        uint32_t c=lba-DATA+2;
        unsigned lane=(c-3)%MD_LANES;
        uint32_t i=(c-3)/MD_LANES;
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
static void run(unsigned mask,const uint32_t rates[MD_LANES],
                const uint32_t lengths[MD_LANES],int stalls,int failure,int overload){
    disk d={0};md_player player={0};d.d=&player;d.mask=mask;d.stalls=stalls;d.overload=overload;
    mf_entry e[MD_LANES];mf_volume v[MD_LANES];mf_dir dir;
    static uint8_t storage[MD_LANES][RING];uint8_t *ring[MD_LANES];
    uint32_t end=0;
    for(unsigned i=0;i<MD_LANES;i++){
        ring[i]=storage[i];d.rate[i]=rates[i];
        d.samples[i]=d.rate[i]*lengths[i];d.bytes[i]=44+2*d.samples[i];
        d.clusters[i]=(d.bytes[i]+511)/512;
        if((mask&(1u<<i))&&lengths[i]*OUT_RATE>end)end=lengths[i]*OUT_RATE;
    }
    assert(!mf_mount(&v[0],read_sector,ticks,&d,BLOCKS));
    mf_root(&v[0],&dir);
    for(unsigned i=0;i<MD_LANES;i++){
        assert(mf_next_wav(&dir,&e[i])==1);
        assert(e[i].name[5]=='A'+(int)i);
        if(i)v[i]=v[0];
    }
    assert(!md_prepare(&player,v,e,mask,ring,RING,OUT_RATE));
    while(!md_prefilled(&player))assert(md_service(&player,1)>0);
    for(unsigned i=0;i<MD_LANES;i++)if(mask&(1u<<i))assert(ms_buffered(&player.lane[i].stream)==RING);
    md_start(&player);d.active=1;
    if(failure)d.fail_after=d.reads+8;
    while(!md_finished(&player)&&!md_failed(&player)){
        if(!md_service(&player,0)&&!md_failed(&player))advance(&d,1000);
        if(overload&&d.frames>=OUT_RATE*2u)break;
        assert(d.frames<end+OUT_RATE);
    }
    if(overload){
        unsigned under=0;
        for(unsigned i=0;i<MD_LANES;i++)under+=player.lane[i].stream.underruns;
        assert(under>0&&!md_failed(&player));
        md_stop(&player);
    }else if(failure){
        assert(md_failed(&player)&&!md_finished(&player));
        md_stop(&player);
        for(unsigned i=0;i<MD_LANES;i++)assert(!player.lane[i].stream.running);
    }else{
        assert(md_finished(&player)&&d.frames>=end);
        for(unsigned i=0;i<MD_LANES;i++)if(mask&(1u<<i)){
            assert(player.lane[i].stream.underruns==0);
            assert(v[i].max_read_ticks>=920);
        }
        int16_t out[2],scratch[2];int32_t mix[2];
        md_render(&player,out,scratch,mix,1);assert(!out[0]&&!out[1]);
    }
}
int main(void){
    const uint32_t full[]={44100,44100,44100,44100,44100,44100};
    const uint32_t half[]={22050,22050,22050,22050,22050,22050};
    const uint32_t mixed[]={44100,11025,22050,44100,11025,22050};
    const uint32_t equal[]={10,10,10,10,10,10},unequal[]={7,3,8,9,4,5};
    run(MD_A|MD_B,full,equal,1,0,0);
    run(MD_A|MD_B,mixed,unequal,1,0,0);
    run(MD_A, mixed,unequal,1,0,0);
    run(MD_MASK,half,equal,1,0,0);
    run(MD_MASK,mixed,unequal,1,0,0);
    run(MD_MASK,full,equal,0,0,0);
    run(MD_MASK,full,equal,0,0,1);
    run(MD_MASK,full,equal,0,1,0);
    run(MD_A|4u|16u,half,equal,1,0,0);
    puts("MASHINA STREAM six-file timing, routing, EOF, overload and failure tests PASS");
}
