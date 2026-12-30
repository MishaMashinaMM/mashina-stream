# MASHINA STREAM

Standalone research firmware for streaming WAV audio directly from USB mass storage on the M-VAVE FM1.

**Current status:** v0.1/v0.3/v0.4 continuous hardware passes (six streams at 22.05 and 44.1 kHz); v0.5 MIDI triggering hardware passed without reported dropouts, underruns or perceptible latency. v0.6 physically tested pitched playback: roughly three clean 44.1 kHz voices or six 22.05 kHz voices on one track; layered tracks appeared more efficient, no latency reported. v0.6.1 adaptive streaming physically tested: approximately 14 clean voices at 22.05 kHz and seven at 44.1 kHz. v0.6.2 verifies 11.025 kHz and mixed-rate playback; gated build passed. v0.7 multisampling physically tested: approximately six simultaneous 44.1 kHz notes and 10–12 at either 22.05 or 11.025 kHz, across instruments, no perceptible triggering latency. v0.7.1 offers fixed-level SUM (default) and legacy AVG mixing; physical test pending.

Six independently assignable tracks default to MIDI channel 1 and root 60 (C4). Each matching MIDI note triggers all enabled tracks. Classic variable-speed linear interpolation supports ±24 semitones; ONE SHOT ignores note-off, GATE releases matching notes, same-track/same-note retriggers restart. Tracks referencing the same file share an immutable attack (up to 4 KiB, ending at a sector boundary). A 72 KiB PCM pool supplies adaptive 512-byte streaming blocks, supporting up to 8 KiB buffered per voice when space permits. There are 12–17 voice descriptors depending on distinct enabled WAVs; root/channels can be edited separately, and oldest-voice replacement at descriptor exhaustion is counted. Every voice has an independent FAT-sector cache, avoiding metadata-cache contention. USB bandwidth/ISR timing determine physical usable polyphony, not the descriptor count. Centered mix averages active voices per block; fixed velocity.

The engine reads fragmented FAT32 files sector by sector, with separate FAT and data caches, and streams mono PCM16 WAV (11.025/22.05/44.1 kHz) through a fixed RAM buffer. Source rate is detected automatically from each WAV header (displayed as 11K/22K/44K after arming); rates can be mixed freely across tracks. The audio output remains nominally 44.1 kHz. Source files may be larger than RAM. The FAT32 browser supports nested instrument folders and validated ASCII long names up to 22 characters (otherwise short aliases). Native tests establish logic correctness, not USB timing or audio performance on the FM1.

See [DEV_STATE.md](DEV_STATE.md) for current decisions and next steps and [AGENTS.md](AGENTS.md) for safety rules.

### USB layout

```text
STREAMER/
  SOLO.WAV
  INSTRUMENTS/
    PIANO/
      PIANO036.WAV
      PIANO037.WAV
      ...
    OOH/
      OOH036.WAV
      OOH037.WAV
      ...
```

Use PCM16 mono WAVs at 11,025, 22,050 or 44,100 Hz.
For MULTI, the final three filename digits are the exact MIDI note (000–127);
the preceding prefix can vary. Each folder is one instrument, with at most
one WAV per MIDI note. Missing notes are silent and counted as MISS; duplicate
note numbers or an invalid numbered WAV prevent arming that instrument.
Other WAV names are ignored. A short 8.3-compatible prefix (up to five
characters) is recommended. No fixed note range or file-order requirement.
The long folder name INSTRUMENTS is supported using FAT long filename entries.
SINGLE browses WAVs directly in STREAMER, or the USB root if STREAMER is absent.

Six tracks may independently be SINGLE (one transposed WAV) or MULTI
(exact-pitch per-note WAV, original recorded duration), with shared immutable
source data for duplicate assignments. Mixed rates are supported even within
a MULTI instrument. The DAC remains nominally 44.1 kHz.
Each distinct instrument can index all 128 MIDI notes. Compact maps and attack
caches share the existing 72 KiB pool; MULTI reserves at least 32 KiB for
streaming. Cached attack time is distributed by source rate across unique
notes, with a 4 KiB maximum per attack. When a note has less than ~6 ms cached,
its audio waits for a small foreground prefill rather than starting then
stuttering; WAIT counts such starts, not measured milliseconds. No MIDI
note causes USB reads inside the audio IRQ. The existing maximum of 17 voice
descriptors is unchanged; physical latency/polyphony depend on the stick
and total enabled notes. Smaller or shared instruments have larger caches.

### FM1 controls

PLAY mounts/arms/disarms. On a pure instrument stick, the first six available
instrument folders are assigned automatically. Otherwise SINGLE WAVs are
initially assigned. Turn the rotary knobs while stopped:

| Page | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| ASSIGN | Track | WAV / instrument folder | SINGLE / MULTI | MIDI channel |
| EDIT | Track | OFF / ON | Root (SINGLE only) | ONE SHOT / GATE (global) |
| MIX | Track | — | — | AVG / SUM (global) |

Changing SINGLE/MULTI selects the first available source in that mode;
use K2 to choose another. Changing modes requires stopping, as does other
track editing. OCT-/OCT+ move backward/forward through ASSIGN, EDIT, MIX. Both OCT buttons toggle global ONE SHOT/GATE, including while
armed. SELECT adjusts master volume. Track rows display S/M, source name,
source rate after arming (MIX for mixed-rate banks), and U/M during playback.
The selected full source name appears on ASSIGN when ready. N is the number
of indexed notes after arming; WAIT and MISS appear on the performance row.
Hold both OCT at boot for UBOOT. USB is read-only.

**Global mixer:** SUM is the default: each voice retains its original level
as other notes or tracks join. AVG is the previous block-wise average of
sounding voices. The master SELECT gain is applied to the wide mix before
final signed 24-bit saturation, with the same single-voice gain scale.
CLP counts saturated stereo frames since arming. If CLP rises or distortion is
audible in SUM mode, reduce master volume. AVG remains available when
automatic gain compensation is desired. MIX mode can be changed while stopped;
clockwise K4 selects SUM, counterclockwise AVG. No flash/USB settings writes.

### Target build (developer only)

`make target TOOLCHAIN=/path/to/pi32v2` cross-compiles and audits the XIP image with a 128 KiB size ceiling and 96 KiB RAM region. GitHub's STREAM FM1 target and FWSC audit uses the pinned pi32v2 LLVM toolchain, verified SDK files and pinned MASHINA LOADER planner. Only after the target layout, exact package payload and full-flash simulations pass is an artifact named MASHINA-STREAM-v0.7.1 uploaded. Do not flash the raw image directly.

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
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/*.c tests/test_multisample.c -o /tmp/mashina-multisample-tests
/tmp/mashina-multisample-tests
```

### License

Research source files are GPL-3.0-only. FAT32 geometry is based on the read-only reader from [MASHINA LOADER](https://github.com/MishaMashinaMM/mashina-loader); all inherited hardware code will retain upstream license and attribution.
