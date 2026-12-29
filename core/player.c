/* SPDX-License-Identifier: GPL-3.0-only */
#include "player.h"
static int read_pcm(void *ctx,uint8_t *dst,uint32_t bytes){
    mp_player *p=ctx;
    if(mf_read_at(&p->file,p->offset,dst,bytes))return -1;
    p->offset+=bytes;
    return (int)bytes;
}
int mp_prepare(mp_player *p,mf_volume *v,const mf_entry *e,uint8_t *ring,uint32_t ring_bytes,uint32_t output_rate){
    if(!p)return -1;
    ms_stop(&p->stream);
    if(mf_open(v,&p->file,e)||mw_parse(mf_read_at,&p->file,e->size,&p->wav))return -1;
    p->offset=p->wav.data_offset;
    if(ms_init(&p->stream,ring,ring_bytes,p->wav.sample_rate,output_rate,p->wav.data_bytes,read_pcm,p))return -1;
    return 0;
}
int mp_open(mp_player *p,mf_volume *v,const mf_entry *e,uint8_t *ring,uint32_t ring_bytes,uint32_t output_rate){
    if(mp_prepare(p,v,e,ring,ring_bytes,output_rate))return -1;
    while(mp_service(p)){}
    return p->stream.io_failed?-1:0;
}
uint32_t mp_service(mp_player *p){
    ms_stream *s=&p->stream;
    if(s->produced==s->total_bytes)return 0;
    /* Bound each refill to the rest of one logical file sector. This also
       avoids redundant USB reads when the WAV data is not sector-aligned. */
    uint32_t n=512u-(p->offset&511u);
    return ms_refill(s,n);
}
