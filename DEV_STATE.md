# MASHINA STREAM — Development checkpoint

## Stage
v0.1 physical pass: individual PCM16 mono WAV at 11.025/22.05/44.1 kHz, no dropouts/underruns/DMA late, max USB read ~920 us. v0.2 SELECT correction CI passed (isolated physical test skipped). v0.3 two streams physical pass: external A left/B right, internal speaker A only (accepted), zero reported dropouts/underruns/DMA late. v0.4 built and physically tested: six simultaneous 44.1 kHz files and six simultaneous 22.05 kHz files, all played fine, no dropouts/no buffer underruns reported. Exact duration, DMA late and max read/ISR values not reported for v0.4. v0.5 implements MIDI-triggered streaming; native tests passed, target CI and physical test pending.

## Architecture
- `core/`: SPSC ring, PCM16 mono WAV parser, fragmented FAT32 sector reader, per-file cache and cursor. `core/multi.c` remains as verified v0.4 native regression, not linked into v0.5 firmware.
- `core/trigger.c`: up to six independent voices, 4 KiB immutable attack each (46.4 ms at 44.1 kHz, 92.9 ms at 22.05), six 8 KiB streaming rings (72 KiB total PCM storage). Attack rendered directly in audio IRQ; foreground restores saved post-attack cursor and body ring for each trigger. Epoch handshake rejects stale bodies even if retrigger during an in-flight sector read. Shortest remaining buffered-playback-time scheduling, one sector-limited refill per call. Same-rate exact transition, no interpolation/pitch shift yet. Centered mix averaged by assigned slot count to avoid clipping; fixed velocity.
- `core/midi.c`: channel 1, notes 36–41, running status, note-on velocity zero/off, CC120/123 panic, ignores other channels/system messages. `firmware/hal/fm1_uart.h` from tested MASHINA TRS driver, UART1 PH8 RX DMA, 128-byte ring polled by lower-priority TIMER5 at 1 kHz. SPSC 64-event queue to ALNK0 audio ISR; MIDI loss panic. No USB/file reads in either ISR. Normal 128-frame DMA half ~2.9 ms; physical latency unmeasured.
- `firmware/main.c`: PLAY mount, first six root WAV auto-assigned, stopped both OCT cycle slot, OCT-/+ browse and OFF, PLAY caches/arms; MIDI triggers only armed. While armed both OCT toggle ONE SHOT/GATE. Retrigger replaces same slot voice; gate note-off immediately stops. SELECT master volume, PLAY stops/disarms. Gate closed before cache changes; STOP cancels stalled USB after 100 ms grace, abort requires normal remount. Both OCT at boot enters UBOOT, fatal fault returns to UBOOT.
- Per-slot U/M, active color, global USB MAX/DMA LATE/max ISR/MIDI LOST; retain counters after STOP, one LCD row per refresh with headroom. Title raster split halves to save 3840 bytes RAM. No flash writer, filesystem writes, BLE, USB device stack/synth/sequencer. Read-only MSC SCSI allowlist, pinned LOADER/PHREAK transport. Source provenance firmware/UPSTREAM.md.
- `firmware/app.ld`: unchanged XIP 0x02000120, 128 KiB cap; standard 96 KiB RAM at 0x01C08000, separated stacks/guards, retained mailbox/vector bounds. Target linker and check_target reject out-of-range allocation or missing buffers. No app persistence.

## Verification
- Native optimized + ASan/UBSan tests: ring/WAV/FAT reader, fragmented six-lane continuous v0.4, encoder, v0.5 parser/voice fixture. Six full-rate and half-rate files, mixed rate/length including cache-only, exact stereo samples, attack without service, retrigger while inside simulated read, rapid retrigger, gate/one-shot, independent EOF, panic, media error, deliberate attack exhaustion and body recovery. Simulated timing does not prove physical latency or throughput. Host syntax check only; target compiler is in CI.
- Prior real SDK/app package CI passed. Package v0.5 target audit pending.

## Package gate
- `tools/fm1pkg_make.py`: established MATRIX/Felucca layout, one flash.bin member, no OTA/resources, encrypted app padding verified; three SDK SHA-256 pins.
- `tools/package_stream.py`: pinned LOADER a62e64c9 planner/writer, both 1 MiB geometries, exact before/after 1 MiB comparison; 143 app sectors (0x4000–0x92fff), zero resource/reset sectors. Wrong backup and changed source rejected before erase. Only promote candidate after all gates.

## Next
Confirm v0.5 CI and physical TRS tests (docs/FIRST-TEST.md), independent onset, mixed rates and all-six rapid triggering, U/M/USB MAX/DMA LATE/ISR/MIDI LOST. If stable, investigate variable pitch and shared immutable attacks for polyphonic playback. No changes to other repositories, diagnostic-only user workflows or hardware-safety gates.
