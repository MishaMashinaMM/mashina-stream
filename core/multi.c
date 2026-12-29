/* SPDX-License-Identifier: GPL-3.0-only */
#include "multi.h"
#define MD_MAX_RING 32768u
unsigned md_prepare(md_player *d,mf_volume vol[MD_LANES],const mf_entry entry[MD_LANES],
                    unsigned mask,uint8_t *ring[MD_LANES],uint32_t ring_bytes,uint32_t output_rate){
    md_stop(d);
    d->mask=0;d->next=0;
    if(!(mask&MD_A)||(mask&~MD_MASK)||ring_bytes>MD_MAX_RING)return 1;
    for(unsigned i=0;i<MD_LANES;i++){
        if(!(mask&(1u<<i)))continue;
        if(mp_prepare(&d->lane[i],&vol[i],&entry[i],ring[i],ring_bytes,output_rate))return i+1;
    }
    d->mask=mask;
    return 0;
}
void md_start(md_player *d){
    for(unsigned i=0;i<MD_LANES;i++)if(d->mask&(1u<<i))ms_start(&d->lane[i].stream);
}
void md_stop(md_player *d){
    for(unsigned i=0;i<MD_LANES;i++)ms_stop(&d->lane[i].stream);
}
int md_prefilled(const md_player *d){
    if(!d->mask)return 0;
    for(unsigned i=0;i<MD_LANES;i++){
        const ms_stream *s=&d->lane[i].stream;
        if((d->mask&(1u<<i))&&(s->io_failed||
            (s->produced!=s->total_bytes&&ms_buffered(s)!=s->capacity)))return 0;
    }
    return 1;
}
int md_finished(const md_player *d){
    if(!d->mask)return 0;
    for(unsigned i=0;i<MD_LANES;i++)if((d->mask&(1u<<i))&&!d->lane[i].stream.eof)return 0;
    return 1;
}
int md_failed(const md_player *d){
    for(unsigned i=0;i<MD_LANES;i++)if((d->mask&(1u<<i))&&d->lane[i].stream.io_failed)return 1;
    return 0;
}
int md_ui_headroom(const md_player *d){
    for(unsigned i=0;i<MD_LANES;i++){
        const ms_stream *s=&d->lane[i].stream;
        if((d->mask&(1u<<i))&&s->produced!=s->total_bytes&&ms_buffered(s)<s->capacity/2u)return 0;
    }
    return 1;
}
uint32_t md_service(md_player *d,int prefill){
    unsigned pick=MD_LANES;
    uint32_t best=0,rate=0;
    for(unsigned j=0;j<MD_LANES;j++){
        unsigned i=(d->next+j)%MD_LANES;
        ms_stream *s=&d->lane[i].stream;
        if(!(d->mask&(1u<<i))||s->io_failed||s->produced==s->total_bytes)continue;
        uint32_t fill=ms_buffered(s),free=s->capacity-fill;
        uint32_t needed=prefill?2u:(s->capacity<512u?s->capacity:512u);
        if(free<needed)continue;
        /* Fill/rate is time to exhaustion (common factor 2 bytes/sample).
         * WAV rates <=44100, ring <=32768, so products fit uint32_t. */
        if(pick==MD_LANES||fill*rate<best*s->source_rate){
            pick=i;best=fill;rate=s->source_rate;
        }
    }
    if(pick==MD_LANES)return 0;
    d->next=(pick+1u)%MD_LANES;
    return mp_service(&d->lane[pick]);
}
static int16_t average(int32_t sum,unsigned n){
    if(n==3)return (int16_t)(sum/3);
    if(n==2)return (int16_t)(sum/2);
    return (int16_t)sum;
}
void md_render(md_player *d,int16_t *stereo,int16_t *scratch,int32_t *mix,uint32_t frames){
    if(!d||!(d->mask&MD_A)){ms_render(0,stereo,frames);return;}
    if(d->mask==MD_A){ms_render(&d->lane[0].stream,stereo,frames);return;}
    unsigned count[2]={0,0};
    for(uint32_t j=0;j<2u*frames;j++)mix[j]=0;
    for(unsigned i=0;i<MD_LANES;i++){
        if(!(d->mask&(1u<<i)))continue;
        unsigned side=i&1u;
        count[side]++;
        ms_render(&d->lane[i].stream,scratch,frames);
        for(uint32_t j=0;j<frames;j++)mix[2u*j+side]+=scratch[2u*j];
    }
    for(uint32_t j=0;j<frames;j++){
        stereo[2u*j]=average(mix[2u*j],count[0]);
        stereo[2u*j+1u]=average(mix[2u*j+1u],count[1]);
    }
}
