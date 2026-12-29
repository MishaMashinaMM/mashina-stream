# MASHINA STREAM — Development checkpoint

## Stage
v0.1 physical single-stream pass (11.025/22.05/44.1 kHz; max USB read ~920 us); v0.3 dual pass; v0.4 six simultaneous 22.05 and 44.1 kHz physical pass, zero reported dropouts/underruns. v0.5 hardware pass: 1/3/6 s 22.05 and 44.1 kHz samples, MIDI triggering, one shot and gate, no reported dropouts/underruns/perceptible latency. v0.6 pitched polyphony and six independent track switches implemented; native verified, hardware/target CI pending.

## Architecture
- `core/pitch.c`: 6 track assignments with per-track MIDI channel and root, independent polyphonic notes; default all enabled on ch1, root 60. Fixed-point Q16 pitch steps, linear interpolation, classic variable duration; ±24 semitone range; outside rejected/counted. Every matching enabled track responds. Same track/note retrigger; idle voice first, oldest steal only at actual pool exhaustion, counted. 18 × 4 KiB PCM pages (72 KiB); one immutable attack per distinct WAV, remaining pages dynamically assigned as independent 4 KiB streaming rings (12–17 voices depending on unique samples). Separate file cursors, shared read-only FAT/data cache by sample. IRQ consumes PCM only; foreground restores post-attack cursor with generation/epoch handshake; shortest buffered time scheduler, max one sector refill. No arbitrary 6-voice cap; hardware bandwidth and ISR limits unknown. Centered mix averages active voices per block, fixed velocity.
- `core/midi.c`: full-channel pitched note/CC120/123 parser, running status, velocity-zero off, ignores other messages. UART1 PH8 RX DMA from tested MASHINA TRS driver, lower-priority TIMER5 1 kHz feeds 64-event SPSC queue; ALNK0 audio ISR applies events, MIDI loss panic. 128-frame DMA half ~2.9 ms. Prior v0.4/multi and v0.5/trigger engines retained as native regression only.
- `firmware/main.c`: mount with PLAY, first six files selected. Short both OCT while stopped selects next track; hold both 600 ms cycles FILE/ON-OFF/ROOT/CH, OCT-/+ edits field. Disable retains file assignment. PLAY caches/arms enabled tracks, short both OCT while armed toggles ONE SHOT/GATE; PLAY disarms. SELECT volume. Read-only FAT32 root 8.3. Per-track U/M, active colors; global VOICES active/capacity, USB MAX, DMA LATE, ISR us, MIDI LOST, STEAL, PITCH rejection. LCD headroom gating. No USB in either ISR, no flash/filesystem writer. STOP closes gate before state mutation and aborts stalled USB after 100 ms grace; normal remount. Both OCT at boot returns UBOOT; fatal fault UBOOT.
- Unchanged XIP 0x02000120/128 KiB, 96 KiB RAM at 0x01C08000, separated stack/guard/mailbox/vector ranges. Target linker and layout audit enforce ranges and PCM pool. No app persistence.

## Verification
- Optimized and ASan/UBSan host tests pass: all prior ring/FAT/WAV/encoder/continuous/trigger regressions; pitched six-layer 44.1 original and 22.05 octave up, interpolation at octave down/up and fractional semitone pitch, 10 parallel 11.025 kHz notes, shared cache, independent channel/note off, retrigger during sector read, voice steal and out-of-range, media failure. Native simulations exclude physical CPU/USB overhead. Host 32-bit common allocation estimate ~92.4 kB; target linker required.
- v0.5 real target and package audit passed per user; v0.6 CI pending.

## Package gate
Unchanged pinned SDK hashes, MATRIX/Felucca app-only layout, no OTA/resources; independent pinned LOADER a62e64c9 planner/writer simulation across both 1 MiB geometries, full before/after byte compare, only 143 app sectors (0x4000–0x92fff), wrong backup/source refused before erase. No changes to other repos or safety gates.

## Next
Physical test v0.6 per docs/FIRST-TEST.md: all six C4 samples layered at varying pitch, one track ON for chord polyphony, compare U/M/DMA LATE/LOST/STEAL and perceived latency. High pitch raises USB bandwidth, capacity is not guaranteed sustained polyphony. Then sustain looping/crossfades and waveform editor/live MIDI audition.
