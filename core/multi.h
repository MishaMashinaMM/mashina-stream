/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MASHINA_MULTI_H
#define MASHINA_MULTI_H
#include "player.h"
#define MD_LANES 6u
#define MD_A 1u
#define MD_B 2u
#define MD_MASK ((1u<<MD_LANES)-1u)
typedef struct {
    mp_player lane[MD_LANES];
    unsigned mask, next;
} md_player;
/* Each selected lane gets its own read-only volume cache and ring. All
 * volumes refer to the same serialized foreground sector transport.
 * Return 0 or failing lane + 1; renderer must be gated throughout. */
unsigned md_prepare(md_player *d,mf_volume vol[MD_LANES],const mf_entry entry[MD_LANES],
                    unsigned mask,uint8_t *ring[MD_LANES],uint32_t ring_bytes,uint32_t output_rate);
void md_start(md_player *d);
void md_stop(md_player *d);
int md_prefilled(const md_player *d);
int md_finished(const md_player *d);
int md_failed(const md_player *d);
int md_ui_headroom(const md_player *d);
/* Foreground: choose the eligible lane with shortest buffered playback time.
 * One sector-limited refill per call, including during prefill. */
uint32_t md_service(md_player *d,int prefill);
/* ISR: A/C/E left, B/D/F right; lone A centered. Scratch and mix
 * each hold 2*frames values (int16_t and int32_t respectively). Never accesses storage. */
void md_render(md_player *d,int16_t *stereo,int16_t *scratch,int32_t *mix,uint32_t frames);
#endif
