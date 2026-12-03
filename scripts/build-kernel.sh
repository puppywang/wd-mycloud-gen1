#!/usr/bin/env bash
# Build the Linux 6.2 kernel for WD My Cloud Gen1:
#   out/uImage            legacy uImage (zImage + appended DTB) for barebox
#   out/zImage, out/*.dtb raw pieces
#   out/modules-<krel>.tar.gz   /lib/modules/<krel> tree
#   out/kernel.release, out/kernel.config
set -euo pipefail
. "$(dirname "$0")/env.sh"

mkdir -p "$BUILD_DIR" "$OUT_DIR"

# 1. Fetch the pinned upstream commit (shallow) and reset tracked files.
if [ ! -d "$KERNEL_SRC/.git" ]; then
	git init -q "$KERNEL_SRC"
	git -C "$KERNEL_SRC" remote add origin "$KERNEL_REPO"
fi
if ! git -C "$KERNEL_SRC" cat-file -e "$KERNEL_COMMIT^{commit}" 2>/dev/null; then
	git -C "$KERNEL_SRC" fetch -q --depth 1 origin "$KERNEL_COMMIT"
fi
git -C "$KERNEL_SRC" -c advice.detachedHead=false checkout -q -f "$KERNEL_COMMIT"
rm -f "$KERNEL_SRC/arch/arm/boot/dts/ls1024a-wdmycloud.dts"

# 2. Apply our patches with `git apply` (not `am`): leaving the tree "dirty"
#    reproduces the deployed release string 6.2.0-gd751daba2d85-dirty, so
#    modules built here load on the running kernel and vice versa.
for p in "$ROOT"/patches/kernel/*.patch; do
	echo ">> applying $(basename "$p")"
	git -C "$KERNEL_SRC" apply --whitespace=nowarn "$p"
done

# 3. Configure + build out of tree.
KMAKE=(make -C "$KERNEL_SRC" O="$KERNEL_OBJ" ARCH=arm CROSS_COMPILE="$CROSS_COMPILE" -j"$JOBS")
if command -v ccache >/dev/null 2>&1 && [ "${USE_CCACHE:-1}" = 1 ]; then
	KMAKE+=(CC="ccache ${CROSS_COMPILE}gcc")
fi
mkdir -p "$KERNEL_OBJ"
cp "$KERNEL_CONFIG" "$KERNEL_OBJ/.config"
"${KMAKE[@]}" olddefconfig
grep -v '^#' "$KERNEL_CONFIG" | grep . > "$BUILD_DIR/config.want" || true
grep -v '^#' "$KERNEL_OBJ/.config" | grep . > "$BUILD_DIR/config.got" || true
if ! cmp -s "$BUILD_DIR/config.want" "$BUILD_DIR/config.got"; then
	echo "!! olddefconfig changed the config (different compiler version?):"
	diff "$BUILD_DIR/config.want" "$BUILD_DIR/config.got" || true
	[ "${STRICT_CONFIG:-1}" = 1 ] && { echo "!! set STRICT_CONFIG=0 to continue anyway"; exit 1; }
fi
"${KMAKE[@]}" zImage modules dtbs

KREL=$("${KMAKE[@]}" -s kernelrelease)
echo ">> kernel release: $KREL"

# 4. uImage = legacy header around zImage with the board DTB appended
#    (CONFIG_ARM_APPENDED_DTB=y), loaded/entered at 0x8000.
ZIMG="$KERNEL_OBJ/arch/arm/boot/zImage"
DTB="$KERNEL_OBJ/arch/arm/boot/dts/$KERNEL_DTB"
cp "$ZIMG" "$OUT_DIR/zImage"
cp "$DTB" "$OUT_DIR/$KERNEL_DTB"
cat "$ZIMG" "$DTB" > "$BUILD_DIR/zImage-dtb"
mkimage -A arm -O linux -T kernel -C none -a "$UIMAGE_ADDR" -e "$UIMAGE_ADDR" \
	-n "$UIMAGE_NAME" -d "$BUILD_DIR/zImage-dtb" "$OUT_DIR/uImage"
size=$(stat -c %s "$OUT_DIR/uImage")
echo ">> uImage: $size bytes (limit $UIMAGE_MAX_BYTES)"
if [ "$size" -gt "$UIMAGE_MAX_BYTES" ]; then
	echo "!! uImage exceeds what bootenv/boot_sata loads (0x5800 sectors)."
	echo "!! Raise the sector count and the 12M addpart window first."
	exit 1
fi

# 5. Modules tree.
rm -rf "$BUILD_DIR/modroot"
"${KMAKE[@]}" modules_install INSTALL_MOD_PATH="$BUILD_DIR/modroot" INSTALL_MOD_STRIP=1 >/dev/null
rm -f "$BUILD_DIR/modroot/lib/modules/$KREL/build" "$BUILD_DIR/modroot/lib/modules/$KREL/source"
tar -C "$BUILD_DIR/modroot" --owner=0 --group=0 -czf "$OUT_DIR/modules-$KREL.tar.gz" lib/modules

echo "$KREL" > "$OUT_DIR/kernel.release"
cp "$KERNEL_OBJ/.config" "$OUT_DIR/kernel.config"
echo ">> done: $OUT_DIR"
