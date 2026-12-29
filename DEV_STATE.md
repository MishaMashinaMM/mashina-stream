# MASHINA STREAM — Development checkpoint

## Stage
Standalone FM1 target integration implemented, awaiting its first real pi32v2 cross-build and link audit. No FWSC is published. Native sector-to-audio tests and target C syntax checked.

## Current architecture
- `core/`: independent SPSC ring, PCM16 mono WAV parser, FAT32 cached forward reader and player. `mp_prepare` parses separately from incremental prefill, `mp_service` reads up to one file sector per call. Source rates 11025/22050/44100, nominal DAC output 44100 (physical ~44118).
- `firmware/main.c`: single-core XIP target, 16 KiB ring, 128-frame ALNK0 DMA halves, audio ISR is RAM-consumer only; foreground USB MSC and input/display. Gate closes before file state mutation; no IRQ locks around I/O. STOP mutes then cancels a stalled transfer after 100 ms grace, requiring normal USB remount if aborted.
- Read-only MSC from LOADER/PHREAK: one 512-byte READ10 at a time, bounded polling, SCSI allowlist. No flash writer, USB device stack, BLE, synth/sequencer or sample-bank code. Source attribution in `firmware/UPSTREAM.md`.
- First player: PLAY mount/play/stop, OCT-/+ browse while stopped, both OCT keys together toggle loop, SELECT adjusts volume. Both OCT held at boot enters UBOOT; failed early boot/fatal fault also returns to UBOOT. Host mode starts only on explicit PLAY after connecting USB storage. FAT32 root, 8.3 aliases. Loop reopens/prefills (not gapless).
- Display shows underrun frames, DMA late indications, max physical sector-read ticks converted to us, min live buffer before final refill, source rate. UI refresh only with >= half-buffer headroom or all data buffered.
- `firmware/app.ld`: XIP 0x02000120, image capped 128 KiB; standard 96 KiB RAM at 0x01C08000, standard separated stacks/guards and retained mailbox/vector bounds. No app persistence. `tools/check_target.py` rejects unexpected ELF allocations/load ranges, mismatched raw image. Workflow exports link evidence only, no raw image/FWSC.

## Verified locally
- Native optimized and ASan/UBSan: ring preemption, exact resampling, 10-minute synthetic source, fragmented FAT WAV, cache reuse, errors, cyclic FAT links.
- C syntax check of target C sources (host compiler; no assembly/link or actual device test). `make -n target` checked. The required pi32v2 compiler is available to CI via pinned setup action, not installed locally.

## Next checkpoint
1. Verify STREAM FM1 target link audit CI; inspect actual ELF/map/symbols and startup instructions. Resolve any target compiler or linker incompatibility.
2. Add app-only FWSC packaging using proven MASHINA format and pinned loader planner; validate both stock flash chip paths, payload boundaries, and memory layout. Do not publish an installable artifact until gates pass.
3. Physical playback: long WAVs, monitor underruns, DMA deadlines, max sector time, min buffer; STOP, loop, volume, unplug/replug. Compare USB sticks. No USB throughput claims before hardware test.
4. Then consider multi-sector reads, multiple streams, triggered samples, pitch and attack caching.

## Safety
No changes to other repositories, no flash writes from STREAM, no diagnostic-only workflows. No hardware success claim or release until confirmed.
