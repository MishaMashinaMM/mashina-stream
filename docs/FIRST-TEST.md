# MASHINA STREAM v0.5 — MIDI-triggered hardware test

**Experimental candidate.** Install only with the latest MASHINA LOADER on one
previously tested old-flash-chip FM1. No OTA updater is embedded; do not use
M-UPGRADE, the normal web installer or raw flash tools for this package.
Both 1 MiB chip geometries are covered by the loader's policy and installation
simulation, but new-chip physical installation has not been verified here.

1. Export the current firmware's performance data with its normal backup feature.
   Keep a known-good recovery FWSC available. Use the loader's ordinary
   verify/dry-run and same-device backup match workflow. Cancel on a mismatch or
   compatibility error. Do not disconnect power during installation.
2. Prepare a FAT32 stick with six distinct mono signed PCM16 WAV files,
   for example S44/M44/L44 and S22/M22/L22 (1/3/6 seconds at 44100/22050 Hz).
   Use clear attacks with no leading silence. Root directory, 8.3 names.
   11025 Hz also supported. For full-rate stress tests use six 44100 Hz files
   or assign the same three files to multiple slots.
3. Connect the stick via known-working powered USB OTG; connect the TRS MIDI
   controller on channel 1 with pads sending notes 36–41. PLAY mounts and
   selects the first six WAVs. Both OCT keys while stopped cycle slot
   selection; OCT-/OCT+ browse its WAV, OCT- at first file turns it OFF,
   OCT+ re-enables. PLAY again caches attacks; wait for MIDI ARMED.
   No samples play until MIDI notes arrive. Output is centered in both channels.
4. In ONE SHOT mode trigger individual notes, all six, rapid repeated hits
   and short samples over long ones. Each retrigger restarts its slot; note-off
   is ignored. Press both OCT keys while armed to switch GATE mode; note-off
   (including velocity-zero note-on) stops immediately. CC120/123 stops all.
   SELECT changes master volume. PLAY stops/disarms; PLAY again re-arms.
   The 4 KiB attack cache is 46.4 ms at 44100 Hz, 92.9 ms at 22050 Hz.
5. Report triggering latency, audible interruptions, per-slot U (cumulative
   underrun frames), M (minimum live buffered bytes including remaining cached
   attack, 0 before playback or for fully cached files), USB MAX, DMA LATE,
   ISR maximum (microseconds), and MIDI LOST (RX/queue losses). Counters remain
   visible after STOP; display refresh is throttled during streaming. If a
   read fails, player disarms and requires normal remount via PLAY. No
   artificial reboot required.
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
