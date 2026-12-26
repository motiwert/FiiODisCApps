#!/usr/bin/env bash
# Run the synthetic decoder ABI probe with the DISC V2.73 runtime under QEMU.
# This validates MIPS execution with a mock decoder, not the proprietary decoder.
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=$(realpath "${SDK_ROOT:-../disc-sdk}")
root=$(realpath "${DISC_ROOTFS:?Set DISC_ROOTFS to the extracted V2.73 rootfs}")
qemu=${QEMU_MIPSEL:-qemu-mipsel}
mkdir -p dist
work=$(mktemp -d "$PWD/dist/test-mips-seek.XXXXXXXX")
"$sdk/toolchain/bin/mips-linux-gnu-gcc" -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -D_GNU_SOURCE -pthread -I"$sdk/include" -I"$sdk/third_party/fiio_decoder/include" \
    -no-pie -Wl,--dynamic-linker=/lib/ld-linux-mipsn8.so.1 \
    fiio-disc-trainer/examples/trainer/test_seek.c -ldl -lm -o "$work/probe"
env -u LD_LIBRARY_PATH "$qemu" -L "$root" "$work/probe"
