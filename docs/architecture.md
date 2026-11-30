# Architecture

The source of record for design decisions is the project journal: `wj:openaudiotools.enginornium#1` ("Define Enginornium bare-metal Norns Shield XL architecture"). This file is a working summary for contributors.

## Target hardware

**Board:** the **shieldXL** DIY kit from [Denki Oto](https://denki-oto.com/products/shieldxl-diy-norns-synthesizer-kit). It's okyeron's remix of the monome norns shield (210330 revision) and is fully open: [okyeron/shieldXL](https://github.com/okyeron/shieldXL) (GPL-3.0, KiCad sources, BOM, build guide). It uses the same norns disk images as the CS4270 shield for Pi 3 and Pi 4. **Ours carries a Raspberry Pi 3B+**, which makes the 3B+ the primary target and the Pi 4 secondary. It has no battery (a PiSugar mod exists) and no dedicated headphone output.

- **Codec:** CS4270 (U1), clocked at 48 kHz by an onboard 12.288 MHz crystal and configured over I2C1.
- **Audio jacks:** 6.5 mm line in and out.
- **Display:** 2.7" 128x64 SSD1322 OLED (`NHD-2.7-12864WDW3-M`), 16 gray levels, on SPI0 CE0. The stock image rotates it 180°.
- **Controls:** 3 encoders, 3 keys.
- **MIDI:** opto-isolated TRS In/Out on `uart0`, 31250 baud. In auto-senses Type A/B; Out has a hardware A/B switch. Plus USB MIDI host (xHCI on Pi 4, DWHCI on Pi 3).
- **Storage:** microSD via FatFs.

### Pin map (BCM GPIO)

Taken from the Pi header pad nets in `kicad/ShieldXL-M-20230615/ShieldXL-M.kicad_pcb` and cross-checked against the stock `install/boot/config.txt`. Not yet verified on hardware.

| Function | GPIO |
| --- | --- |
| I2C1 SDA / SCL (CS4270 at 0x48) | 2 / 3 |
| CS4270 reset (active low) | 17 |
| I2S BCLK / LRCK / Pi DIN / Pi DOUT | 18 / 19 / 20 / 21 |
| SPI0 MOSI / SCLK / CE0 (OLED) | 10 / 11 / 8 |
| OLED DC / reset | 5 / 6 |
| MIDI TX / RX (`uart0`) | 14 / 15 |
| E1 A / B | 4 / 27 |
| E2 A / B | 12 / 25 |
| E3 A / B | 24 / 23 |
| K1 / K2 / K3 | 22 / 26 / 13 |

The encoder numbers follow the norns `config.txt`. The schematic labels E2 and E3 the other way round. The CS4270 address comes from its pins 11–13, which are tied to GND.

## Pi 3B+ as the primary target

- Its Cortex-A53 at 1.4 GHz with 1 GB RAM gives less DSP headroom than the Pi 4. Size the synth voice count on the 3B+.
- USB is DWHCI behind the LAN7515 hub. Pi 3 builds enable `USE_USB_FIQ` (in `scripts/build.sh`). How many USB MIDI packets it drops is a main-path risk.
- USB MIDI gadget mode is impossible: the micro-USB port only supplies power. Circle's USB audio input works only on the Pi 4 and 5.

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

1. [x] **Board ID and pin map.** Denki Oto shieldXL; pin map from the KiCad sources is in `firmware/config.h`.
2. [ ] **Audio spike (Pi 3B+).** Run CS4270 init, an I2S slave in TXRX mode and a line-in → line-out loopback, then a Float32 test tone. Measure latency at several chunk sizes. *This is the current firmware.*
3. [ ] **UI spike.** Run the SSD1322 driver, encoders and keys, and show the log on screen.
4. [ ] **MIDI I/O.** Bring up `uart0` TRS MIDI and USB MIDI host on core 0, with the multi-core queues. Then repeat steps 2–4 on a Pi 4.
5. [ ] **Recorder and sequencer.** Clock, recording, playback, routing and power-safe persistence.
6. [ ] **Synth engine.** Polyphonic voices on core 2, sized for the 3B+.
7. [ ] **Later, each with its own feasibility check:** Pi 5, Pi 4 USB-C MIDI gadget mode, Pi 4 USB audio, MIDI-CI Property Exchange.

## Open questions

- Does Circle's I2S slave framing match the CS4270's master output (BCLK ratio, 24-bit alignment)?
- Which column offset does the NHD panel use inside the SSD1322 RAM (the driver defaults to 28), and are the 180° remap values right?
- How many USB MIDI packets does a Pi 3 (DWHCI) drop under load?
- Does a Pi 5 support slave-mode I2S input, and does it fit and power acceptably on the shield?
