# MASHINA STREAM

Standalone research firmware for streaming WAV audio directly from USB mass storage on the M-VAVE FM1.

**Current status:** native-tested FAT32/WAV streaming engine and standalone FM1 hardware integration. Target cross-compilation and link audit passed. First app-only FWSC candidate gated by package and independent installer simulations in CI. v0.1 physically tested: six PCM16 mono WAV files at 11.025/22.05/44.1 kHz, no audible dropouts, zero underrun frames and zero DMA late, max USB read ~920 us (one user hardware setup). v0.2 panel timer correction passed CI (hardware not separately tested). v0.3 passed physical two-stream playback with zero reported underruns and DMA late, independent external audio channels; internal speaker reported A only. v0.4 extends this to six simultaneous streams (native tested; hardware pending).

Up to six independent read-only WAV streams share USB transport and have 8 KiB rings each plus separate FAT/data caches. A/C/E are routed left, B/D/F right, averaged per side to prevent clipping; A alone is centered. PLAY starts selected files together, ending only when all finish. Optional group looping reopens and prefills files (not gapless). Later: independent triggering, more voices, pitch changes and attack caching.

The engine reads fragmented FAT32 files sector by sector, with separate FAT and data caches, and streams mono PCM16 WAV (11.025/22.05/44.1 kHz) through a fixed RAM buffer. Source files may be larger than RAM. The first browser uses root-directory 8.3 filenames. Native tests establish logic correctness, not USB timing or audio performance on the FM1.

See [DEV_STATE.md](DEV_STATE.md) for current decisions and next steps and [AGENTS.md](AGENTS.md) for safety rules.

### FM1 controls

Connect a FAT32 stick via powered USB OTG (not the PC cable). Put mono 16-bit PCM WAV files in its root. Press PLAY to mount (first six WAV files selected by default). While stopped, both OCT keys cycle selection A–F and OCT-/OCT+ browse the selected slot. For B–F, OCT- from the first file disables the slot; OCT+ from OFF selects the first file. PLAY starts/stops all tracks; both OCT keys during playback toggle group looping, SELECT changes master volume. Hold both OCT keys during boot to enter UBOOT. USB is read-only; no USB device-mode MIDI/audio in this first player.

### Target build (developer only)

`make target TOOLCHAIN=/path/to/pi32v2` cross-compiles and audits the XIP image with a 128 KiB size ceiling and 96 KiB RAM region. GitHub's STREAM FM1 target and FWSC audit uses the pinned pi32v2 LLVM toolchain, verified SDK files and pinned MASHINA LOADER planner. Only after the target layout, exact package payload and full-flash simulations pass is an artifact named MASHINA-STREAM-v0.4 uploaded. Do not flash the raw image directly.

**Installation:** use MASHINA LOADER only (no embedded OTA). Back up existing performance data and use the loader's dry-run and same-unit backup match. Follow [first hardware test instructions](docs/FIRST-TEST.md).

### Native checks

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/stream.c core/wav.c tests/test_stream.c -o /tmp/mashina-stream-tests
/tmp/mashina-stream-tests
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/*.c tests/test_player.c -o /tmp/mashina-player-tests
/tmp/mashina-player-tests
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/*.c tests/test_multi.c -o /tmp/mashina-multi-tests
/tmp/mashina-multi-tests
```

### License

Research source files are GPL-3.0-only. FAT32 geometry is based on the read-only reader from [MASHINA LOADER](https://github.com/MishaMashinaMM/mashina-loader); all inherited hardware code will retain upstream license and attribution.
