# Architecture

The source of record for design decisions is the [project journal](https://app.workjournal.pro/public/eef3496cfe8f), entry `wj:openaudiotools.enginornium#1` ("Define Enginornium bare-metal shieldXL architecture"). This file is a working summary for contributors.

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
2. [ ] **Audio spike (Pi 3B+).** Run CS4270 init, an I2S slave in TXRX mode and a line-in → line-out loopback, then a Float32 test tone. Measure latency at several chunk sizes. The loopback works on hardware.
3. [ ] **UI spike.** Run the SSD1322 driver, encoders and keys, and show the log on screen.
4. [ ] **MIDI I/O.** Bring up `uart0` TRS MIDI and USB MIDI host on core 0 (both done on the 3B+), then the multi-core queues. Then repeat steps 2–4 on a Pi 4.
   - *Confirmed on hardware (2026-12-01, Pi 3B+):* TRS MIDI on `uart0` at 31250 baud with byte-for-byte thru (TRS In → TRS Out) and a monitor view on the OLED (counters plus the last six messages; K1 switches to the controls view). `CMIDIParser` handles running status, real-time bytes inside messages, and SysEx.
   - Loop test from a PC: `scripts/midi-echo-test.sh <port>` sends patterns through a USB MIDI interface into TRS In and checks what comes back from TRS Out. From WSL, attach the interface with `usbipd attach --wsl`; your user needs to be in the `audio` group. With a CME H12MIDI Pro on its TRS jack 6 (USB port 6, `hw:0,0,5`), all 8 patterns pass. The USB leg expands running status and moves real-time bytes out of the message they interrupted. Clock (F8) reaches the shield: the monitor counted all 6 sent, with no UART errors. The H12 drops clock and active sensing (FE) on the way back to the PC.
   - Host log: `scripts/midi-log.py <port> [file]` writes one timestamped line per message that comes back from TRS Out.
   - Event log, off by default (`config.h`): Circle's log messages and UART errors, timestamped in seconds since boot. `LOG_MIDI` adds every received MIDI message (clock and active sensing included). `CEventLog` formats each line once and hands it to the enabled outputs, each with its own 32 KB buffer:
     - SD card (`SD_LOG_DRIVE`, *confirmed on hardware, 2026-12-02*): a new `SD:/logs/NNNN.log` per boot, written at most every 2 s or per 4 KB from the core 0 loop. A write blocks that loop for a few ms, or longer if the card stalls, which delays thru and can cause audio dropouts, so it's for bring-up only.
     - Network (`NET_LOG_SERVER`, *confirmed on hardware, 2026-12-02*): UDP datagrams to a PC; receive them with `scripts/netlog.py`. The Pi gets its address by DHCP; boot does not wait for it, and lines logged before DHCP binds (about 4 s after start) are sent once it does. Circle's network stack runs as cooperative tasks, so the main loop calls `CScheduler::Yield()` each pass. Its code is only linked in when `NET_LOG_SERVER` is set (the image grows from 344 KB to 420 KB).
     - From WSL in mirrored networking mode, the Hyper-V firewall blocks inbound traffic by default. Allow the port with `New-NetFirewallHyperVRule -Name EnginorniumNetlog -DisplayName "Enginornium netlog" -Direction Inbound -VMCreatorId '{40E0AC32-46A5-438A-A0B2-2B479E8F2E90}' -Protocol UDP -LocalPorts 5140` (admin PowerShell).
     - Circle's log messages are stamped when they are copied into the log, so the boot messages all share one time.
   - USB MIDI host (*confirmed on hardware, 2026-12-02, Pi 3B+*): `CUSBMIDIPort` uses the first class-compliant USB MIDI device (`umidi1`), plugged in or out at any time (plug and play checked every 50 ms). The USB completion interrupt copies packets into a lock-free ring buffer, and the core 0 loop reads them. `SendPlainMIDI()` blocks for one USB transfer (about 1 ms), so messages from one loop pass are sent together.
   - Tested with a CME U6MIDI Pro (three ports) between the Pi and H12 jack 2 (`hw:0,0,1`). Receive: all 30 test messages arrive once each. Send: K2 sends a 26-message test burst, and both bursts arrived complete, with real-time bytes moved ahead by the U6MIDI Pro or the H12.
   - The U6MIDI Pro sends its one connected TRS input on USB cables 0, 1 and 2 at once (probably its default routing), so every message arrived three times. `USB_MIDI_CABLE_MASK` in `config.h` selects the cables to accept (default: cable 0 only). The router should treat cables as separate ports.
   - The USB echo (everything received over USB is sent back, now replaced by the router) was off by default, and K3 toggled it. With the U6MIDI Pro's TRS in and out both on H12 jack 2, the echo looped forever. The H12 does not route IN 2 back to OUT 2 (a later K2 burst did not come back), so the return path was probably the U6MIDI Pro's own routing.
   - MIDI view: line 1 (`T: U: e:`) shows the bytes received on TRS and USB, and UART errors plus dropped messages. Line 2 shows the USB state (`---` no device, `usb` connected, `rte` USB routes on). Message lines start with `T` (TRS) or the USB cable number; a K2 send adds a `> K2 burst 76B sent` line. E1 scrolls a 64-message history.
   - USB MIDI with network logging on (*confirmed on hardware, 2026-12-02*): 300 messages received over USB, each also sent as a log datagram through the LAN7515 on the same USB bus, all arrived once and in order; two K2 bursts sent meanwhile arrived complete.
   - *Unverified:* Pi 4 (xHCI), and USB MIDI timing under heavier load.
   - MIDI router (*confirmed on hardware, 2026-12-02, Pi 3B+*): TRS and USB cables 0–15 are separate ports (`MIDI_PORT_TRS`, `MIDI_PORT_USB (n)` in `config.h`). `CMIDIRouter` parses each source with its own `CMIDIParser` and sends every complete message to the destinations of its routes, so two sources never interleave on one output. It does no I/O: `CMIDIOutputs` is its sink, so the router can move to core 1 later with a queue in between.
     - Routes are `{source, destination}` pairs in `config.h`. `MIDI_ROUTES` are on from boot (TRS → TRS, replacing the byte-for-byte thru). `MIDI_ROUTES_USB` (USB cable 0 → TRS, TRS → USB cable 0) are toggled with K3, off at boot, because an external thru back into a device makes them loop. K3 replaces the old USB echo. The MIDI view shows `rte` while they are on.
     - TRS Out uses running status. A message goes into the UART's 2 KB transmit buffer only if it fits whole; otherwise it is dropped. USB messages are collected per cable and sent once per loop pass.
     - SysEx is buffered per source and routed only when complete and at most `MIDI_SYSEX_MAX` (1024) bytes long. Aborted or longer SysEx is dropped. Real-time bytes go out at once, ahead of the message they interrupted.
     - Dropped messages are added to the `e` counter on the MIDI view and logged (`midi dropped: …`).
     - `USB_MIDI_CABLE_MASK` still selects which cables are read at all.
     - Tested with the shield's TRS on H12 jack 6 and the U6MIDI Pro (USB) on H12 jack 2: `scripts/midi-echo-test.sh hw:0,0,5` passes all 8 patterns through TRS → TRS. With K3 on, USB cable 0 → TRS and TRS → USB cable 0 both pass notes, CC, program change and SysEx. Merge: 50 notes into TRS In and 50 CCs into USB cable 0 sent at the same time all came out of TRS Out complete and in order per source, interleaved message by message, none malformed. Messages sent into the U6MIDI Pro also come back on its own TRS Out (probably its internal thru), so keep USB → USB routes off with this device.
   - Thru latency (*confirmed on hardware, 2026-12-02*): OLED frames go out by DMA (`CSPIMasterDMA`, circle-ssd1322 `StartWriteFrame()`), so redraws no longer hold up MIDI. In a 16-note burst the largest gap between processed messages dropped from 6.7 ms (polled SPI) to 1.28 ms. What's left is the UART: Circle interrupts after 4 received bytes (4 × 0.32 ms), or after the receive timeout (about 1 ms) for a shorter message.
5. [ ] **Recorder and sequencer.** Clock, recording, playback, routing and power-safe persistence.
6. [ ] **Synth engine.** Polyphonic voices on core 2, sized for the 3B+.
7. [ ] **Later, each with its own feasibility check:** Pi 5, Pi 4 USB-C MIDI gadget mode, Pi 4 USB audio, MIDI-CI Property Exchange.

## Open questions

- Does Circle's I2S slave framing match the CS4270's master output (BCLK ratio, 24-bit alignment)?
- Which column offset does the NHD panel use inside the SSD1322 RAM (the driver defaults to 28), and are the 180° remap values right?
- How many USB MIDI packets does a Pi 3 (DWHCI) drop under load?
- Does a Pi 5 support slave-mode I2S input, and does it fit and power acceptably on the shield?
