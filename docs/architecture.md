# Architecture

The source of record for design decisions is the project journal: `wj:openaudiotools.enginornium#1` ("Define Enginornium bare-metal Norns Shield XL architecture"). This file is a working summary for contributors.

## Target hardware

- **Codec:** CS4270 stereo I2S codec. It is clocked at 48 kHz by an onboard 12.288 MHz crystal and configured over I2C.
- **Display:** 2.7" 128x64 SSD1322 OLED (`NHD-2.7-12864WDW3-M`), 16 gray levels, on SPI0.
- **Controls:** 3 encoders, 3 keys.
- **MIDI:** opto-isolated TRS In/Out on `uart0` at 31250 baud, plus USB MIDI host (xHCI on Pi 4, DWHCI on Pi 3).
- **Storage:** microSD via FatFs.

## Core allocation

| Core | Responsibility |
| --- | --- |
| 0 | All interrupts and drivers: USB MIDI host, `uart0` MIDI, I2S, SPI OLED transfers, SD/FatFs, timer |
| 1 | MIDI clock, router/translator, multi-track note/CC recorder and sequencer |
| 2 | Synth DSP at 48 kHz in Float32; produces audio for core 0 |
| 3 | UI: renders frames into a 4-bit framebuffer, handles encoder/key logic, serialises save data |

The constraints that follow from this split:

- MIDI timing depends on core 0 staying lightly loaded. A smaller audio chunk lowers latency but adds interrupt load on the core that also services MIDI. Measure both in the audio spike.
- SD writes block. They must never sit in the MIDI or audio path, and saves must survive a power cut: write to a temp file, then rename.
- Circle is configured with `--multicore` (see `scripts/build.sh`).

## Bring-up plan

1. [ ] **Board ID and pin map.** Work out whether the board is the okyeron ShieldXL or the FreePoets Shield XL Pro, and fill in `firmware/config.h` from its schematic.
2. [ ] **Audio spike (Pi 4).** Run CS4270 init, an I2S slave in TXRX mode and a line-in → line-out loopback, then a Float32 test tone. Measure latency at several chunk sizes. *This is the current firmware.*
3. [ ] **UI spike.** Run the SSD1322 driver, encoders and keys, and show the log on screen.
4. [ ] **MIDI I/O.** Bring up `uart0` TRS MIDI and USB MIDI host on core 0, with the multi-core queues. Then repeat steps 2–4 on a Pi 3.
5. [ ] **Recorder and sequencer.** Clock, recording, playback, routing and power-safe persistence.
6. [ ] **Synth engine.** Polyphonic voices on core 2.
7. [ ] **Later, each with its own feasibility check:** Pi 5, USB-C MIDI gadget mode, USB audio, MIDI-CI Property Exchange.

## Open questions

- Does Circle's I2S slave framing match the CS4270's master output (BCLK ratio, 24-bit alignment)?
- What are the CS4270's I2C address straps and its reset GPIO?
- How many USB MIDI packets does a Pi 3 (DWHCI) drop under load?
- Does a Pi 5 support slave-mode I2S input, and does it fit and draw acceptable power on the shield?
