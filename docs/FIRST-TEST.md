# MASHINA STREAM v0.6.1 — streaming optimization hardware test

**Experimental candidate.** Install only with the latest MASHINA LOADER on one
previously tested old-flash-chip FM1. No OTA updater is embedded; do not use
M-UPGRADE, the normal web installer or raw flash tools for this package.
Both 1 MiB chip geometries are covered by the loader's policy and installation
simulation, but new-chip physical installation has not been verified here.

1. Export the current firmware's performance data with its normal backup feature.
   Keep a known-good recovery FWSC available. Use the loader's ordinary
   verify/dry-run and same-device backup match workflow. Cancel on a mismatch or
   compatibility error. Do not disconnect power during installation.
2. Reuse the same PCM16 mono WAVs and FAT32 stick as v0.6, connect TRS MIDI
   controller on channel 1. PLAY mounts and selects the first six files,
   root 60 (C4), channel 1.
3. While stopped, use K1 to select track, K2 to browse WAVs, K3 to set root,
   K4 to set MIDI channel. OCT- turns the selected track OFF; OCT+ turns it
   ON without losing its file assignment. Both OCT toggle ONE SHOT/GATE.
   SELECT adjusts master volume. PLAY arms MIDI, wait for MIDI ARMED.
4. Compare v0.6 and v0.6.1 with the same WAVs, notes and controller: first
   a single enabled 44.1 kHz track and increasingly large chords, then a
   single 22.05 kHz track, then two notes across three tracks at both rates.
   Try six layers at C4 and nearby pitches. No artificial maximum beyond
   the 12–17 voice descriptors; adaptive blocks grow toward 8 KiB when
   room permits. High pitches require higher USB throughput; no claim of
   maximum physical polyphony. PLAY disarms for editing, retaining statistics.
5. Report audible dropouts/latency, U (per-track cumulative underruns),
   M (minimum live buffered bytes), DMA (late halves), ISR (max microseconds),
   USB (max sector latency us), R/S (peak physical sector reads/s including
   FAT metadata), LOST, STEAL, PITCH. While stopped K1 selects track and the
   top line shows its U/M; while armed rows show U/M. Data and flash writes
   are absent. No reboot required.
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
