# Shared settings for the build scripts. Source it; do not execute.
# Every value can be overridden from the environment.

ROOT=${ROOT:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}
BUILD_DIR=${BUILD_DIR:-$ROOT/build}
OUT_DIR=${OUT_DIR:-$ROOT/out}
JOBS=${JOBS:-$(nproc)}

# --- Linux 6.2 (Bonstra LS1024A tree) ---------------------------------------
KERNEL_REPO=${KERNEL_REPO:-https://github.com/Bonstra/linux-ls1024a}
KERNEL_COMMIT=${KERNEL_COMMIT:-d751daba2d8521c9b238e210dbfca94c569a282f}
KERNEL_CONFIG=${KERNEL_CONFIG:-$ROOT/configs/kernel-6.2-wdmycloud.config}
KERNEL_DTB=${KERNEL_DTB:-ls1024a-wdmycloud.dtb}
KERNEL_SRC=${KERNEL_SRC:-$BUILD_DIR/linux}
KERNEL_OBJ=${KERNEL_OBJ:-$BUILD_DIR/linux-obj}
# Ubuntu 24.04 gcc-arm-linux-gnueabihf (GCC 13.3), same as the deployed kernel.
CROSS_COMPILE=${CROSS_COMPILE:-arm-linux-gnueabihf-}

# Legacy uImage consumed by barebox `bootm` (see bootenv/boot_sata).
UIMAGE_NAME=${UIMAGE_NAME:-Linux-6.2-wd-pfe}
UIMAGE_ADDR=${UIMAGE_ADDR:-0x00008000}
# boot_sata reads 0x5800 sectors (11 MiB) into a 12 MiB window at 0x05008000.
UIMAGE_MAX_BYTES=${UIMAGE_MAX_BYTES:-11534336}

# --- barebox / uloader (WD GPL barebox-2011.06.0) ---------------------------
# barebox 2011 does not build with modern GCC; use the Linaro GCC 4.7 release
# it was built with on the builder (32-bit x86 host binaries: needs libc6:i386).
LINARO_URL=${LINARO_URL:-https://launchpad.net/linaro-toolchain-binaries/trunk/2013.01/+download/gcc-linaro-arm-linux-gnueabihf-4.7-2013.01-20130125_linux.tar.bz2}
LINARO_SHA256=${LINARO_SHA256:-b32daf2a55a6b0b54798e79e4c250fad8ef31f7a2e920a6f6f0d0321cf9b0f46}
LINARO_DIR=${LINARO_DIR:-$BUILD_DIR/toolchain/gcc-linaro-arm-linux-gnueabihf-4.7-2013.01-20130125_linux}
BAREBOX_CROSS_COMPILE=${BAREBOX_CROSS_COMPILE:-arm-linux-gnueabihf-}
