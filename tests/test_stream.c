/* SPDX-License-Identifier: GPL-3.0-only */
#include "stream.h"
#include "wav.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const uint8_t raw[]={0,0,0x10,0,0x20,0,0x30,0,0x40,0,0x50,0};
typedef struct {const uint8_t *p;uint32_t n,pos,fail_after;} mock;
static int read_mock(void *ctx,uint8_t *dst,uint32_t n){
    mock *m=ctx;if(m->fail_after&&m->pos>=m->fail_after)return -1;
    if(n>m->n-m->pos)return 0;
    memcpy(dst,m->p+m->pos,n);m->pos+=n;return (int)n;
}
static int read_at(void *ctx,uint32_t off,uint8_t *dst,uint32_t n){
    mock *m=ctx;if(off>m->n||n>m->n-off)return -1;
    memcpy(dst,m->p+off,n);return 0;
}
static void test_playback(void){
    uint8_t ring[8];int16_t out[24];
    mock m={raw,sizeof raw,0,0};ms_stream s;
    assert(!ms_init(&s,ring,sizeof ring,22050,22050,sizeof raw,read_mock,&m));
    assert(ms_refill(&s,8)==8);ms_start(&s);
    ms_render(&s,out,3);
    assert(out[0]==0&&out[2]==16&&out[4]==32);
    assert(ms_refill(&s,8)==4);
    ms_render(&s,out,3);
    assert(out[0]==48&&out[2]==64&&out[4]==80);
    assert(s.underruns==0);
    ms_render(&s,out,1);assert(s.eof);
}
static void test_delayed_source(void){
    uint8_t ring[8];int16_t out[24];mock m={raw,sizeof raw,0,0};ms_stream s;
    assert(!ms_init(&s,ring,sizeof ring,22050,22050,sizeof raw,read_mock,&m));
    ms_start(&s);ms_render(&s,out,2);assert(s.underruns>0);
    assert(ms_refill(&s,8)==8);ms_render(&s,out,2);
    assert(out[0]==0&&out[2]==16);
}
static void test_failure(void){
    uint8_t ring[8];mock m={raw,sizeof raw,0,8};ms_stream s;
    assert(!ms_init(&s,ring,sizeof ring,11025,44100,sizeof raw,read_mock,&m));
    assert(ms_refill(&s,8)==8);
    int16_t out[16];ms_start(&s);ms_render(&s,out,4);
    assert(ms_refill(&s,8)==0&&s.read_errors==1&&s.io_failed);
}
static void test_wav(void){
    uint8_t wav[56]={0};mock m={wav,sizeof wav,0,0};mw_wav w;
    memcpy(wav,"RIFF",4);wav[4]=48;memcpy(wav+8,"WAVEfmt ",8);
    wav[16]=16;wav[20]=1;wav[22]=1;wav[24]=0x22;wav[25]=0x56;
    wav[28]=0x44;wav[29]=0xac;wav[32]=2;wav[34]=16;
    memcpy(wav+36,"data",4);wav[40]=12;
    assert(!mw_parse(read_at,&m,sizeof wav,&w));
    assert(w.sample_rate==22050&&w.data_offset==44&&w.data_bytes==12);
    wav[22]=2;assert(mw_parse(read_at,&m,sizeof wav,&w));
}
int main(void){test_playback();test_delayed_source();test_failure();test_wav();puts("MASHINA STREAM native tests PASS");return 0;}
