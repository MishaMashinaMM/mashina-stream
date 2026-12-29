# MASHINA STREAM v0.4 — first hardware test

**Experimental candidate.** Install only with the latest MASHINA LOADER on one
previously tested old-flash-chip FM1. No OTA updater is embedded; do not use
M-UPGRADE, the normal web installer or raw flash tools for this package.
Both 1 MiB chip geometries are covered by the loader's policy and installation
simulation, but new-chip physical installation has not been verified here.

1. Export the current firmware's performance data with its normal backup feature.
   Keep a known-good recovery FWSC available. Use the loader's ordinary
   verify/dry-run and same-device backup match workflow. Cancel on a mismatch or
   compatibility error. Do not disconnect power during installation.
2. Prepare a FAT32 stick with six **different** mono signed PCM16 WAV
   files, preferably 2–5 minutes long, in its root. Start with six files at
   22050 Hz; then try six at 44100 Hz (separate sets of files or sticks).
   Mixed rates (11025/22050/44100 Hz) are also supported. Stereo, compressed
   and float files are not supported.
3. Connect via known-working powered USB OTG. Press PLAY to mount; the
   first six WAVs are selected as A–F. Both OCT buttons while stopped cycle
   the selected slot; OCT-/OCT+ browse it. For B–F, OCT- from the first file
   turns that slot OFF; OCT+ re-enables it. A is mandatory.
   PLAY starts all selected files together and stops all on the next press.
   External audio: A/C/E left, B/D/F right (each side averaged; A alone
   centered). Use headphones or external audio, not the built-in speaker.
   Both OCT keys during playback toggle group looping. SELECT controls master
   volume. Files that end early remain silent; group looping is not gapless.
4. Play each six-file set for a few minutes. Report audible dropouts, U
   (underrun frames, per slot), M (minimum buffered bytes, per slot), DMA LATE,
   USB MAX (microseconds), and ISR (max audio ISR microseconds). Counters
   remain visible after STOP; during playback rows refresh only with sufficient
   buffer headroom. Six 44100 Hz files require 529200 bytes/s of PCM alone;
   hardware success is not assumed. A 128-frame DMA half lasts about 2901 us.
5. Unplug the stick while playing; the player should stop with a read error.
   Reconnect, then PLAY to mount. No artificial reboot is required.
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
