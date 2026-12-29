# MASHINA STREAM v0.3 — first hardware test

**Experimental candidate.** Install only with the latest MASHINA LOADER on one
previously tested old-flash-chip FM1. No OTA updater is embedded; do not use
M-UPGRADE, the normal web installer or raw flash tools for this package.
Both 1 MiB chip geometries are covered by the loader's policy and installation
simulation, but new-chip physical installation has not been verified here.

1. Export the current firmware's performance data with its normal backup feature.
   Keep a known-good recovery FWSC available. Use the loader's ordinary
   verify/dry-run and same-device backup match workflow. Cancel on a mismatch or
   compatibility error. Do not disconnect power during installation.
2. Prepare a FAT32 stick with at least two **different** mono signed PCM16
   WAV files at 44100 Hz (e.g. A.WAV/B.WAV), preferably 2–5 minutes long.
   Put them in its root; also test mixed 11.025/22.05/44.1 kHz rates later.
   Stereo, compressed and float files are not supported.
3. Connect the stick via a known-working powered USB OTG adapter (not PC).
   Press PLAY to mount. First two WAVs are selected as A and B. While stopped,
   press both OCT buttons together to select A or B; OCT-/OCT+ browse that
   slot. B can be turned OFF by OCT- from the first file; OCT+ re-enables B.
   Press PLAY to start simultaneously from the beginning. A is heard left,
   B right (headphones recommended); A alone is centered. PLAY stops both.
   Both OCT keys during playback toggle pair looping; shorter files remain
   silent after EOF until the longer ends, then both restart if loop enabled.
   SELECT is master volume, not required for this dual-stream test.
4. Play two 44100 Hz files for a few minutes. Listen for dropout on either
   side and report A/B UNDER (underrun frames, should be 0), both MIN values
   (minimum buffered bytes before final refill), DMA LATE (should be 0) and
   MAX USB READ (microseconds). Repeat with mixed source rates if desired.
   If one file ends first, the other must continue normally. Pair loop is not
   gapless. No separate v0.2 knob regression required.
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
