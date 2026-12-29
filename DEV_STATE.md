# MASHINA STREAM — Development checkpoint

## Stage
Phase 1 architecture review and first native streaming core. Hardware implementation is **not** verified or flashable yet.

## Sources examined
- mashina-hybrid/firmware/src/sequencer_usb_host.h: synchronous 512-byte sector MSC reads (one sector per SCSI READ10), 64-byte bulk packets, bounded poll loops up to 1s.
- mashina-hybrid/firmware/src/sequencer_usb_fat.h: read-only FAT32, shared 512-byte cached sector, sequential file reader.
- mashina-hybrid/firmware/src/sequencer_usb_loader.c: USB bank loading is a foreground modal; audio is muted during transfer.
- mashina-hybrid/firmware/src/audio.c and main.c: ALNK0 DMA half-buffer audio ISR and TIMER5 input/USB polling priorities.
- Existing USB live-bank plan documents verified loading, **not concurrent live streaming**.

## Key findings
- Never perform MSC/FAT reads in the audio ISR.
- Existing MSC transport is blocking and one-sector-at-a-time; it may need chunked READ10 and cooperative servicing or a new transport state machine.
- Sharing the USB controller between device-mode MIDI/audio and USB-host storage is not established.
- A ring buffer absorbs bounded stalls; it does not solve unlimited stalls or IRQ blocking.
- Keep USB access read-only and separate from flash installation/storage.

## Implemented
- Portable mono PCM16 ring-based streaming engine with a foreground refill API, stereo output at a selectable source/output rate, and underrun/end-of-file counters.
- WAV RIFF parser for PCM16 mono 11025/22050/44100 Hz with chunk skipping and strict bounds.
- Native regression and simulated delayed-source tests via CI.

## Next steps
1. Review hardware startup/linker/build dependencies from the minimal existing FM1 firmware and integrate the stream core into the FM1 ALNK0 audio DMA path.
2. Implement FAT32 WAV discovery and runtime USB host lifecycle, with sector-level read latency instrumentation and bounded foreground servicing.
3. Produce first installable .fwsc only after a successful build, size audit and static safety review.
4. Test a long WAV on real hardware; log underruns, minimum buffer fill, max USB read time, button and MIDI responsiveness.
5. Only then attempt multiple streams, seeks, and triggered samples.

## Acceptance gate
No release or claim of hardware streaming success until physical test confirms continuous audio, no dropouts, readable controls, and safe removal/failure recovery.
