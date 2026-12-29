/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef STREAM_MIDI_H
#define STREAM_MIDI_H
#include <stdint.h>
/* Event 1..6 = note on 36..41, 9..14 = off; 127 = all sound off. */
#define MIDI_PANIC 127u
typedef struct {uint8_t status,first,got;} stream_midi;
unsigned midi_byte(stream_midi *p,uint8_t b);
#endif
