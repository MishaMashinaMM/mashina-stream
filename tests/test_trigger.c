/* SPDX-License-Identifier: GPL-3.0-only */
#include "trigger.h"
#include "midi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {BLOCKS=70000,FAT=1,DATA=601,OUT_RATE=44100};
typedef struct {
    tv_player *p;
    uint32_t rate[TV_LANES],samples[TV_LANES],bytes[TV_LANES],clusters[TV_LANES];
    uint32_t pos[TV_LANES],reads,ticks,frames,fail_after;
    unsigned sounding[TV_LANES],active,stalls,inject;
    uint64_t frac;
} disk;
static void le(uint8_t *p,uint32_t v,unsigned n){while(n--){*p++=(uint8_t)v;v>>=8;}}
static int16_t sample(unsigned lane,uint32_t i){
    return (int16_t)(7000+lane*1900+i%4093u);
}
static void event(disk *d,unsigned e,unsigned gate){
    uint32_t reads=d->reads;
    tv_event(d->p,e,gate);assert(d->reads==reads);
    if(e==MIDI_PANIC){memset(d->sounding,0,sizeof d->sounding);return;}
    if(e>=1&&e<=TV_LANES){d->pos[e-1]=0;d->sounding[e-1]=1;}
    else if(gate&&e>=9&&e<9+TV_LANES)d->sounding[e-9]=0;
}
static void advance(disk *d,uint32_t us){
    if(!d->active)return;
    d->frac+=(uint64_t)us*OUT_RATE;
    uint32_t frames=(uint32_t)(d->frac/1000000u);d->frac%=1000000u;
    while(frames){
        int16_t out[256],scratch[256];int32_t mix[128];
        uint32_t n=frames>128?128:frames,reads=d->reads;
        tv_render(d->p,out,scratch,mix,n);
        assert(d->reads==reads);
        for(uint32_t i=0;i<n;i++){
            int32_t sum=0;
            for(unsigned j=0;j<TV_LANES;j++)if(d->sounding[j]){
                uint32_t ix=d->pos[j]++/(OUT_RATE/d->rate[j]);
                sum+=sample(j,ix);
                if(d->pos[j]==d->samples[j]*(OUT_RATE/d->rate[j]))d->sounding[j]=0;
            }
            assert(out[2*i]==sum/(int32_t)d->p->count&&out[2*i+1]==out[2*i]);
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
    if(d->active&&d->inject&&lba>DATA&&(lba-DATA-1u)%TV_LANES==d->inject-1u){unsigned e=d->inject;d->inject=0;advance(d,460);event(d,e,1);us-=460;}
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
                unsigned lane=(c-3)%TV_LANES;
                uint32_t i=(c-3)/TV_LANES;
                if(i<d->clusters[lane])n=i+1==d->clusters[lane]?0x0fffffff:c+TV_LANES;
            }
            le(out+4*j,n,4);
        }
        return 0;
    }
    if(lba==DATA){
        for(unsigned i=0;i<TV_LANES;i++){
            uint8_t *e=out+32*i;
            memcpy(e,"TRACKA  WAV",11);e[5]=(uint8_t)('A'+i);e[11]=32;
            le(e+26,3+i,2);le(e+28,d->bytes[i],4);
        }
        return 0;
    }
    if(lba>DATA){
        uint32_t c=lba-DATA+2;
        unsigned lane=(c-3)%TV_LANES;
        uint32_t i=(c-3)/TV_LANES;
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
static void until(disk *d,uint32_t end){
    while(d->frames<end){
        int n=tv_service(d->p);assert(n>=0);
        if(!n)advance(d,500);
    }
}
static void scenario(unsigned rate,unsigned mixed){
    disk d={0};tv_player p={0};d.p=&p;d.stalls=rate!=44100;
    mf_volume v[TV_LANES];mf_entry e;mf_dir dir;
    static uint8_t ring[TV_LANES][TV_RING],attack[TV_LANES][TV_ATTACK];
    for(unsigned i=0;i<TV_LANES;i++){
        d.rate[i]=mixed?(i%3==0?11025:i%3==1?22050:44100):rate;
        d.samples[i]=d.rate[i]*(i%3==0?1:i%3==1?3:6);
        if(mixed&&i==5)d.samples[i]=101; /* entire file fits in cache */
        d.bytes[i]=44+2*d.samples[i];d.clusters[i]=(d.bytes[i]+511)/512;
    }
    assert(!mf_mount(&v[0],read_sector,ticks,&d,BLOCKS));mf_root(&v[0],&dir);
    for(unsigned i=0;i<TV_LANES;i++){
        assert(mf_next_wav(&dir,&e)==1);if(i)v[i]=v[0];
        assert(!tv_prepare(&p,i,&v[i],&e,ring[i],attack[i]));
    }
    assert(p.count==6&&p.mask==TV_MASK);
    d.active=1;
    for(unsigned i=1;i<=6;i++)event(&d,i,0);
    /* Attacks must play without any foreground service. */
    advance(&d,15000);
    until(&d,OUT_RATE/4);
    event(&d,9,0); /* one shot ignores note off */
    event(&d,10,1); /* gate stops immediately */
    event(&d,2,1);
    /* Retrigger during an old body sector read, not just between reads. */
    d.inject=3;
    until(&d,OUT_RATE/2);
    assert(!d.inject);
    event(&d,1,0);
    event(&d,5,1);event(&d,13,1);
    for(unsigned j=0;j<12;j++){
        event(&d,4,0);
        until(&d,d.frames+OUT_RATE/100);
    }
    until(&d,OUT_RATE*7u);
    for(unsigned i=0;i<TV_LANES;i++)assert(!p.voice[i].active&&p.voice[i].underruns==0);
    event(&d,1,0);event(&d,MIDI_PANIC,0);advance(&d,1000);
    event(&d,3,0);d.fail_after=d.reads+1;
    assert(tv_service(&p)<0);tv_stop(&p);
    /* A stalled foreground must not stop cached attack playback. Once
       exhausted, count missing frames and resume at exact first body sample. */
    d.fail_after=0;d.active=0;tv_event(&p,1,0);
    int16_t out[256],scratch[256];int32_t mix[128];
    uint32_t prefix=p.voice[0].attack_frames;
    while(prefix){uint32_t n=prefix>128?128:prefix;tv_render(&p,out,scratch,mix,n);prefix-=n;}
    tv_render(&p,out,scratch,mix,128);
    assert(p.voice[0].underruns==128&&out[0]==0&&out[255]==0);
    assert(tv_service(&p)>0);
    tv_render(&p,out,scratch,mix,1);
    assert(out[0]==sample(0,TV_ATTACK/2)/(int32_t)p.count&&out[1]==out[0]);
    tv_stop(&p);
}
static void parser(void){
    stream_midi m={0};
    assert(!midi_byte(&m,0x90)&&!midi_byte(&m,36)&&!midi_byte(&m,0xf8)&&midi_byte(&m,127)==1);
    assert(!midi_byte(&m,41)&&midi_byte(&m,1)==6);
    assert(!midi_byte(&m,38)&&midi_byte(&m,0)==11);
    assert(!midi_byte(&m,0x80)&&!midi_byte(&m,37)&&midi_byte(&m,90)==10);
    assert(!midi_byte(&m,0x91)&&!midi_byte(&m,36)&&!midi_byte(&m,100));
    assert(!midi_byte(&m,0xc0)&&!midi_byte(&m,36)&&!midi_byte(&m,37));
    assert(!midi_byte(&m,0xf0)&&!midi_byte(&m,36)&&!midi_byte(&m,0xf7)&&!midi_byte(&m,1));
    assert(!midi_byte(&m,0xb0)&&!midi_byte(&m,123)&&midi_byte(&m,0)==MIDI_PANIC);
}
int main(void){
    parser();scenario(44100,0);scenario(22050,0);scenario(22050,1);
    puts("MASHINA STREAM MIDI-triggered attack, retrigger, gate, EOF and USB failure tests PASS");
}
