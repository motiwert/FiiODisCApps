#!/usr/bin/env bash
# Verify the visualization DSP and PCM capture on MIPS under the DISC loader.
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=$(realpath "${SDK_ROOT:-../disc-sdk}")
root=$(realpath "${DISC_ROOTFS:?Set DISC_ROOTFS to the extracted V2.73 rootfs}")
qemu=${QEMU_MIPSEL:-qemu-mipsel}
test -e "$root/lib/ld-linux-mipsn8.so.1"
mkdir -p dist
work=$(mktemp -d "$PWD/dist/test-mips-vis.XXXXXXXX")
if [[ -n ${EXPORT_DEPS:-} ]]; then
    export LD_LIBRARY_PATH="$EXPORT_DEPS/toolchain/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
"$sdk/toolchain/bin/mips-linux-gnu-gcc" -O2 -pthread -no-pie \
    -Wl,--dynamic-linker=/lib/ld-linux-mipsn8.so.1 \
    fiio-disc-plasma/examples/plasma/test_visualizer.c -lm -o "$work/visualizer"
env -u LD_LIBRARY_PATH "$qemu" -L "$root" "$work/visualizer"
