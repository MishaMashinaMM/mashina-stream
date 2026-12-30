# MASHINA STREAM v0.7.1 — SUM and AVG mixer

**Experimental candidate.** Install only with the latest MASHINA LOADER on one
previously tested old-flash-chip FM1. No OTA updater is embedded; do not use
M-UPGRADE, the normal web installer or raw flash tools for this package.
Both 1 MiB chip geometries are covered by the loader's policy and installation
simulation, but new-chip physical installation has not been verified here.

1. Export the current firmware's performance data with its normal backup feature.
   Keep a known-good recovery FWSC available. Use the loader's ordinary
   verify/dry-run and same-device backup match workflow. Cancel on a mismatch or
   compatibility error. Do not disconnect power during installation.
2. Prepare a FAT32 stick with `STREAMER/INSTRUMENTS/PIANO/PIANO036.WAV`
   etc. Use one PCM16 mono 11,025/22,050/44,100 Hz WAV per note. Filenames
   must end in a three-digit MIDI note (000–127); 8.3 names are recommended.
   Put single WAVs directly in STREAMER if also testing transposed playback.
   The old USB root single-WAV workflow is available when STREAMER is absent.
3. PLAY mounts. OCT-/OCT+ navigate ASSIGN (K1 track, K2 source, K3 SINGLE/MULTI,
   K4 channel), EDIT (K1 track, K2 OFF/ON, K3 root, K4 ONE SHOT/GATE),
   and MIX (K4 AVG/SUM). SELECT controls master volume. Both OCT toggle
   gate mode as before. For the first test turn off all tracks except one,
   assign PIANO in MULTI and channel 1, then PLAY to arm. Wait for MIDI ARMED.
4. In default SUM, play a sustained note, then add another note or layer.
   The original voice should retain its level. Compare the same chord in
   AVG mode (MIX page, K4 counterclockwise), where the old compensation
   should reduce per-voice level. Clockwise K4 restores SUM. Use STOP
   before mode changes. In SUM, lower SELECT master volume if CLP increases
   or clipping is audible. Check sustained chords, overlapping one-shots,
   and previous SINGLE/MULTI playback at all three WAV rates.
5. Report audible gain changes, distortion/dropouts/latency, U/M, DMA, ISR,
   USB, R/S, LOST, STEAL, MISS, WAIT and CLP (clipped stereo frames since ARM).
   PLAY disarms for editing, retaining statistics. No reboot required.
6. To return to the bootloader, hold both OCT keys at boot. Use your established
   loader/recovery workflow to install a known-good firmware if needed.

STREAM does not write to the USB stick or flash itself. Installation replaces
only the firmware application area (0x4000–0x92fff); the loader's same-device
backup and dry-run remain mandatory. No migration/backward compatibility or
preservation of performance state is promised.

## Package licensing

STREAM and its reused GPL-3.0-only FM1 drivers retain their upstream notices.
The package incorporates three unmodified Apache-2.0 JieLi AC79 SDK files
(`uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin`, copyright JieLi Technology);
see LICENSES/Apache-2.0.txt and UPSTREAM.md. The SPL bytes are package metadata
and are not written by the MASHINA LOADER application-only installation.
SDK: https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK .
