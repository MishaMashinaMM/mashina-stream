# MASHINA STREAM

Standalone research firmware for streaming WAV audio directly from USB mass storage on the M-VAVE FM1.

**Current status:** native-tested FAT32/WAV streaming engine and standalone FM1 hardware integration. Target cross-compilation and link audit passed. First app-only FWSC candidate gated by package and independent installer simulations in CI. v0.1 physically tested: six PCM16 mono WAV files at 11.025/22.05/44.1 kHz, no audible dropouts, zero underrun frames and zero DMA late, max USB read ~920 us (one user hardware setup). v0.2 isolates the SELECT/panel scan in a low-priority timer; hardware re-test pending.

First target: read-only USB WAV player with file selection, PLAY/STOP, loop, volume and passive buffer/USB latency measurements. The initial loop reopens and prefills the file, so it is not gapless. Later: concurrent tracks, triggered samples, pitch changes and attack caching.

The engine reads fragmented FAT32 files sector by sector, with separate FAT and data caches, and streams mono PCM16 WAV (11.025/22.05/44.1 kHz) through a fixed RAM buffer. Source files may be larger than RAM. The first browser uses root-directory 8.3 filenames. Native tests establish logic correctness, not USB timing or audio performance on the FM1.

See [DEV_STATE.md](DEV_STATE.md) for current decisions and next steps and [AGENTS.md](AGENTS.md) for safety rules.

### Planned FM1 controls

Connect a FAT32 stick via powered USB OTG (not the PC cable). Put mono 16-bit PCM WAV files in its root. Press PLAY to mount, OCT-/OCT+ to browse while stopped, PLAY to play/stop, both OCT keys together to toggle loop, SELECT to change volume. Hold both OCT keys during boot to enter UBOOT. USB is read-only; no USB device-mode MIDI/audio in this first player.

### Target build (developer only)

`make target TOOLCHAIN=/path/to/pi32v2` cross-compiles and audits the XIP image with a 128 KiB size ceiling and 96 KiB RAM region. GitHub's STREAM FM1 target and FWSC audit uses the pinned pi32v2 LLVM toolchain, verified SDK files and pinned MASHINA LOADER planner. Only after the target layout, exact package payload and full-flash simulations pass is an artifact named MASHINA-STREAM-v0.2 uploaded. Do not flash the raw image directly.

**Installation:** use MASHINA LOADER only (no embedded OTA). Back up existing performance data and use the loader's dry-run and same-unit backup match. Follow [first hardware test instructions](docs/FIRST-TEST.md).

### Native checks

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/stream.c core/wav.c tests/test_stream.c -o /tmp/mashina-stream-tests
/tmp/mashina-stream-tests
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/*.c tests/test_player.c -o /tmp/mashina-player-tests
/tmp/mashina-player-tests
```

### License

Research source files are GPL-3.0-only. FAT32 geometry is based on the read-only reader from [MASHINA LOADER](https://github.com/MishaMashinaMM/mashina-loader); all inherited hardware code will retain upstream license and attribution.
