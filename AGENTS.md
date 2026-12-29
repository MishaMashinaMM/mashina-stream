# MASHINA STREAM development rules

- Objective: establish whether FM1 can stream audio reliably from a USB mass-storage stick during real-time playback.
- Treat audio correctness, timing determinism, flash safety and computational usage efficiency as equal requirements.
- Read only relevant source files; maintain a concise DEV_STATE.md at meaningful checkpoints.
- Make coherent changes and run targeted native tests, then one hardware build where infrastructure exists; avoid repeated CI polling.
- Do not claim performance from theoretical USB bandwidth. Measure worst read latency, audio underruns, and jitter on FM1 hardware.
- Never read a USB mass-storage device in the audio interrupt. Foreground read operations may stall; the ISR may consume only prefilled RAM.
- No filesystem writes, flash writes, diagnostic-only hardware control sequences or power-cycle requirements for testing.
- Never import an unverified upstream hardware implementation wholesale. Retain source license and attribution when adapting code.
- Use normal production features (USB WAV browsing, PLAY/STOP, looping) to exercise test paths; passive counters are allowed.
- Keep existing MASHINA firmwares untouched until streaming is independently verified.
