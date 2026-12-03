#!/usr/bin/env bash
# Build the barebox microloader (uloader, first stage in SPI flash @0x0) for
# WD My Cloud Gen1 (sequoia, M86261_NAS):
#   out/uloader-650.bin   stock clock profile CLK_CFG4 (ARM 650 MHz)
#   out/uloader-900.bin   CLK_CFG5 (ARM 900 MHz) + EXTPHY 25 MHz fix
# Usage: build-uloader.sh [650] [900]   (default: both)
set -euo pipefail
. "$(dirname "$0")/env.sh"

VARIANTS=("$@")
[ ${#VARIANTS[@]} -gt 0 ] || VARIANTS=(650 900)

# Linaro GCC 4.7 (barebox 2011.06 predates GCC 5+ support).
if [ ! -x "$LINARO_DIR/bin/${BAREBOX_CROSS_COMPILE}gcc" ]; then
	mkdir -p "$BUILD_DIR/toolchain"
	tarball="$BUILD_DIR/toolchain/$(basename "$LINARO_URL")"
	[ -f "$tarball" ] || curl -fL --retry 3 -o "$tarball" "$LINARO_URL"
	echo "$LINARO_SHA256  $tarball" | sha256sum -c -
	tar -C "$BUILD_DIR/toolchain" -xjf "$tarball"
fi
export PATH="$LINARO_DIR/bin:$PATH"
"${BAREBOX_CROSS_COMPILE}gcc" --version | head -1

mkdir -p "$OUT_DIR"
for v in "${VARIANTS[@]}"; do
	src="$BUILD_DIR/barebox-$v"
	rm -rf "$src"
	cp -a "$ROOT/barebox" "$src"
	case "$v" in
	650) ;;
	900) patch -d "$src" -p1 < "$ROOT/patches/barebox/0001-sequoia-select-CLK_CFG5-900MHz.patch" ;;
	*) echo "!! unknown variant $v"; exit 1 ;;
	esac
	BMAKE=(make -C "$src" ARCH=arm CROSS_COMPILE="$BAREBOX_CROSS_COMPILE")
	"${BMAKE[@]}" sequoia-uloader_defconfig
	# barebox.bin first: the uloader.bin rule does not depend on it.
	"${BMAKE[@]}" -j"$JOBS" barebox.bin
	"${BMAKE[@]}" uloader.bin
	cp "$src/uloader.bin" "$OUT_DIR/uloader-$v.bin"
	echo ">> uloader-$v.bin: $(stat -c %s "$OUT_DIR/uloader-$v.bin") bytes, sha256 $(sha256sum "$OUT_DIR/uloader-$v.bin" | cut -c1-16)"
done
