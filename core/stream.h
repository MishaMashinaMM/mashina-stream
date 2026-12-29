/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MASHINA_STREAM_H
#define MASHINA_STREAM_H
#include <stdint.h>
#include <stddef.h>
typedef int (*ms_read_fn)(void *ctx, uint8_t *dst, uint32_t bytes);
typedef struct {
    ms_read_fn read;
    void *ctx;
    uint8_t *buffer;
    uint32_t capacity, total_bytes, source_rate, output_rate;
    /* Single-core SPSC: foreground publishes produced, audio ISR consumed.
       Naturally aligned 32-bit loads/stores must be atomic on the target. */
    volatile uint32_t produced, consumed;
    uint32_t phase, rendered_frames;
    uint32_t underruns, read_errors, short_reads, refills, min_buffered;
    int16_t current_sample;
    volatile uint8_t running, eof, io_failed;
    uint8_t have_sample;
} ms_stream;
/* Power-of-two buffer >=4 bytes. Source rate <= output rate.
   Init/reset/start/stop require the audio IRQ quiesced; refill may be
   interrupted by render. Do not run these on different CPU cores. */
int ms_init(ms_stream *s, uint8_t *buffer, uint32_t capacity,
            uint32_t input_rate, uint32_t output_rate, uint32_t data_bytes,
            ms_read_fn read, void *ctx);
void ms_stop(ms_stream *s);
void ms_start(ms_stream *s);
uint32_t ms_buffered(const ms_stream *s);
uint32_t ms_refill(ms_stream *s, uint32_t max_bytes);
void ms_render(ms_stream *s, int16_t *stereo, uint32_t frames);
#endif
