# Architecture

The source of record for design decisions is the project journal: `wj:openaudiotools.enginornium#1` ("Define Enginornium bare-metal Norns Shield XL architecture"). This file is a working summary for contributors.

## Target hardware

**Board:** FreePoet "Norns shield XL Pro 2026", bought from Denki Oto ([BOOTH listing](https://booth.pm/en/items/7898581)). The listing confirms a Raspberry Pi 4B, a 7000 mAh replaceable battery with management, an independent power switch, USB-C ports that power a Grid/Arc, 6.5 mm stereo/mono input and output, a 3.5 mm headphone jack and 3.5 mm TRS MIDI In/Out. It names **no codec, display or pinout**, and no schematic is published, so everything below is assumed from the norns shield until checked on the board.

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

1. **Board**
   - [x] **Board ID:** FreePoet Shield XL Pro (Pi 4B).
   - [ ] **Pin map and codec.** No schematic is published. Ask FreePoet or Denki Oto for one, or read the pin map from the stock image's device-tree overlay and config, then fill in `firmware/config.h`. Confirm the codec chip (CS4270 assumed) by reading its marking.
   - [ ] **Battery management.** Find out whether it needs software (I2C fuel gauge, shutdown signal on a GPIO) or is standalone.
2. [ ] **Audio spike (Pi 4).** Run CS4270 init, an I2S slave in TXRX mode and a line-in → line-out loopback, then a Float32 test tone. Measure latency at several chunk sizes. *This is the current firmware.*
3. [ ] **UI spike.** Run the SSD1322 driver, encoders and keys, and show the log on screen.
4. [ ] **MIDI I/O.** Bring up `uart0` TRS MIDI and USB MIDI host on core 0, with the multi-core queues. Then repeat steps 2–4 on a Pi 3.
5. [ ] **Recorder and sequencer.** Clock, recording, playback, routing and power-safe persistence.
6. [ ] **Synth engine.** Polyphonic voices on core 2.
7. [ ] **Later, each with its own feasibility check:** Pi 5, USB-C MIDI gadget mode, USB audio, MIDI-CI Property Exchange.

## Open questions

- Does Circle's I2S slave framing match the CS4270's master output (BCLK ratio, 24-bit alignment)?
- Is the codec really a CS4270? What are its I2C address straps and its reset GPIO?
- Does the XL Pro's battery management expose anything to the Pi (I2C gauge, low-battery or shutdown GPIO)?
- How many USB MIDI packets does a Pi 3 (DWHCI) drop under load?
- Does a Pi 5 support slave-mode I2S input, and does it fit and draw acceptable power on the shield?
