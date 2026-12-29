# MASHINA STREAM

Research firmware for streaming WAV audio from USB mass storage on the M-VAVE FM1.

**Current status:** Phase 1 native streaming-core prototype. Not yet an installable FM1 firmware.

The first target is a read-only FAT32 USB WAV player with PLAY/STOP, loop, volume, file selection, and passive underrun/USB-latency diagnostics. The research then expands to independent tracks, triggered samples, pitch changes and sample-attack caching.

A native-tested audio ring-buffer and WAV parser are included. They establish logic correctness, **not** USB host feasibility or real-time performance on FM1 hardware.

See [DEV_STATE.md](DEV_STATE.md) for confirmed architecture findings and next milestones. See [AGENTS.md](AGENTS.md) for development and hardware-safety rules.

### Native checks

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/stream.c core/wav.c tests/test_stream.c -o /tmp/mashina-stream-tests
/tmp/mashina-stream-tests
```

### License

Research source files in this repository are GPL-3.0-only. Existing USB code examined in the MASHINA ecosystem has GPL-3.0-only attribution and should retain that attribution if adapted.
