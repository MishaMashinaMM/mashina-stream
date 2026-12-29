# MASHINA STREAM — Development checkpoint

## Stage
Standalone FM1 target linked and audited; both CI jobs passed at commit d7a4802. App-only FWSC packaging and installer audit now added; first packaging CI pending. No physical playback verified.

## Current architecture
- `core/`: independent SPSC ring, PCM16 mono WAV parser, FAT32 cached forward reader and player. `mp_prepare` parses separately from incremental prefill, `mp_service` reads up to one file sector per call. Source rates 11025/22050/44100, nominal DAC output 44100 (physical ~44118).
- `firmware/main.c`: single-core XIP target, 16 KiB ring, 128-frame ALNK0 DMA halves, audio ISR is RAM-consumer only; foreground USB MSC and input/display. Gate closes before file state mutation; no IRQ locks around I/O. STOP mutes then cancels a stalled transfer after 100 ms grace, requiring normal USB remount if aborted.
- Read-only MSC from LOADER/PHREAK: one 512-byte READ10 at a time, bounded polling, SCSI allowlist. No flash writer, USB device stack, BLE, synth/sequencer or sample-bank code. Source attribution in `firmware/UPSTREAM.md`.
- First player: PLAY mount/play/stop, OCT-/+ browse while stopped, both OCT keys together toggle loop, SELECT adjusts volume. Both OCT held at boot enters UBOOT; failed early boot/fatal fault also returns to UBOOT. Host mode starts only on explicit PLAY after connecting USB storage. FAT32 root, 8.3 aliases. Loop reopens/prefills (not gapless).
- Display shows underrun frames, DMA late indications, max physical sector-read ticks converted to us, min live buffer before final refill, source rate. UI refresh only with >= half-buffer headroom or all data buffered.
- `firmware/app.ld`: XIP 0x02000120, image capped 128 KiB; standard 96 KiB RAM at 0x01C08000, standard separated stacks/guards and retained mailbox/vector bounds. No app persistence. `tools/check_target.py` rejects unexpected ELF allocations/load ranges, mismatched raw image. Workflow exports link evidence plus a gated app-only FWSC when all checks pass; no raw image or OTA updater.

## Verified locally
- Native optimized and ASan/UBSan: ring preemption, exact resampling, 10-minute synthetic source, fragmented FAT WAV, cache reuse, errors, cyclic FAT links.
- C syntax check of target C sources (host compiler; no assembly/link or actual device test). `make -n target` checked. The required pi32v2 compiler is available to CI via pinned setup action, not installed locally.

- Locally built pinned LOADER standard-test from fetched sources; synthetic SDK/app package passed both modeled installs, 256-sector full-byte verification, backup/source refusal and corrupt package rejection. Real SDK/app package awaits CI.

## Package gate
- `tools/fm1pkg_make.py`: established MATRIX/Felucca layout, one flash.bin member, no embedded OTA or resources. XIP bytes and encrypted app padding verified. SDK three file SHA-256 hashes pinned.
- `tools/package_stream.py`: pinned LOADER (a62e64c9) standard planner/writer, both 1 MiB chip-geometry gates, exact before/after 1 MiB comparisons; 143 app sectors (0x4000–0x92fff), zero resource/reset sectors. Wrong backup and changed source must fail before erase. Only promote candidate after all gates. See docs/FIRST-TEST.md.

## Next checkpoint
1. Confirm target + FWSC audit CI passes: SDK hashes, single-member package, linked payload equality, full-flash simulations and failure rejection. Package is LOADER-only, not M-UPGRADE/web.
2. Download candidate from the successful Actions run. Test on one known old-chip FM1 with existing backup/dry-run workflow; no physical verification of new flash chip yet.
3. Physical playback: long WAVs, monitor underruns, DMA deadlines, max sector time, min buffer; STOP, loop, volume, unplug/replug. Compare USB sticks. No USB throughput claims before hardware test.
4. Then consider multi-sector reads, multiple streams, triggered samples, pitch and attack caching.

## Safety
No changes to other repositories, no flash writes from STREAM, no diagnostic-only workflows. No hardware success claim or release until confirmed.
