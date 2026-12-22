#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=$(realpath "${SDK_ROOT:-../disc-sdk}")
lv="$sdk/third_party/lvgl"
mkdir -p dist
work=$(mktemp -d "$PWD/dist/test.XXXXXXXX")
common=(-O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -pthread -I"$sdk/include" -I"$sdk/third_party/tinyalsa/include/tinyalsa" -I"$sdk/third_party/fiio_decoder/include" -I"$lv/include" -I"$lv/include/lvgl/src" -DLV_CONF_INCLUDE_SIMPLE)
gcc "${common[@]}" fiio-disc-theremin/examples/theremin/test_synth.c -lm -o "$work/synth"
"$work/synth"
for app in trainer plasma; do
    dir="fiio-disc-$app/examples/$app"
    for t in test_browser test_bt test_prefs; do
        gcc "${common[@]}" "$dir/$t.c" -ldl -lm -o "$work/$t"
        "$work/$t"
    done
    gcc "${common[@]}" "$dir/test_hebrew.c" "$dir"/hebrew_*.c "$lv"/source/src/font/lv_font{,_fmt_txt,_montserrat_14,_montserrat_20}.c "$lv"/source/src/misc/lv_{bidi,txt,utils,mem,log,math,tlsf}.c -lm -o "$work/hebrew"
    "$work/hebrew"
done
gcc "${common[@]}" fiio-disc-trainer/examples/trainer/test.c -lm -o "$work/trainer"
"$work/trainer" > "$work/tones.txt"
echo "Trainer combinations passed: $(wc -l < "$work/tones.txt")"
# Files uses a simulated LVGL display. Its test provides the FreeType startup stub.
drivers="$sdk/third_party/lv_drivers"
flags=(-D_GNU_SOURCE -DLV_MAKE_BY_MIPS -DMAKE_SCREEN_RESOLUTION=2 -DMAKE_FBIO_WAITFORVSYNC -DLV_LVGL_H_INCLUDE_SIMPLE -I"$drivers" -I"$drivers/display" -I"$drivers/indev")
dir="$PWD/fiio-disc-files/examples/files"
(
    cd "$work"
    find "$lv/source/src" -name '*.c' ! -name lv_freetype.c -print0 | xargs -0 -P "${JOBS:-2}" -n 12 gcc "${common[@]}" -O0 -c
    ar rcs host.a ./*.o
    gcc "${common[@]}" "${flags[@]}" "$dir/test_files.c" "$dir"/hebrew_*.c host.a -lm -o files
    ./files
)
