/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MASHINA_PLAYER_H
#define MASHINA_PLAYER_H
#include "fat32.h"
#include "wav.h"
#include "stream.h"
typedef struct {
    mf_file file;
    mw_wav wav;
    ms_stream stream;
    uint32_t offset;
} mp_player;
/* Prepare file (renderer must be gated); prefill with mp_service calls. */
int mp_prepare(mp_player *p,mf_volume *v,const mf_entry *e,uint8_t *ring,uint32_t ring_bytes,uint32_t output_rate);
/* Open and prefill (renderer must be gated). No storage in render. */
int mp_open(mp_player *p,mf_volume *v,const mf_entry *e,uint8_t *ring,uint32_t ring_bytes,uint32_t output_rate);
/* Foreground: a bounded <=512-byte read, no IRQ guard. */
uint32_t mp_service(mp_player *p);
#endif
