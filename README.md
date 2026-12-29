# MASHINA STREAM

Standalone research firmware for streaming WAV audio directly from USB mass storage on the M-VAVE FM1.

**Current status:** v0.1 single-stream hardware pass at 11.025/22.05/44.1 kHz, v0.3 dual-stream hardware pass, v0.4 physical pass with six simultaneous 22.05 kHz files and six simultaneous 44.1 kHz files: no audible dropouts or buffer underruns reported. v0.5 adds independently MIDI-triggered streaming; physical MIDI test pending.

Six assignable slots respond to MIDI notes 36–41 on TRS channel 1. Each has a 4 KiB immutable attack cache and 8 KiB streaming ring, separate FAT/data caches and file position. The audio ISR handles note events and begins from the cached attack without waiting on USB. Retrigger replaces that slot's existing voice; ONE SHOT ignores note-off and GATE stops on note-off. All voices are centered and averaged by the number of assigned slots to avoid clipping. Fixed velocity/gain; no pitch shift yet.

The engine reads fragmented FAT32 files sector by sector, with separate FAT and data caches, and streams mono PCM16 WAV (11.025/22.05/44.1 kHz) through a fixed RAM buffer. Source files may be larger than RAM. The first browser uses root-directory 8.3 filenames. Native tests establish logic correctness, not USB timing or audio performance on the FM1.

See [DEV_STATE.md](DEV_STATE.md) for current decisions and next steps and [AGENTS.md](AGENTS.md) for safety rules.

### FM1 controls

Connect a FAT32 stick via powered USB OTG and TRS MIDI controller on channel 1. Put mono PCM16 WAV files in its root. PLAY mounts; the first six files are assigned to notes 36–41. While stopped, press both OCT buttons to cycle slot selection; OCT-/OCT+ browse the highlighted slot. OCT- from the first file turns any slot OFF, OCT+ re-enables it. PLAY again caches the attacks and arms MIDI; wait for MIDI ARMED. Both OCT buttons while armed toggle ONE SHOT/GATE, SELECT controls master volume. PLAY stops/disarms all voices. Green rows indicate playing voices. Hold both OCT keys during boot for UBOOT. USB is read-only and dedicated to storage; no USB device MIDI/audio.

### Target build (developer only)

`make target TOOLCHAIN=/path/to/pi32v2` cross-compiles and audits the XIP image with a 128 KiB size ceiling and 96 KiB RAM region. GitHub's STREAM FM1 target and FWSC audit uses the pinned pi32v2 LLVM toolchain, verified SDK files and pinned MASHINA LOADER planner. Only after the target layout, exact package payload and full-flash simulations pass is an artifact named MASHINA-STREAM-v0.5 uploaded. Do not flash the raw image directly.

**Installation:** use MASHINA LOADER only (no embedded OTA). Back up existing performance data and use the loader's dry-run and same-unit backup match. Follow [first hardware test instructions](docs/FIRST-TEST.md).

### Native checks

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/stream.c core/wav.c tests/test_stream.c -o /tmp/mashina-stream-tests
/tmp/mashina-stream-tests
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/*.c tests/test_player.c -o /tmp/mashina-player-tests
/tmp/mashina-player-tests
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/*.c tests/test_multi.c -o /tmp/mashina-multi-tests
/tmp/mashina-multi-tests
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/*.c tests/test_trigger.c -o /tmp/mashina-trigger-tests
/tmp/mashina-trigger-tests
```

### License

Research source files are GPL-3.0-only. FAT32 geometry is based on the read-only reader from [MASHINA LOADER](https://github.com/MishaMashinaMM/mashina-loader); all inherited hardware code will retain upstream license and attribution.
