# MASHINA STREAM — Development checkpoint

## Stage
v0.1 physical pass: six mono PCM16 WAVs (two each at 11.025/22.05/44.1 kHz); no audible dropouts, zero underrun frames/DMA late; max USB read ~920 us. Exact duration/stick/min buffer not reported. SELECT was unreliable. v0.2 knob correction CI passed 050bf12; user explicitly skipped isolated hardware regression to prioritize dual streaming. v0.3 implements two streams; native verified, target CI and physical dual test pending.

## Current architecture
- `core/`: independent SPSC ring, PCM16 mono WAV parser, FAT32 cached forward reader and player. `mp_prepare` parses separately from incremental prefill, `mp_service` reads up to one file sector per call. Source rates 11025/22050/44100, nominal DAC output 44100 (physical ~44118).
- `firmware/main.c`: single-core XIP target, two 16 KiB rings, 128-frame ALNK0 DMA halves, audio ISR is RAM-consumer only; foreground USB MSC and display; v0.2 1 kHz lower-priority TIMER5 owns the panel scan (three columns), nothing USB/audio in that ISR. Gate closes before file state mutation; no IRQ locks around I/O. STOP mutes then cancels a stalled transfer after 100 ms grace, requiring normal USB remount if aborted.
- Read-only MSC from LOADER/PHREAK: one 512-byte READ10 at a time, bounded polling, SCSI allowlist. No flash writer, USB device stack, BLE, synth/sequencer or sample-bank code. Source attribution in `firmware/UPSTREAM.md`.
- SELECT uses established FM1 quadrature direction, detent-rest recovery and clamped 5% steps; volume-only screen row refresh during knob motion. PLAY mounts/starts/stops both, both OCT selects A/B while stopped (OCT-/+ browse selected lane), while playing both OCT toggles pair looping. B can be OFF; A centered alone, A left/B right in dual mode. Different rates/durations allowed; shorter ends silently, optional pair loop not gapless. Both OCT held at boot enters UBOOT; failed early boot/fatal fault also returns to UBOOT. Host mode starts only on explicit PLAY after connecting USB storage. FAT32 root, 8.3 aliases. Loop reopens/prefills both (not gapless).
- Display per-lane underrun frames and min live buffer before final refill, both rates, shared DMA late and max USB sector-read us. UI refresh only when all live lanes have >= half-buffer headroom or are fully read.
- `firmware/app.ld`: XIP 0x02000120, image capped 128 KiB; standard 96 KiB RAM at 0x01C08000, standard separated stacks/guards and retained mailbox/vector bounds. No app persistence. `tools/check_target.py` rejects unexpected ELF allocations/load ranges, mismatched raw image. Workflow exports link evidence plus a gated app-only FWSC when all checks pass; no raw image or OTA updater.

- `core/dual.c`: two independent file cursors, volume caches and SPSC streams. Serialized foreground scheduler chooses shortest buffered playback time (bytes/rate), rotating ties; one sector-limited refill at a time. Both prefilled before common gate start. No storage in ISR; stereo split only for clear independent listening.

## Verified locally
- Native optimized and ASan/UBSan: ring preemption, exact resampling, 10-minute synthetic source, fragmented FAT WAV, cache reuse, errors, cyclic FAT links.
- C syntax check of target C sources (host compiler; no assembly/link or actual device test). `make -n target` checked. The required pi32v2 compiler is available to CI via pinned setup action, not installed locally.

- Locally built pinned LOADER standard-test from fetched sources; synthetic SDK/app package passed both modeled installs, 256-sector full-byte verification, backup/source refusal and corrupt package rejection. Real SDK/app package passed CI at 90c998c. Encoder regression covers direction, bounce, reversal, missed state, rest recovery and volume endpoints. Target C syntax check passed. Dual test simulates two fragmented, interleaved files on one sector source: 30 s 2×44.1 kHz with 920-us reads and occasional 18-ms stalls rendered during refill; mixed rates/durations, A-only, media failure; exact sample correspondence and no underruns in successful cases.

## Package gate
- `tools/fm1pkg_make.py`: established MATRIX/Felucca layout, one flash.bin member, no embedded OTA or resources. XIP bytes and encrypted app padding verified. SDK three file SHA-256 hashes pinned.
- `tools/package_stream.py`: pinned LOADER (a62e64c9) standard planner/writer, both 1 MiB chip-geometry gates, exact before/after 1 MiB comparisons; 143 app sectors (0x4000–0x92fff), zero resource/reset sectors. Wrong backup and changed source must fail before erase. Only promote candidate after all gates. See docs/FIRST-TEST.md.

## Next checkpoint
1. Confirm v0.3 native and target/FWSC CI. Test two different 44.1 kHz PCM16 mono WAVs on same stick, report A/B underrun/min buffer, DMA late, max USB read, audible behavior; no separate knob test requested.
2. Test mixed rates, unequal duration, STOP, pair loop and media removal using normal playback controls if needed.
3. If stable, test more streams or add independently MIDI-triggered playback with attack/prefill cache and pitch control. Do not assume supported polyphony from single-file read latency.

## Safety
No changes to other repositories, no flash writes from STREAM, no diagnostic-only workflows. No hardware success claim or release until confirmed.
