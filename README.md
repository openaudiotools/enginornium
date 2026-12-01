# Enginornium

[![Enginornium](https://img.shields.io/endpoint?url=https%3A%2F%2Fapi.workjournal.pro%2Fv1%2Fpublic%2Feef3496cfe8f%2Fbadge)](https://app.workjournal.pro/public/eef3496cfe8f)

Enginornium is a bare-metal alternative firmware for the **shieldXL** ([okyeron/shieldXL](https://github.com/okyeron/shieldXL), sold as a kit by [Denki Oto](https://denki-oto.com/products/shieldxl-diy-norns-synthesizer-kit)), built on [Circle](https://github.com/rsta2/circle) (C++, AArch64). It aims for instant boot, deterministic MIDI timing and a self-contained DAWless hub: MIDI router, multi-track recorder/sequencer and a simple built-in synth.

- **Primary target:** Raspberry Pi 3B+ (`kernel8.img`), the Pi on our shieldXL.
- **Secondary:** Raspberry Pi 4 (`kernel8-rpi4.img`). One SD card works for both.
- **Later:** Raspberry Pi 5. This is an open question, because slave-clocked I2S input on the Pi 5 is unconfirmed.

> **Status: early bring-up.** On a Pi 3B+, confirmed on hardware: line-in to line-out audio loopback through the CS4270, the OLED and controls, TRS MIDI, USB MIDI host, and a MIDI router that merges TRS and USB messages. Nothing has been tested on the Pi 4 yet.

## Development journal

Design decisions, hardware test results and dead ends are recorded in the public [Enginornium development journal](https://app.workjournal.pro/public/eef3496cfe8f). Entry #1 is the design record; [`docs/architecture.md`](docs/architecture.md) summarises it.

## Repositories

| Repo | What |
| --- | --- |
| [`enginornium`](https://github.com/openaudiotools/enginornium) | This firmware |
| [`circle-cs4270`](https://github.com/openaudiotools/circle-cs4270) | CS4270 codec control driver for Circle (submodule in `libs/`) |
| [`circle-ssd1322`](https://github.com/openaudiotools/circle-ssd1322) | SSD1322 grayscale OLED driver for Circle (submodule in `libs/`) |
| [`rsta2/circle`](https://github.com/rsta2/circle) | Circle, pinned to a release tag (submodule in `extern/`) |

The drivers live in their own repos so other Circle projects can use them without Enginornium.

## Building

```sh
git clone --recursive https://github.com/openaudiotools/enginornium.git
cd enginornium
scripts/get-toolchain.sh        # Arm GNU aarch64-none-elf 13.3 into ./toolchain (Linux x86_64)
scripts/build.sh 3              # Pi 3B+ -> out/sdcard/kernel8.img
scripts/build.sh 4              # Pi 4   -> out/sdcard/kernel8-rpi4.img
scripts/build.sh all            # both
scripts/build.sh sdcard         # both, plus Raspberry Pi boot files and config.txt
```

Everything ends up in `out/sdcard/`. After the first `sdcard` build, copy the whole folder to a FAT32 microSD card; after that, `3` or `4` only refreshes the kernel image you need to copy. During bring-up the log goes to **HDMI**, because `uart0` carries TRS MIDI.

Circle keeps one build configuration per tree, so switching between Pi models rebuilds Circle. That takes about a minute.

## Layout

```
firmware/        kernel and app code; config.h holds the board pin map
libs/            driver submodules (circle-cs4270, circle-ssd1322)
extern/circle    Circle submodule
scripts/         toolchain download and build
docs/            architecture and bring-up plan
```

## Design

See [docs/architecture.md](docs/architecture.md). In short:

- **Core 0 owns all I/O.** Circle handles every interrupt and driver callback on core 0.
- **Cores 1–3 compute:** MIDI/sequencer, synth DSP and UI rendering. They exchange data with core 0 through lock-free queues.
- **Bring-up order follows risk.** The codec loopback comes first, because the CS4270 has no known-working Circle precedent.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE).
