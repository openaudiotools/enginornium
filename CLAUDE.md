# Enginornium

A bare-metal Circle (C++, AArch64) firmware for the shieldXL (Denki Oto kit, okyeron/shieldXL) on a Raspberry Pi 3B+ (primary) and Pi 4 (secondary). The design record is the workjournal entry `wj:openaudiotools.enginornium#1`; `docs/architecture.md` summarises it.

## Build

- `scripts/get-toolchain.sh` once, then `scripts/build.sh 3` for the 3B+ (or `4`, `all`, `sdcard`). Everything lands in `out/sdcard/` (images, plus boot files after `sdcard`).
- Switching Pi models reconfigures Circle and rebuilds it from scratch (`extern/circle/Config.mk` is per tree).

## Rules

- **Core 0 owns all I/O.** Never call driver or sound-device methods from cores 1–3. The only exceptions are `Write()`/`Read()` and the status getters on the sound device. Other cores talk to core 0 through lock-free queues.
- `uart0` is TRS MIDI, so there is no serial console. Log to HDMI (bring-up), the OLED, or SD.
- Board GPIOs live only in `firmware/config.h`. They come from the okyeron/shieldXL KiCad sources; the PCB file is the source of truth, not the stock norns (CM3) pinout.
- Reusable drivers belong in `libs/circle-*` (separate repos, git submodules), not in `firmware/`. Commit changes in the submodule's repo first, then bump the submodule pointer here.
- Mark anything not yet tested on hardware as unverified in comments and docs.
- Code style follows Circle: tabs, `CClassName`, `m_` members, Hungarian prefixes (`n`, `p`, `b`, `uc`), `boolean`/`TRUE`/`FALSE`.
