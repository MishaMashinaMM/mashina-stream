# MASHINA STREAM — Development checkpoint

## Stage
v0.1 physical pass: six individually played mono PCM16 WAVs (two each at 11.025/22.05/44.1 kHz), no audible dropouts, zero underrun frames/DMA late, max USB read ~920 us. v0.2 SELECT correction passed CI; user skipped isolated hardware test. v0.3 physical dual-stream pass: zero reported underruns/DMA late/dropouts; external A left/B right correct, built-in speaker A only (user accepts). Exact dual test rates/duration/minimum buffers not reported. v0.4 six-stream stress test implemented, physical and target CI verification pending.

## Architecture
- `core/`: SPSC ring, PCM16 mono WAV parser, FAT32 cached forward reader, independent file players. `core/multi.c`: six independent file cursors/cache/ring pairs on a single serialized USB transport. Shortest buffered playback time scheduling, rotating ties, one sector-limited refill per call. All prefilled before common gate. Nominal 44.1 kHz DAC (physical ~44.118); 11.025/22.05/44.1 kHz sources.
- `firmware/main.c`: single-core XIP, six 8 KiB rings (48 KiB total), 128-frame ALNK0 DMA halves, audio ISR RAM-consumer only; foreground MSC/display. Lower-priority 1 kHz TIMER5 owns panel scan. Gate closed before state mutation; no IRQ locks around I/O. STOP mutes then cancels a stalled transfer after 100 ms grace, normal USB remount after abort.
- Read-only MSC from LOADER/PHREAK, one 512-byte READ10, bounded polling, SCSI allowlist. No flash writer, USB device stack, BLE, synth/sequencer or sample-bank code. Attribution in firmware/UPSTREAM.md.
- PLAY mounts/starts/stops selected tracks. First six root WAVs auto-selected, both OCT cycle A–F while stopped, OCT-/+ browse, B–F can be OFF. During playback both OCT toggle group loop (not gapless). SELECT master volume. A/C/E left, B/D/F right with fixed selected-side averaging; A alone centered. Shorter files end silently. External audio is test path. Both OCT held at boot enters UBOOT; fatal fault also returns to UBOOT. Host mode only on explicit PLAY after connecting storage. FAT32 root 8.3 aliases.
- Display per-lane U (underruns), M (minimum live buffered bytes), global USB MAX, DMA LATE and max audio ISR us. During playback only one changed row refreshed at a time with all live lanes at least half full. Full stats visible after STOP.
- `firmware/app.ld`: XIP 0x02000120, image capped 128 KiB; standard 96 KiB RAM at 0x01C08000, separated stacks/guards and retained mailbox/vector bounds. No app persistence. `tools/check_target.py` checks ELF allocations/load ranges/raw image, six buffers minimum. Workflow exports gated app-only FWSC, not raw image.

## Verification
- Native suite: SPSC preemption, exact resampling, long synthetic playback, fragmented FAT WAV, cache reuse/errors/cyclic links, encoder direction/bounce/recovery/volume endpoints.
- Six-lane native fixture: interleaved fragmented files, 6×44.1 kHz at simulated 920 us sector reads; 6×22.05 and mixed rates with 18-ms stalls; two-lane and A-only regressions, skipped lanes, independent EOF, simulated media failure, deliberate 1300-us/read overload with underrun detection. Exact stereo sample comparison where bandwidth sufficient; simulation excludes real target scheduling overhead.
- Pinned LOADER standard tests and real SDK/app packaging previously passed CI. Target compiler only in CI; local host syntax check and build plan are not hardware compilation.

## Package gate
- `tools/fm1pkg_make.py`: established MATRIX/Felucca layout, one flash.bin member, no embedded OTA/resources, encrypted app padding verified, SDK three SHA-256 pins.
- `tools/package_stream.py`: pinned LOADER a62e64c9 planner/writer, both 1 MiB geometries, exact before/after 1 MiB comparison, 143 app sectors (0x4000–0x92fff), zero resource/reset sectors. Wrong backup and changed source must fail before erase. Only promote candidate after all gates.

## Next
1. Confirm v0.4 CI, then physically play 6×22.05 kHz and 6×44.1 kHz (or mixed rates), monitor U/M per slot, DMA late, max USB read and ISR duration. Six full-rate files require 529200 B/s PCM alone; 920-us *max* from single-file test does not prove sustained performance.
2. If stable, consider independent triggering, attack/prefill caching and pitch control. If not, identify USB vs ISR limits before expanding.

## Safety
No changes to other repos, USB/flash writes from STREAM, or diagnostic-only user workflows. No hardware success claim until verified. See docs/FIRST-TEST.md.
