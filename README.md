# MASHINA STREAM

Standalone research firmware for streaming WAV audio directly from USB mass storage on the M-VAVE FM1.

**Current status:** v0.1 single-stream, v0.3 dual-stream and v0.4 six-stream hardware passes. v0.5 physical MIDI test passed at 22.05 and 44.1 kHz, short/medium/long samples, ONE SHOT/GATE, no reported dropouts, underruns or perceptible latency. v0.6 adds pitched polyphonic layered tracks; hardware test pending.

Six independently assignable tracks default to MIDI channel 1 and root note 60 (C4). Each matching MIDI note triggers all enabled tracks, with independent pitch, cursor and streaming voice. Classic variable-speed playback uses fixed-point linear interpolation, within ±24 semitones of the configured root (out-of-range notes counted, not clamped). ONE SHOT ignores note-off; GATE releases matching notes. Same-track/same-note retriggers restart that voice. Tracks referencing the same file share an immutable 4 KiB attack. A 72 KiB pool provides a 4 KiB streaming ring per voice after allocating attack caches: 12 available voices with six distinct files, 17 with one. The oldest voice is replaced only when the pool is full, and steals are counted. Actual USB throughput and CPU cost may limit clean polyphony before the pool fills. Centered stereo mix averages active voices per DMA block; fixed velocity.

The engine reads fragmented FAT32 files sector by sector, with separate FAT and data caches, and streams mono PCM16 WAV (11.025/22.05/44.1 kHz) through a fixed RAM buffer. Source files may be larger than RAM. The first browser uses root-directory 8.3 filenames. Native tests establish logic correctness, not USB timing or audio performance on the FM1.

See [DEV_STATE.md](DEV_STATE.md) for current decisions and next steps and [AGENTS.md](AGENTS.md) for safety rules.

### FM1 controls

Connect a FAT32 stick via powered USB OTG and a TRS MIDI keyboard. Put mono PCM16 WAV files in its root. PLAY mounts and assigns the first six files. While stopped, briefly press both OCT buttons to select the next track; hold both OCT buttons for 600 ms to cycle edit fields FILE / ON-OFF / ROOT / CH. OCT-/OCT+ edit the current field. Turning a track OFF retains its WAV assignment, root and channel. PLAY caches enabled attacks and arms MIDI; wait for MIDI ARMED. Short both OCT while armed toggles ONE SHOT/GATE. SELECT controls master volume. PLAY stops/disarms. Hold both OCT keys during boot for UBOOT. USB is read-only and dedicated to storage.

### Target build (developer only)

`make target TOOLCHAIN=/path/to/pi32v2` cross-compiles and audits the XIP image with a 128 KiB size ceiling and 96 KiB RAM region. GitHub's STREAM FM1 target and FWSC audit uses the pinned pi32v2 LLVM toolchain, verified SDK files and pinned MASHINA LOADER planner. Only after the target layout, exact package payload and full-flash simulations pass is an artifact named MASHINA-STREAM-v0.6 uploaded. Do not flash the raw image directly.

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
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/*.c tests/test_pitch.c -o /tmp/mashina-pitch-tests
/tmp/mashina-pitch-tests
```

### License

Research source files are GPL-3.0-only. FAT32 geometry is based on the read-only reader from [MASHINA LOADER](https://github.com/MishaMashinaMM/mashina-loader); all inherited hardware code will retain upstream license and attribution.
