#!/usr/bin/env bash
# Exercise the installed export libraries through the real DISC firmware loader
# under QEMU, without requiring the screen, DAC, or FiiO decoder.
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=$(realpath "${SDK_ROOT:-../disc-sdk}")
deps=$(realpath "${EXPORT_DEPS:-dist/export-deps}")
root=$(realpath "${DISC_ROOTFS:?Set DISC_ROOTFS to the extracted V2.73 rootfs}")
qemu=${QEMU_MIPSEL:-qemu-mipsel}
package=$(realpath "${1:-dist/Trainer-Plus-TF.zip}")
test -e "$root/lib/ld-linux-mipsn8.so.1"
work=$(mktemp -d "$PWD/dist/test-mips-export.XXXXXXXX")
unzip -q "$package" -d "$work"
app="$work/apps/trainer"
for so in libtrainerhq.so libmp3lame.so.0; do
    readelf -h "$app/$so" | grep -q nan2008 || { echo "$so has incorrect MIPS NaN ABI" >&2; exit 1; }
done
source="$PWD/fiio-disc-trainer/examples/trainer"
cc="$sdk/toolchain/bin/mips-linux-gnu-gcc"
cxx="$deps/toolchain/usr"
export LD_LIBRARY_PATH="$cxx/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
"$cc" -O2 -D_GNU_SOURCE -c "$source/export_loader.c" -o "$work/loader.o"
"$cc" -O2 -D_GNU_SOURCE -c "$source/export_path.c" -o "$work/path.o"
"$cc" -B"$cxx/lib/gcc-cross/mipsel-linux-gnu/8/" -isystem "$cxx/mipsel-linux-gnu/include/c++/8" -isystem "$cxx/mipsel-linux-gnu/include/c++/8/mipsel-linux-gnu" -std=c++11 -O2 -fno-exceptions -fno-rtti -c "$source/test_export.cpp" -o "$work/test.o"
# Match the production executable's SDK ABI and firmware interpreter.
"$cc" -no-pie -Wl,--dynamic-linker=/lib/ld-linux-mipsn8.so.1 -Wl,-rpath,'$ORIGIN' "$work/"{loader,path,test}.o -ldl -lm -o "$app/hq-test"
mkdir "$work/output"
# Do not add the app directory to LD_LIBRARY_PATH: exercise the actual RUNPATH.
(cd "$work/output" && env -u LD_LIBRARY_PATH "$qemu" -L "$root" "$app/hq-test")
if command -v ffmpeg >/dev/null; then
    python3 scripts/test-export.py "$work/output/kuku+2x75%.mp3" "$work/output"/kuku{+12,-12}x{25,400}%.mp3 "$work/output"/kuku{+2.25x75,-0.25x100,+12.50x400,-12.50x25}%.mp3
fi
echo "Firmware-loader export regression passed: $work"
