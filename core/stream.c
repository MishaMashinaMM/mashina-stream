/* SPDX-License-Identifier: GPL-3.0-only */
#include "stream.h"
#include <string.h>
static uint32_t ms_used(const ms_stream *s){return s->fill;}
static int pop(ms_stream *s,int16_t *v){
    if(ms_used(s)<2)return 0;
    uint32_t p=s->read_pos;
    uint16_t lo=s->buffer[p],hi=s->buffer[(p+1u)%s->capacity];
    *v=(int16_t)(lo|(hi<<8));
    s->read_pos=(p+2u)%s->capacity;
    s->fill-=2u;
    return 1;
}
int ms_init(ms_stream *s,uint8_t *buffer,uint32_t capacity,
            uint32_t input_rate,uint32_t output_rate,uint32_t data_bytes,
            ms_read_fn read,void *ctx){
    if(!s||!buffer||!read||capacity<4||capacity&1u||!input_rate||!output_rate||data_bytes&1u)return -1;
    uint64_t step=((uint64_t)input_rate<<16)/output_rate;
    if(step==0||step>UINT32_MAX)return -1;
    memset(s,0,sizeof *s);
    s->read=read;s->ctx=ctx;s->buffer=buffer;s->capacity=capacity;
    s->remaining_bytes=s->total_bytes=data_bytes;
    s->source_rate=input_rate;s->output_rate=output_rate;s->step_q16=(uint32_t)step;
    return 0;
}
void ms_stop(ms_stream *s){s->running=0;}
void ms_start(ms_stream *s){s->running=1;}
/* Call only from foreground, with producer/consumer indices synchronized
 * by a short IRQ guard in the eventual hardware adapter. max_bytes bounds
 * each call's requested I/O, but NOT the storage device's transfer latency.
 * Do not invoke while a prior refill is in progress. */
uint32_t ms_refill(ms_stream *s,uint32_t max_bytes){
    if(!s||!s->read||s->io_failed||!max_bytes||!s->remaining_bytes)return 0;
    uint32_t free_bytes=s->capacity-s->fill;
    uint32_t contiguous=s->capacity-s->write_pos;
    uint32_t want=max_bytes;
    if(want>free_bytes)want=free_bytes;
    if(want>contiguous)want=contiguous;
    if(want>s->remaining_bytes)want=s->remaining_bytes;
    want&=~1u;
    if(!want)return 0;
    int n=s->read(s->ctx,s->buffer+s->write_pos,want);
    if(n!=(int)want){
        s->io_failed=1;s->read_errors++;
        if(n>=0)s->short_reads++;
        return 0;
    }
    s->write_pos=(s->write_pos+want)%s->capacity;
    s->fill+=want;
    s->remaining_bytes-=want;
    s->refills++;
    return want;
}
/* Render is strictly RAM-only, bounded and interrupt-safe after the
 * hardware adapter establishes producer/consumer synchronization. */
void ms_render(ms_stream *s,int16_t *out,uint32_t frames){
    for(uint32_t i=0;i<frames;i++){
        int16_t sample=0;
        if(s&&s->running){
            if(!s->have_sample){
                if(pop(s,&s->current_sample))s->have_sample=1;
            }
            if(s->have_sample){
                /* Nearest-neighbor sample rate conversion, deliberately
                 * minimal for the initial throughput experiment. */
                sample=s->current_sample;
                s->phase_q16+=s->step_q16;
                while(s->phase_q16>=65536u){
                    s->phase_q16-=65536u;
                    if(!pop(s,&s->current_sample)){
                        s->have_sample=0;
                        if(s->remaining_bytes==0&&s->fill==0)s->eof=1;
                        else s->underruns++;
                        break;
                    }
                }
            }else if(s->remaining_bytes==0&&s->fill==0)s->eof=1;
            else s->underruns++;
        }
        out[2u*i]=sample;out[2u*i+1u]=sample;
        if(s&&s->running)s->rendered_frames++;
    }
}
