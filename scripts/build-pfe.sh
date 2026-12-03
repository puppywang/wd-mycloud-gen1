#!/usr/bin/env bash
# Build the out-of-tree PFE (onboard gigabit) driver against the kernel
# built by build-kernel.sh:
#   out/pfe.ko
# The vendor PE firmware ({class,tmu,util}_c2000.elf, -> /lib/firmware on the
# device) is not redistributed in this repository. If PFE_FW_DIR (default:
# private/firmware) holds it, it is checked and staged to out/firmware/.
set -euo pipefail
. "$(dirname "$0")/env.sh"

[ -f "$KERNEL_OBJ/Module.symvers" ] || { echo "!! run scripts/build-kernel.sh first"; exit 1; }

# Build from a copy so the source tree stays clean.
rm -rf "$BUILD_DIR/pfe"
cp -a "$ROOT/pfe" "$BUILD_DIR/pfe"
make -C "$KERNEL_OBJ" ARCH=arm CROSS_COMPILE="$CROSS_COMPILE" -j"$JOBS" \
	M="$BUILD_DIR/pfe/pfe_ctrl" modules

cp "$BUILD_DIR/pfe/pfe_ctrl/pfe.ko" "$OUT_DIR/pfe.ko"

# Optional: stage the vendor firmware if available locally.
PFE_FW_DIR=${PFE_FW_DIR:-$ROOT/private/firmware}
if ls "$PFE_FW_DIR"/*_c2000.elf >/dev/null 2>&1; then
	(cd "$PFE_FW_DIR" && sha256sum -c - <<-'EOF'
	e1253a788d166acdbbafe050dd82b1e56f09bcd214a33945e089a44e39c883fa  class_c2000.elf
	63b337a8325122d77e0190022a5d1caf5941eb7fd3c4dcc03c51859b132c97ef  tmu_c2000.elf
	5fb4ebae7f2592f14065d8413ca9d0a498cbb55cc30e90cd4b1294f2e7790f4d  util_c2000.elf
	EOF
	)
	mkdir -p "$OUT_DIR/firmware"
	cp "$PFE_FW_DIR"/*_c2000.elf "$OUT_DIR/firmware/"
else
	echo ">> PFE firmware not staged (not in $PFE_FW_DIR); see pfe/FIRMWARE.md"
fi

KREL=$(make -C "$KERNEL_OBJ" -s kernelrelease)
VERMAGIC=$(modinfo -F vermagic "$OUT_DIR/pfe.ko")
echo ">> pfe.ko vermagic: $VERMAGIC"
case "$VERMAGIC" in
"$KREL "*) ;;
*) echo "!! vermagic does not match kernel release $KREL"; exit 1 ;;
esac
