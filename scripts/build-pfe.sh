#!/usr/bin/env bash
# Build the out-of-tree PFE (onboard gigabit) driver against the kernel
# built by build-kernel.sh, and stage it with its PE firmware:
#   out/pfe.ko
#   out/firmware/{class,tmu,util}_c2000.elf   -> /lib/firmware on the device
set -euo pipefail
. "$(dirname "$0")/env.sh"

[ -f "$KERNEL_OBJ/Module.symvers" ] || { echo "!! run scripts/build-kernel.sh first"; exit 1; }

# Build from a copy so the source tree stays clean.
rm -rf "$BUILD_DIR/pfe"
cp -a "$ROOT/pfe" "$BUILD_DIR/pfe"
make -C "$KERNEL_OBJ" ARCH=arm CROSS_COMPILE="$CROSS_COMPILE" -j"$JOBS" \
	M="$BUILD_DIR/pfe/pfe_ctrl" modules

mkdir -p "$OUT_DIR/firmware"
cp "$BUILD_DIR/pfe/pfe_ctrl/pfe.ko" "$OUT_DIR/pfe.ko"
cp "$ROOT"/pfe/pfe/firmware/*_c2000.elf "$OUT_DIR/firmware/"

KREL=$(make -C "$KERNEL_OBJ" -s kernelrelease)
VERMAGIC=$(modinfo -F vermagic "$OUT_DIR/pfe.ko")
echo ">> pfe.ko vermagic: $VERMAGIC"
case "$VERMAGIC" in
"$KREL "*) ;;
*) echo "!! vermagic does not match kernel release $KREL"; exit 1 ;;
esac
