/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef STREAM_TRIGGER_H
#define STREAM_TRIGGER_H
#include "player.h"
#define TV_LANES 6u
#define TV_MASK ((1u<<TV_LANES)-1u)
#define TV_ATTACK 4096u
#define TV_RING 8192u
#define TV_RATE 44100u
typedef struct {
    mp_player body;
    mf_file start_file;
    ms_stream initial;
    const uint8_t *attack;
    uint32_t attack_bytes,attack_frames,shift,start_offset;
    /* Audio IRQ owns active/generation/attack_pos/counters; foreground owns
       body_epoch and file/ring producer. Generation mismatch makes old body
       inaccessible even if a new note interrupts an in-flight USB read. */
    volatile uint32_t generation,body_epoch,active,attack_pos;
    volatile uint32_t underruns,min_buffered,triggers;
} tv_voice;
typedef struct {tv_voice voice[TV_LANES];unsigned mask,next,count;} tv_player;
/* Gate closed for setup/stop. No file operations in note/render. */
int tv_prepare(tv_player *p,unsigned slot,mf_volume *v,const mf_entry *e,
               uint8_t *ring,uint8_t *attack);
void tv_stop(tv_player *p);
void tv_event(tv_player *p,unsigned event,unsigned gate);
int tv_service(tv_player *p); /* foreground: at most one file sector, -1 error */
int tv_headroom(const tv_player *p);
void tv_render(tv_player *p,int16_t *out,int16_t *scratch,int32_t *mix,uint32_t frames);
#endif
