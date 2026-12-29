# Hardware source provenance
All reused files retain GPL-3.0-only notices and existing attribution to Leo Kuroshita (Hügelton Instruments), Juan Ignacio Antonucci where applicable, and PHREAK by dag for the USB host transport.

- MASHINA MATRIX: https://github.com/MishaMashinaMM/mashina-matrix — `firmware/hal/fm1_{cc,time,gpio,sys,irq,guard,audio}.h`, `fm1_isr.S`, `fm1_vec.S`. STREAM retains one core, ALNK0 IRQ, watchdog, vector/stack/bus guards and bootloader entry. XIP entry and memory ranges adapted from `firmware/crt0.S` and `app.ld`.
- MASHINA LOADER: https://github.com/MishaMashinaMM/mashina-loader — `vendor/fm1_usb.h`, `fm1_lcd_hw.h`, `lcd.c`, `usb_storage_host.h`; `src/ui/main.c` small font, SIE helpers and panel scans; `src/runtime/mini_libc.c`.
- PHREAK transport upstream source: https://github.com/dagnazty/phreak-fm1/blob/a5b32b3c1ed9b4618fc6dfc0089ddec3646a615d/firmware/src/usbstick.c.

No vendor libraries, synth engines, sequencer, BLE, USB device stack, installer or flash writer are included. The transport enforces a SCSI read-only allowlist.
- Package writer: adapted from MATRIX/Felucca's `tools/fm1pkg_make.py` (GPL-3.0-only, Leo Kuroshita); removed OTA member and normal updater path. SDK binary files are unmodified Apache-2.0 files verified at packaging; see docs/FIRST-TEST.md.
- v0.2 panel scan cadence and direction: MATRIX `firmware/hal/fm1_timer.h` adapted for 1 kHz and `fm1_input.h` quadrature/detent logic (same GPL-3.0-only attribution). No full synth panel driver copied.
- v0.5 TRS MIDI input: MASHINA `firmware/hal/fm1_uart.h` (blob 2323e0f0844719d921468a09b862bf3c9b11ccdf, GPL-3.0-only, Leo Kuroshita/Hügelton Instruments); UART1 RX DMA polling pattern from `firmware/src/midi_uart.c` (blob 3ac90aa3094eb360b07641f258d2434546ee8388). STREAM uses its own small channel-1 parser and audio event queue, no MASHINA synth or sequencer.
- v0.6.1 K1–K4 quadrature matrix from MASHINA `firmware/hal/fm1_input.h` (blob 49d970bd176142921c59a6c1ee664af2040f2e68, GPL-3.0-only, Leo Kuroshita/Hügelton Instruments). Only required matrix columns/PB7 pull-up added to existing STREAM scan; same detent decoder. K columns scanned only when not armed to avoid extra playback overhead.
