# MASHINA STREAM — Development checkpoint

## Stage
v0.1/0.3/0.4 physical continuous streaming passed, six streams at 22.05/44.1 kHz. v0.5 TRS one-shot/gate passed no perceptible latency or underruns. v0.6 pitched physical ~3 clean 44.1 kHz / ~6 clean 22.05 kHz voices; v0.6.1 adaptive streaming physical ~7 at 44.1 / ~14 at 22.05 kHz. v0.6.2 native + gated target passed, explicit 11.025/mixed rates. v0.7 adds MULTI instruments, nested FAT directories and two knob pages; target and physical pending.

## Architecture
- `core/pitch.c/.h`: six independent SINGLE (±24 semitone Q16 classic interpolation) or MULTI (exact three-digit MIDI suffix, original speed; missing notes silent). Notes 0–127, one WAV per note per instrument; duplicate/invalid numbered WAV rejected on arm. Same assignment shares source metadata/attack. Compact 24-byte records allocated in existing 72 KiB pool; singles retain 4 KiB attack pages, multi metadata and rate-weighted attacks reserve at least 32 KiB for streaming. Body reads sector-aligned, partial-prefix overlap handled with file offsets. If less than ~6 ms of attack is cached, wait for foreground prefill before playback, counted as WAIT. 17 descriptors for multi, existing 12–17 for single-only; same-note retrigger, oldest replacement only at exhaustion. Independent FAT caches, adaptive 512-byte block quota max 8 KiB/voice; generation/epoch guards reclaim. No USB in ISR.
- `core/fat32.c`: read-only FAT32 bounded subdirectory iteration, short names and checksum/order-validated ASCII LFN up to 22 chars; fallback alias. STREAMER contains single WAVs; STREAMER/INSTRUMENTS contains folders with numbered WAVs. Root singles fallback when STREAMER absent. No writes.
- `firmware/main.c`: PLAY mount/arm/stop; pure instrument stick autoassigns first folders. ASSIGN (OCT-) K1 track/K2 source/K3 S/M/K4 channel; EDIT (OCT+) K1 track/K2 ON/OFF/K3 single root/K4 global gate. Both OCT toggle gate; SELECT volume. Mode change selects first available source. K controls scanned while stopped, unchanged minimal armed scan. Status rate/notes/U/M, USB/R/S/DMA/ISR, LOST/STEAL/MISS/WAIT. Existing UART1 PH8 DMA + TIMER5 SPSC MIDI, ALNK0 render, read-only MSC allowlist and STOP grace/remount.
- XIP 128 KiB, RAM 96 KiB, same stack/guard/mailbox and package gates. No persistence or flash/file writes.

## Verification
Optimized and ASan/UBSan host suite passes (local LeakSanitizer disabled due ptrace): all continuous/trigger/player/pitch/encoder regressions, same-file 11.025 kHz 17 voices simulated 920 us reads (no underrun), six mixed source rates, nested FAT/LFN, unordered numbered mapping, duplicate rejection, missing note, shared bank, exact 11.025 kHz samples, retrigger/panic, six 60-note banks (360 notes, 40,560 B metadata/attacks, 64 streaming sectors, six prefill starts, no simulated underruns), six full 128-note maps (768 short WAVs), mixed SINGLE/MULTI and pool accounting. 32-bit freestanding syntax check passes. Simulation does not establish physical CPU/USB timing or latency.

## Package gate
Unchanged pinned SDK hashes, app-only layout, independent pinned LOADER a62e64c9 simulation both 1 MiB geometries, exact full before/after comparison only 143 app sectors (0x4000–0x92fff), wrong backup/source refusal before erase. No changes to other repos/safety gates.

## Next
Gated target build, physical test single and layered MULTI instruments at three rates; compare audible onset and WAIT/U/M/USB/DMA/ISR against SINGLE. Then start/end editor, waveform preview and audition; sustain loop/crossfade after that.
