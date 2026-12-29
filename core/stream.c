/* SPDX-License-Identifier: GPL-3.0-only */
#include "stream.h"
#include <string.h>
/* Same CPU, ISR preemption only. No shared read-modify-write counters.
   Compiler barriers prohibit moving data access across publication. */
#define MS_BARRIER() __asm__ volatile("" ::: "memory")
uint32_t ms_buffered(const ms_stream *s){
    uint32_t p=s->produced;
    return p-s->consumed;
}
static int pop(ms_stream *s,int16_t *v){
    uint32_t c=s->consumed,p=s->produced;
    if(p-c<2)return 0;
    MS_BARRIER();
    uint32_t i=c&(s->capacity-1u);
    *v=(int16_t)((uint16_t)s->buffer[i]|(uint16_t)s->buffer[i+1u]<<8);
    MS_BARRIER();
    s->consumed=c+2u;
    uint32_t left=p-(c+2u);
    if(left<s->min_buffered)s->min_buffered=left;
    return 1;
}
int ms_init(ms_stream *s,uint8_t *buffer,uint32_t capacity,
            uint32_t input_rate,uint32_t output_rate,uint32_t data_bytes,
            ms_read_fn read,void *ctx){
    if(!s||!buffer||!read||capacity<4||(capacity&(capacity-1u))||
       !input_rate||input_rate>output_rate||output_rate>192000||
       !data_bytes||(data_bytes&1u))return -1;
    memset(s,0,sizeof *s);
    s->read=read;s->ctx=ctx;s->buffer=buffer;s->capacity=capacity;
    s->total_bytes=data_bytes;s->source_rate=input_rate;s->output_rate=output_rate;
    return 0;
}
void ms_stop(ms_stream *s){s->running=0;}
void ms_start(ms_stream *s){
    if(!s->eof&&!s->io_failed){s->min_buffered=ms_buffered(s);s->running=1;}
}
uint32_t ms_refill(ms_stream *s,uint32_t max_bytes){
    if(!s||!s->read||s->io_failed)return 0;
    uint32_t p=s->produced,c=s->consumed;
    MS_BARRIER();
    uint32_t free_bytes=s->capacity-(p-c),pos=p&(s->capacity-1u);
    uint32_t contiguous=s->capacity-pos,remaining=s->total_bytes-p;
    uint32_t want=max_bytes;
    if(want>free_bytes)want=free_bytes;
    if(want>contiguous)want=contiguous;
    if(want>remaining)want=remaining;
    if(want>0x7ffffffeu)want=0x7ffffffeu;
    want&=~1u;
    if(!want)return 0;
    int n=s->read(s->ctx,s->buffer+pos,want);
    if(n!=(int)want){
        s->read_errors++;
        if(n>=0)s->short_reads++;
        s->io_failed=1;
        return 0;
    }
    MS_BARRIER();
    s->produced=p+want;
    s->refills++;
    return want;
}
void ms_render(ms_stream *s,int16_t *out,uint32_t frames){
    for(uint32_t i=0;i<frames;i++){
        int16_t sample=0;
        if(s&&s->running){
            if(!s->have_sample&&pop(s,&s->current_sample))s->have_sample=1;
            if(s->have_sample){
                sample=s->current_sample;
                s->phase+=s->source_rate;
                if(s->phase>=s->output_rate){
                    s->phase-=s->output_rate;
                    s->have_sample=0;
                    if(s->consumed==s->total_bytes){
                        s->eof=1;s->running=0;
                    }
                }
            }else if(s->io_failed){
                s->running=0;
            }else{
                s->min_buffered=0;
                s->underruns++;
            }
            s->rendered_frames++;
        }
        out[2u*i]=sample;out[2u*i+1u]=sample;
    }
}
