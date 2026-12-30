# MASHINA STREAM v0.7 — instrument folders and multisampling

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
3. PLAY mounts. OCT- selects ASSIGN: K1 track, K2 source, K3 SINGLE/MULTI,
   K4 channel. OCT+ selects EDIT: K1 track, K2 OFF/ON, K3 SINGLE root,
   K4 global ONE SHOT/GATE. SELECT controls master volume. Both OCT toggle
   gate mode as before. For the first test turn off all tracks except one,
   assign PIANO in MULTI and channel 1, then PLAY to arm. Wait for MIDI ARMED.
4. Test actual MIDI notes in the bank, including low/high notes, chords,
   rapid retrigger and both gate modes. Missing notes are silent (MISS).
   Compare the same instrument exported at different source rates. Stop and
   add more instruments, including mixed SINGLE/MULTI and multiple channel-1
   MULTI layers. Dense banks have shorter attack caches and some initial
   prefill; note any perceptible latency. WAIT counts prefill starts, not
   duration. The existing voice descriptor limit remains; there is no
   additional per-track polyphony cap.
5. Report audible dropouts/latency, U (per-track cumulative underruns),
   M (minimum buffered bytes), DMA, ISR, USB, R/S, LOST, STEAL, MISS and WAIT.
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
