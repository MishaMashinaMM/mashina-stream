/* SPDX-License-Identifier: GPL-3.0-only */
#include "trigger.h"
#include "midi.h"
#include <string.h>
#define BARRIER() __asm__ volatile("" ::: "memory")
int tv_prepare(tv_player *p,unsigned slot,mf_volume *v,const mf_entry *e,
               uint8_t *ring,uint8_t *attack){
    if(slot>=TV_LANES)return -1;
    tv_voice *a=&p->voice[slot];
    memset(a,0,sizeof *a);
    if(mp_prepare(&a->body,v,e,ring,TV_RING,TV_RATE))return -1;
    mw_wav *w=&a->body.wav;
    a->attack_bytes=w->data_bytes<TV_ATTACK?w->data_bytes:TV_ATTACK;
    a->attack=attack;
    if(mf_read_at(&a->body.file,w->data_offset,attack,a->attack_bytes))return -1;
    a->shift=w->sample_rate==11025?2u:w->sample_rate==22050?1u:0u;
    a->attack_frames=(a->attack_bytes/2u)<<a->shift;
    a->start_offset=w->data_offset+a->attack_bytes;
    a->start_file=a->body.file;
    a->initial=a->body.stream;
    a->initial.total_bytes=w->data_bytes-a->attack_bytes;
    a->initial.running=1;
    a->initial.min_buffered=TV_RING;
    a->min_buffered=TV_RING+TV_ATTACK;
    if(!(p->mask&(1u<<slot)))p->count++;
    p->mask|=1u<<slot;
    return 0;
}
static void stop_voice(tv_voice *a){
    a->active=0;
    /* Also invalidate previous body on cancellation. 0 is reserved. */
    if(++a->generation==0)a->generation=1;
}
void tv_stop(tv_player *p){for(unsigned j=0;j<TV_LANES;j++)stop_voice(&p->voice[j]);}
void tv_event(tv_player *p,unsigned event,unsigned gate){
    if(event==MIDI_PANIC){tv_stop(p);return;}
    unsigned i;
    if(event>=1&&event<=TV_LANES){
        i=event-1;if(!(p->mask&(1u<<i)))return;
        tv_voice *a=&p->voice[i];
        if(++a->generation==0)a->generation=1;
        a->attack_pos=0;a->triggers++;a->active=1;
    }else if(gate&&event>=9&&event<9+TV_LANES){
        i=event-9;if(p->mask&(1u<<i))stop_voice(&p->voice[i]);
    }
}
static uint32_t buffered(const tv_voice *a){
    uint32_t pos=a->attack_pos;
    uint32_t prefix=pos<a->attack_frames?((a->attack_frames-pos)>>a->shift)*2u:0;
    return prefix+(a->body_epoch==a->generation?ms_buffered(&a->body.stream):0);
}
int tv_headroom(const tv_player *p){
    for(unsigned i=0;i<TV_LANES;i++){
        const tv_voice *a=&p->voice[i];
        if(a->active&&a->initial.total_bytes&&
           !(a->body_epoch==a->generation&&a->body.stream.produced==a->initial.total_bytes)&&
           buffered(a)<TV_RING/2u)return 0;
    }
    return 1;
}
int tv_service(tv_player *p){
    unsigned pick=TV_LANES;uint32_t best=0,rate=0;
    for(unsigned j=0;j<TV_LANES;j++){
        unsigned i=(p->next+j)%TV_LANES;
        tv_voice *a=&p->voice[i];
        if(!a->active||!a->initial.total_bytes)continue;
        uint32_t gen=a->generation;
        if(a->body_epoch!=gen){
            /* Invalidate before touching state; IRQ may retrigger during
               reset or refill, but can only consume matching epochs. */
            a->body_epoch=0;BARRIER();
            a->body.file=a->start_file;a->body.offset=a->start_offset;
            a->body.stream=a->initial;
            BARRIER();a->body_epoch=gen;
        }
        if(!a->active||a->generation!=gen)continue;
        ms_stream *s=&a->body.stream;
        if(s->produced==s->total_bytes||TV_RING-ms_buffered(s)<512u)continue;
        uint32_t fill=buffered(a),r=s->source_rate;
        if(pick==TV_LANES||fill*rate<best*r){pick=i;best=fill;rate=r;}
    }
    if(pick==TV_LANES)return 0;
    tv_voice *a=&p->voice[pick];p->next=(pick+1u)%TV_LANES;
    if(!a->active||a->generation!=a->body_epoch)return 0;
    uint32_t n=mp_service(&a->body);
    return a->body.stream.io_failed?-1:(int)n;
}
void tv_render(tv_player *p,int16_t *out,int16_t *scratch,int32_t *mix,uint32_t frames){
    if(!p){ms_render(0,out,frames);return;}
    for(uint32_t j=0;j<frames;j++)mix[j]=0;
    for(unsigned i=0;i<TV_LANES;i++){
        tv_voice *a=&p->voice[i];
        if(!a->active)continue;
        uint32_t j=0,pos=a->attack_pos;
        while(j<frames&&pos<a->attack_frames){
            uint32_t k=(pos>>a->shift)*2u;
            mix[j++]+=(int16_t)((uint16_t)a->attack[k]|(uint16_t)a->attack[k+1u]<<8);
            pos++;
        }
        a->attack_pos=pos;
        if(pos==a->attack_frames){
            if(!a->initial.total_bytes)a->active=0;
            else if(j<frames){
                if(a->body_epoch==a->generation){
                    BARRIER();
                    uint32_t before=a->body.stream.underruns;
                    ms_render(&a->body.stream,scratch,frames-j);
                    a->underruns+=a->body.stream.underruns-before;
                    for(uint32_t k=j;k<frames;k++)mix[k]+=scratch[2u*(k-j)];
                    if(a->body.stream.eof)a->active=0;
                }else a->underruns+=frames-j;
            }
        }
        if(a->active&&a->initial.total_bytes&&
           !(a->body_epoch==a->generation&&a->body.stream.produced==a->initial.total_bytes)){
            uint32_t fill=buffered(a);
            if(fill<a->min_buffered)a->min_buffered=fill;
        }
    }
    unsigned count=p->count?p->count:1;
    for(uint32_t j=0;j<frames;j++){
        int16_t sample=(int16_t)(mix[j]/(int32_t)count);
        out[2u*j]=out[2u*j+1u]=sample;
    }
}
