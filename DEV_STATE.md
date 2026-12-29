# MASHINA STREAM — Development checkpoint

## Stage
Portable streaming path from 512-byte storage sectors to PCM stereo output implemented and native-tested. No FM1 binary or hardware timing result yet.

## Architecture
- HYBRID USB bank loading uses synchronous READ10 (one 512-byte sector; 64-byte bulk packets) and mutes audio during transfer. It is not a streaming implementation.
- FM1 audio output uses ALNK0 half-buffer IRQ. Keep this IRQ enabled during foreground MSC/FAT reads, and never call storage from the ISR.
- STREAM is a standalone repository. Reuse only needed hardware HAL, USB read-only transport and UI primitives when porting. No synth, sequencer, presets, flash writer, BLE or USB-device stack.
- The ring has independent aligned 32-bit producer/consumer cursors, single CPU only, compiler barriers and no IRQ masking during storage. Init/start/stop require a quiescent renderer. Use an audio output gate or stop DMA during file changes; prefill before PLAY.
- Data/FAT caches are separate (512 B each); each foreground service requests at most the rest of a file sector. Cluster transitions can require one additional FAT sector. No arbitrary fixed file list capacity; root iterator supports FAT32 8.3 WAV filenames; long names appear as aliases in this milestone.
- Supported WAV: mono signed PCM16, 11.025/22.05/44.1 kHz; nearest-neighbor sample hold for source rate <= output rate. No pitch-shifting yet. Source files can exceed RAM.
- Instrumentation: software underrun frames, min buffered bytes (includes natural EOF), I/O/short-read errors, physical sector-read count and maximum read ticks. Hardware DMA deadline misses and useful minimum buffer excluding EOF must also be tracked on target.

## Verified locally
- Optimized native builds, AddressSanitizer (leak detection disabled in local sandbox), UndefinedBehaviorSanitizer.
- Mock ISR preemption mid-refill; exact-rate and 4x resampling; 10 minutes simulated 44.1 kHz stream; fragmented FAT32 WAV playback, unknown RIFF chunk, sector cache reuse, read failure and cyclic-chain rejection.
- Tests: tests/test_stream.c, tests/test_player.c. CI: .github/workflows/native.yml.

## Next hardware checkpoint
1. Port only necessary FM1 HAL: startup/linker, clock/timer, watchdog, display/buttons, USB host MSC and ALNK0. Audit both flash-chip layouts before FWSC generation. Read-only USB path; no flash writes or backup installer code.
2. Wire mf_mount/mf_next_wav/mp_open/mp_service to the USB read callback; wire ms_render into ALNK0 ISR (PCM16 expanded to 24-bit left-justified codec words). Use 16 KiB ring initially (~186 ms at 44.1 kHz mono); confirm RAM/link map. Use normal file browse/PLAY/STOP/loop/volume. Stop output safely on removal or I/O failure.
3. Build and size-audit target; package FWSC only after safe startup/layout checks.
4. Physical test long WAV at all three rates, observe underruns and DMA deadline misses, worst sector time, response to STOP and unplug. Test different sticks. No performance claims until hardware passes.
5. Only then multiple streams, triggered samples, pitch control and caching.

## Safety
No release or hardware streaming success claim until physical tests pass. No changes to other MASHINA repositories.
