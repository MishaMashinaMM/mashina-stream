# MASHINA STREAM v0.2 — first hardware test

**Experimental candidate.** Install only with the latest MASHINA LOADER on one
previously tested old-flash-chip FM1. No OTA updater is embedded; do not use
M-UPGRADE, the normal web installer or raw flash tools for this package.
Both 1 MiB chip geometries are covered by the loader's policy and installation
simulation, but new-chip physical installation has not been verified here.

1. Export the current firmware's performance data with its normal backup feature.
   Keep a known-good recovery FWSC available. Use the loader's ordinary
   verify/dry-run and same-device backup match workflow. Cancel on a mismatch or
   compatibility error. Do not disconnect power during installation.
2. Prepare a FAT32 stick with mono, signed PCM16 WAV files at 11025, 22050 and
   44100 Hz, using short 8.3 names (for example TEST11.WAV, TEST22.WAV,
   TEST44.WAV). Put them in the USB root. Prefer at least 2–5 minutes per file
   for the streaming test. Stereo, compressed and float files are not supported.
3. After STREAM boots, connect the stick via the known-working powered USB OTG
   adapter (not a PC connection). Press PLAY to mount. OCT-/OCT+ browse.
   Press PLAY to start; SELECT controls volume. Both OCT keys toggle looping.
   PLAY stops. The initial loop is not gapless.
4. Play each sample for a few minutes. Read the screen during playback:
   UNDERRUN FRAMES and DMA LATE should remain zero, MAX USB READ is in
   microseconds, MIN LIVE BUFFER is bytes (before the final refill). Listen for
   dropouts. Note sample rate and USB stick used. Test STOP, restart and loop.
   For v0.2, turn SELECT slowly and quickly in both directions during playback
   and while stopped; clockwise should increase, counter-clockwise decrease
   in 5% steps, with 0% mute and 100% maximum. Repeat the underrun/DMA check
   while turning SELECT.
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
