# MASHINA STREAM v0.6 — pitched polyphony hardware test

**Experimental candidate.** Install only with the latest MASHINA LOADER on one
previously tested old-flash-chip FM1. No OTA updater is embedded; do not use
M-UPGRADE, the normal web installer or raw flash tools for this package.
Both 1 MiB chip geometries are covered by the loader's policy and installation
simulation, but new-chip physical installation has not been verified here.

1. Export the current firmware's performance data with its normal backup feature.
   Keep a known-good recovery FWSC available. Use the loader's ordinary
   verify/dry-run and same-device backup match workflow. Cancel on a mismatch or
   compatibility error. Do not disconnect power during installation.
2. Prepare six distinct mono signed PCM16 WAVs at 22050 Hz or 44100 Hz,
   all recorded at C4 (MIDI note 60). Root directory of FAT32 stick, 8.3 names.
   11025 Hz also supported. Use clear attacks. Connect TRS keyboard on channel 1.
3. PLAY mounts; first six files are assigned to tracks 1–6, all ON, root
   60 and channel 1. While stopped, short both OCT selects next track; hold
   both OCT for 600 ms to cycle FILE, ON/OFF, ROOT, CH. OCT-/OCT+ adjust the
   field; ON/OFF uses minus=OFF, plus=ON without losing file assignment.
   PLAY arms and caches enabled files; wait for MIDI ARMED.
4. With all six tracks ON, play C4 (six original-speed voices), C3
   (half speed), C5 (double speed), then other notes. Test 22.05 kHz first,
   then 44.1 kHz; six 44.1 kHz files an octave up demand 1.058 MB/s PCM
   alone, which has NOT been established on hardware. Test chords.
   STOP, turn five tracks OFF, re-arm; play chords on the remaining track.
   Compare active/available VOICES, U, DMA LATE, MIDI LOST and STEAL.
   Shared attack caches give 12 voice buffers with six distinct files,
   17 with one. STEAL means oldest voice replaced when all buffers occupied;
   PITCH counts note requests outside ±24 semitones of root, not bandwidth.
5. Short both OCT while armed toggles ONE SHOT/GATE. Note-off stops only
   matching notes in GATE; repeated same-track/note restarts its voice.
   CC120/123 stops voices on the incoming channel. SELECT changes volume.
   U is per-track cumulative underruns, M minimum live buffered bytes,
   USB MAX/ISR microseconds, DMA LATE missed audio halves, LOST MIDI losses.
   PLAY disarms and retains stats. No artificial reboot required.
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
