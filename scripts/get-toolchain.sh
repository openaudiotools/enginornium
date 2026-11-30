#!/usr/bin/env bash
#
# Download the Arm GNU bare-metal AArch64 toolchain into ./toolchain
# (the version Circle recommends; Linux x86_64 hosts).
#
set -euo pipefail

VERSION="13.3.rel1"
NAME="arm-gnu-toolchain-${VERSION}-x86_64-aarch64-none-elf"
URL="https://developer.arm.com/-/media/Files/downloads/gnu/${VERSION}/binrel/${NAME}.tar.xz"

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEST="$ROOT/toolchain"

if [[ -x "$DEST/bin/aarch64-none-elf-g++" ]]; then
	echo "Toolchain already present in $DEST"
	exit 0
fi

mkdir -p "$DEST"
echo "Downloading $NAME ..."
curl -fsSL "$URL" | tar -xJ -C "$DEST" --strip-components=1
"$DEST/bin/aarch64-none-elf-g++" --version | head -1
