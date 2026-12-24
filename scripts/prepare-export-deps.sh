#!/usr/bin/env bash
# Set up the extra C++ compiler/runtime from the matching Debian cross GCC 8,
# then build a replaceable LAME shared library. The SDK checkout is untouched.
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=$(realpath "${SDK_ROOT:-../disc-sdk}")
dest=$(realpath -m "${EXPORT_DEPS:-$PWD/dist/export-deps}")
mkdir -p "$dest/toolchain" "$dest/downloads"
toolchain="$dest/toolchain"
packages='g++-8-mipsel-linux-gnu_8.3.0-2cross1_amd64.deb c95bd3699c67a05b2ec02b96197c77cb171eaf15189dec73c842a7e6255d9038
libstdc++-8-dev-mipsel-cross_8.3.0-2cross1_all.deb 03563613bd065e94d87703241e6df87928a01dcfbbd5de4ee427847060a0c921
libstdc++6-mipsel-cross_8.3.0-2cross1_all.deb 95826dcb7205a42d9799ed212db3e0bcee19f09b8a635f721ba3690019736116
libisl19_0.20-2_amd64.deb d51e27d3fcba9bd0fe5f3303b61d08ebbd1a3bc57c40d467338b34f5d4ee762f'
if [[ ! -f "$toolchain/usr/lib/gcc-cross/mipsel-linux-gnu/8/cc1plus" || ! -e "$toolchain/usr/mipsel-linux-gnu/lib/libstdc++.so.6" || ! -e "$toolchain/usr/lib/x86_64-linux-gnu/libisl.so.19" ]]; then
    while read -r file hash; do
        pkg="$dest/downloads/$file"
        if [[ ! -f "$pkg" ]]; then
            if [[ $file == libisl* ]]; then
                curl -fL --retry 2 "https://archive.debian.org/debian/pool/main/i/isl/$file" -o "$pkg"
            else
                curl -fL --retry 2 "https://archive.debian.org/debian/pool/main/g/gcc-8-cross/$file" -o "$pkg"
            fi
        fi
        echo "$hash  $pkg" | sha256sum -c -
        dpkg-deb -x "$pkg" "$toolchain"
    done <<< "$packages"
fi
# Link against the exact firmware runtime, not Debian's versioned C++ ABI.
# Only the app and LAME are packaged; these two libraries stay on the device.
mkdir -p "$dest/runtime"
while read -r file remote hash; do
    target="$dest/runtime/$file"
    if [[ ! -f "$target" ]]; then
        if [[ -n ${DISC_ROOTFS:-} ]]; then
            cp "$DISC_ROOTFS/$remote" "$target"
        else
            curl -fL --retry 2 "https://raw.githubusercontent.com/linuxct/snowsky-disc-firmware-archive/2.73/$remote" -o "$target"
        fi
    fi
    echo "$hash  $target" | sha256sum -c -
done <<'RUNTIME'
libstdc++.so.6 usr/lib/libstdc++.so.6.0.24 ce068c71a20dc1b8026a951c2e7be210fe218910833cdedd84d276feac791733
libgcc_s.so.1 lib/libgcc_s.so.1 621cbfd53bd4349ab0ce2cd426f0db7c51f4db515e4bd37b7514f3894c39fa54
RUNTIME
export LD_LIBRARY_PATH="$toolchain/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
# The SDK headers are for the same o32 hard-float ABI, but Debian ships
# only the legacy NaN variant's list of unimplemented libc calls. NaN
# encoding does not change these declarations. Supply the matching stub
# list outside the SDK, so GCC can compile real IEEE-754-2008 objects.
mkdir -p "$dest/nan2008-headers/gnu"
cp "$sdk/toolchain/usr/mipsel-linux-gnu/include/gnu/stubs-o32_hard.h" "$dest/nan2008-headers/gnu/stubs-o32_hard_2008.h"
# The firmware loader silently skips legacy-NaN DSOs. Invalidate older
# cached LAME binaries rather than reusing them.
if [[ ! -f "$dest/libmp3lame.so.0" ]] || ! readelf -h "$dest/libmp3lame.so.0" | grep -q 'nan2008'; then
    source="$PWD/fiio-disc-trainer/examples/trainer/vendor/lame-3.100-source.tar.gz"
    work=$(mktemp -d "$dest/lame.XXXXXXXX")
    trap 'rm -rf "$work"' EXIT
    tar -xzf "$source" -C "$work" --strip-components=1
    (
        cd "$work"
        CC="$sdk/toolchain/bin/mips-linux-gnu-gcc" AR="$sdk/toolchain/bin/mips-linux-gnu-ar" RANLIB="$sdk/toolchain/bin/mips-linux-gnu-ranlib" STRIP="$sdk/toolchain/bin/mips-linux-gnu-strip" \
        ./configure --host=mipsel-linux-gnu --disable-frontend --disable-decoder --disable-gtktest --disable-nasm --enable-shared --disable-static --with-pic CFLAGS='-O2 -fPIC' >"$work/configure.log" 2>&1 || { cat "$work/configure.log"; exit 1; }
        make -j"${JOBS:-2}" -C libmp3lame CFLAGS="-O2 -fPIC -mnan=2008 -isystem $dest/nan2008-headers" >"$work/build.log" 2>&1 || { cat "$work/build.log"; exit 1; }
        # The SDK wrapper isn't recognized as a conventional compiler by LAME's
        # old libtool. Its PIC objects are valid; link them explicitly.
        "$sdk/toolchain/bin/mips-linux-gnu-gcc" -mnan=2008 -nostartfiles -nodefaultlibs -shared -Wl,-soname,libmp3lame.so.0 -Wl,--no-undefined \
            -o "$dest/libmp3lame.so.0.tmp" libmp3lame/.libs/*.o -l:libm.so.6 -l:libc.so.6
        readelf -h "$dest/libmp3lame.so.0.tmp" | grep -q 'nan2008'
        mv "$dest/libmp3lame.so.0.tmp" "$dest/libmp3lame.so.0"
    )
fi
echo "Trainer export dependencies ready: $dest"
