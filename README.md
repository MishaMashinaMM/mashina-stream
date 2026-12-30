# MASHINA STREAM

Standalone research firmware for streaming WAV audio directly from USB mass storage on the M-VAVE FM1.

**Current status:** v0.1/v0.3/v0.4 continuous hardware passes (six streams at 22.05 and 44.1 kHz); v0.5 MIDI triggering hardware passed without reported dropouts, underruns or perceptible latency. v0.6 physically tested pitched playback: roughly three clean 44.1 kHz voices or six 22.05 kHz voices on one track; layered tracks appeared more efficient, no latency reported. v0.6.1 adaptive streaming physically tested: approximately 14 clean voices at 22.05 kHz and seven at 44.1 kHz. v0.6.2 verifies 11.025 kHz and mixed-rate playback; physical test pending.

Six independently assignable tracks default to MIDI channel 1 and root 60 (C4). Each matching MIDI note triggers all enabled tracks. Classic variable-speed linear interpolation supports ±24 semitones; ONE SHOT ignores note-off, GATE releases matching notes, same-track/same-note retriggers restart. Tracks referencing the same file share an immutable attack (up to 4 KiB, ending at a sector boundary). A 72 KiB PCM pool supplies adaptive 512-byte streaming blocks, supporting up to 8 KiB buffered per voice when space permits. There are 12–17 voice descriptors depending on distinct enabled WAVs; root/channels can be edited separately, and oldest-voice replacement at descriptor exhaustion is counted. Every voice has an independent FAT-sector cache, avoiding metadata-cache contention. USB bandwidth/ISR timing determine physical usable polyphony, not the descriptor count. Centered mix averages active voices per block; fixed velocity.

The engine reads fragmented FAT32 files sector by sector, with separate FAT and data caches, and streams mono PCM16 WAV (11.025/22.05/44.1 kHz) through a fixed RAM buffer. Source rate is detected automatically from each WAV header (displayed as 11K/22K/44K after arming); rates can be mixed freely across tracks. The audio output remains nominally 44.1 kHz. Source files may be larger than RAM. The first browser uses root-directory 8.3 filenames. Native tests establish logic correctness, not USB timing or audio performance on the FM1.

See [DEV_STATE.md](DEV_STATE.md) for current decisions and next steps and [AGENTS.md](AGENTS.md) for safety rules.

### FM1 controls

Connect a FAT32 stick via powered USB OTG and TRS MIDI keyboard. Put mono PCM16 WAV files in the root. PLAY mounts and assigns the first six WAVs. While stopped, K1 selects the track, K2 browses WAV files, K3 sets root note, K4 sets MIDI channel. These are relative encoders (no pickup required). OCT-/OCT+ turn the selected track OFF/ON without losing its assignment. Both OCT buttons toggle ONE SHOT/GATE. SELECT controls master volume. PLAY arms MIDI or disarms all voices. Track and file settings are edited while stopped; the screen shows per-track U/M while armed, and selected-track statistics on the status line when stopped. USB R/S is peak sector reads per second (includes metadata), USB time is max sector latency, DMA and ISR metrics are retained. Hold both OCT at boot for UBOOT. USB is read-only.

### Target build (developer only)

`make target TOOLCHAIN=/path/to/pi32v2` cross-compiles and audits the XIP image with a 128 KiB size ceiling and 96 KiB RAM region. GitHub's STREAM FM1 target and FWSC audit uses the pinned pi32v2 LLVM toolchain, verified SDK files and pinned MASHINA LOADER planner. Only after the target layout, exact package payload and full-flash simulations pass is an artifact named MASHINA-STREAM-v0.6.2 uploaded. Do not flash the raw image directly.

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
