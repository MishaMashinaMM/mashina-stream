# MASHINA STREAM — Development checkpoint

## Stage
v0.1 FWSC target/package and native CI passed at 90c998c. First physical FM1 USB streaming test passed: two PCM16 mono files at each of 11.025, 22.05 and 44.1 kHz (six total). User heard no dropouts; display showed zero underrun frames and zero DMA late, maximum USB read ~920 us. Duration, exact stick, and minimum buffer not reported. SELECT volume control behaved incorrectly (remained near 90–100%, direction inconsistent). v0.2 fixes the encoder sampling/direction in source; hardware regression still required.

## Current architecture
- `core/`: independent SPSC ring, PCM16 mono WAV parser, FAT32 cached forward reader and player. `mp_prepare` parses separately from incremental prefill, `mp_service` reads up to one file sector per call. Source rates 11025/22050/44100, nominal DAC output 44100 (physical ~44118).
- `firmware/main.c`: single-core XIP target, 16 KiB ring, 128-frame ALNK0 DMA halves, audio ISR is RAM-consumer only; foreground USB MSC and display; v0.2 1 kHz lower-priority TIMER5 owns the panel scan (three columns), nothing USB/audio in that ISR. Gate closes before file state mutation; no IRQ locks around I/O. STOP mutes then cancels a stalled transfer after 100 ms grace, requiring normal USB remount if aborted.
- Read-only MSC from LOADER/PHREAK: one 512-byte READ10 at a time, bounded polling, SCSI allowlist. No flash writer, USB device stack, BLE, synth/sequencer or sample-bank code. Source attribution in `firmware/UPSTREAM.md`.
- SELECT uses established FM1 quadrature direction, detent-rest recovery and clamped 5% steps; volume-only screen row refresh during knob motion. First player: PLAY mount/play/stop, OCT-/+ browse while stopped, both OCT keys together toggle loop, SELECT adjusts volume. Both OCT held at boot enters UBOOT; failed early boot/fatal fault also returns to UBOOT. Host mode starts only on explicit PLAY after connecting USB storage. FAT32 root, 8.3 aliases. Loop reopens/prefills (not gapless).
- Display shows underrun frames, DMA late indications, max physical sector-read ticks converted to us, min live buffer before final refill, source rate. UI refresh only with >= half-buffer headroom or all data buffered.
- `firmware/app.ld`: XIP 0x02000120, image capped 128 KiB; standard 96 KiB RAM at 0x01C08000, standard separated stacks/guards and retained mailbox/vector bounds. No app persistence. `tools/check_target.py` rejects unexpected ELF allocations/load ranges, mismatched raw image. Workflow exports link evidence plus a gated app-only FWSC when all checks pass; no raw image or OTA updater.

## Verified locally
- Native optimized and ASan/UBSan: ring preemption, exact resampling, 10-minute synthetic source, fragmented FAT WAV, cache reuse, errors, cyclic FAT links.
- C syntax check of target C sources (host compiler; no assembly/link or actual device test). `make -n target` checked. The required pi32v2 compiler is available to CI via pinned setup action, not installed locally.

- Locally built pinned LOADER standard-test from fetched sources; synthetic SDK/app package passed both modeled installs, 256-sector full-byte verification, backup/source refusal and corrupt package rejection. Real SDK/app package passed CI at 90c998c. Encoder regression covers direction, bounce, reversal, missed state, rest recovery and volume endpoints. Target C syntax check passed.

## Package gate
- `tools/fm1pkg_make.py`: established MATRIX/Felucca layout, one flash.bin member, no embedded OTA or resources. XIP bytes and encrypted app padding verified. SDK three file SHA-256 hashes pinned.
- `tools/package_stream.py`: pinned LOADER (a62e64c9) standard planner/writer, both 1 MiB chip-geometry gates, exact before/after 1 MiB comparisons; 143 app sectors (0x4000–0x92fff), zero resource/reset sectors. Wrong backup and changed source must fail before erase. Only promote candidate after all gates. See docs/FIRST-TEST.md.

## Next checkpoint
1. Confirm v0.2 target/FWSC CI and test SELECT from 0 to 100% in both directions, stopped and playing. Confirm zero underruns/DMA late while changing volume.
2. Extended baseline: long WAVs, STOP, loop, unplug/replug; compare USB sticks and min live buffer. One successful setup is not a universal throughput guarantee.
3. Next research milestone: two independent simultaneous streams with shared storage transport, separate rings and scheduling; measure rather than assume polyphony. Later triggered samples, attack cache and pitch control.

## Safety
No changes to other repositories, no flash writes from STREAM, no diagnostic-only workflows. No hardware success claim or release until confirmed.
