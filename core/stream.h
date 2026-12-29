/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MASHINA_STREAM_H
#define MASHINA_STREAM_H
#include <stdint.h>
#include <stddef.h>
/* Interleaved PCM16 mono input; output is signed 16-bit stereo. All storage
 * callbacks are invoked by ms_refill in foreground, NEVER by ms_render. */
typedef int (*ms_read_fn)(void *ctx, uint8_t *dst, uint32_t bytes);
typedef struct {
    ms_read_fn read;
    void *ctx;
    uint8_t *buffer;
    uint32_t capacity, read_pos, write_pos, fill;
    uint32_t remaining_bytes, total_bytes, source_rate, output_rate;
    uint32_t phase_q16, step_q16;
    uint64_t rendered_frames;
    uint32_t underruns, read_errors, short_reads, refills;
    int16_t current_sample, next_sample;
    uint8_t running, have_sample, eof, io_failed;
} ms_stream;
/* Caller owns buffer; capacity must be even, >= 4, and within uint32_t.
 * The read callback returns exactly requested bytes on success, 0 for EOF,
 * or negative for error; partial reads are considered failures.
 * No memory allocation or thread support is assumed. */
int ms_init(ms_stream *s, uint8_t *buffer, uint32_t capacity,
            uint32_t input_rate, uint32_t output_rate, uint32_t data_bytes,
            ms_read_fn read, void *ctx);
void ms_stop(ms_stream *s);
void ms_start(ms_stream *s);
uint32_t ms_refill(ms_stream *s, uint32_t max_bytes);
void ms_render(ms_stream *s, int16_t *stereo, uint32_t frames);
#endif
