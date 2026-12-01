#!/usr/bin/env bash
#
# Build Enginornium for one Raspberry Pi model.
#
#   scripts/build.sh 3          # Pi 3B+ (primary) -> out/sdcard/kernel8.img
#   scripts/build.sh 4          # Pi 4             -> out/sdcard/kernel8-rpi4.img
#   scripts/build.sh all        # both
#   scripts/build.sh sdcard     # both, plus boot files and config.txt
#
# Everything lands in out/sdcard/, so that one folder is what goes on the card.
#
# Circle's Config.mk is per tree, so switching models rebuilds Circle.
# Toolchain: aarch64-none-elf-* on PATH, or run scripts/get-toolchain.sh.
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CIRCLE="$ROOT/extern/circle"
OUT="$ROOT/out/sdcard"
JOBS="${JOBS:-$(nproc)}"
PREFIX="aarch64-none-elf-"

if [[ -d "$ROOT/toolchain/bin" ]]; then
	export PATH="$ROOT/toolchain/bin:$PATH"
fi

if ! command -v "${PREFIX}g++" >/dev/null; then
	echo "error: ${PREFIX}g++ not found; run scripts/get-toolchain.sh" >&2
	exit 1
fi

if [[ ! -f "$CIRCLE/Rules.mk" ]]; then
	git -C "$ROOT" submodule update --init --recursive
fi

build_model() {
	local model="$1"
	echo "=== Building for Raspberry Pi $model ==="

	local defines=()
	if [[ "$model" -le 3 ]]; then
		defines+=(-d USE_USB_FIQ)	# DWHCI: FIQ improves USB MIDI reliability
	fi

	(cd "$CIRCLE" && ./configure -r "$model" -p "$PREFIX" --multicore "${defines[@]}" -f >/dev/null)

	(cd "$CIRCLE" && ./makeall clean >/dev/null && ./makeall -j"$JOBS")
	for addon in fatfs SDCard; do
		make -C "$CIRCLE/addon/$addon" clean >/dev/null
		make -C "$CIRCLE/addon/$addon" -j"$JOBS"
	done

	for lib in circle-cs4270 circle-ssd1322; do
		make -C "$ROOT/libs/$lib" CIRCLEHOME="$CIRCLE" clean >/dev/null
		make -C "$ROOT/libs/$lib" CIRCLEHOME="$CIRCLE" -j"$JOBS"
	done

	make -C "$ROOT/firmware" clean >/dev/null
	make -C "$ROOT/firmware" -j"$JOBS"

	mkdir -p "$OUT"
	rm -f "$ROOT"/out/kernel8*.img		# left over from the old layout
	cp "$ROOT"/firmware/kernel8*.img "$OUT/"
}

MODEL="${1:-3}"

case "$MODEL" in
	3|4)
		build_model "$MODEL"
		;;
	all)
		build_model 3
		build_model 4
		;;
	sdcard)
		build_model 3
		build_model 4
		make -C "$CIRCLE/boot" armstub64

		# Raspberry Pi firmware, at the revision Circle's boot/Makefile pins
		# (fetched with curl, since that Makefile needs wget)
		local_rev=$(sed -n 's/^FIRMWARE ?= *//p' "$CIRCLE/boot/Makefile")
		base="https://github.com/raspberrypi/firmware/raw/$local_rev/boot"
		for file in bootcode.bin start.elf fixup.dat start4.elf fixup4.dat \
			    bcm2711-rpi-4-b.dtb LICENCE.broadcom; do
			curl -fsSL -o "$OUT/$file" "$base/$file"
		done
		cp "$CIRCLE/boot/armstub8-rpi4.bin" "$OUT/"
		cp "$CIRCLE/boot/config64.txt" "$OUT/config.txt"
		echo "Copy the contents of out/sdcard/ to a FAT32 microSD card."
		;;
	*)
		echo "usage: $0 [3|4|all|sdcard]" >&2
		exit 1
		;;
esac
