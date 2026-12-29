/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef STREAM_PITCH_H
#define STREAM_PITCH_H
#include "fat32.h"
#include "wav.h"
#define PV_TRACKS 6u
#define PV_PAGE 4096u
#define PV_PAGES 18u
#define PV_MAX_VOICES (PV_PAGES-1u)
#define PV_ON 1u
#define PV_OFF 2u
#define PV_PANIC 3u
#define PV_EVENT(type,ch,note) (((type)<<11)|((ch)<<7)|(note))
typedef struct {
    mf_file start;
    uint32_t offset,rate,samples,cached;
    const uint8_t *attack;
} pv_sample;
typedef struct {
    unsigned sample,root,channel;
    volatile uint32_t underruns,min_buffered,triggers;
} pv_track;
typedef struct {
    mf_file file;
    uint8_t *ring;
    uint32_t offset;
    volatile uint32_t produced,consumed,epoch,generation,active,pos;
    uint32_t frac,step,age;
    volatile unsigned track,note;
} pv_voice;
typedef struct {
    pv_sample sample[PV_TRACKS];
    pv_track track[PV_TRACKS];
    pv_voice voice[PV_MAX_VOICES];
    unsigned mask,samples,capacity,next;
    uint32_t age;
    volatile uint32_t steals,rejected;
} pv_player;
int pv_prepare(pv_player *p,unsigned track,mf_volume *v,const mf_entry *e,
               uint8_t pages[PV_PAGES][PV_PAGE],unsigned root,unsigned channel);
void pv_arm(pv_player *p,uint8_t pages[PV_PAGES][PV_PAGE]);
void pv_stop(pv_player *p);
void pv_event(pv_player *p,unsigned e,unsigned gate);
int pv_service(pv_player *p);
int pv_headroom(const pv_player *p);
void pv_render(pv_player *p,int16_t *out,int32_t *mix,uint32_t frames);
unsigned pv_active(const pv_player *p);
unsigned pv_track_active(const pv_player *p,unsigned t);
#endif
