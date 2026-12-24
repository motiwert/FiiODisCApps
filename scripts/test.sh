#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=$(realpath "${SDK_ROOT:-../disc-sdk}")
lv="$sdk/third_party/lvgl"
mkdir -p dist
work=$(mktemp -d "$PWD/dist/test.XXXXXXXX")
common=(-O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -pthread -D_FILE_OFFSET_BITS=64 -I"$sdk/include" -I"$sdk/third_party/tinyalsa/include/tinyalsa" -I"$sdk/third_party/fiio_decoder/include" -I"$lv/include" -I"$lv/include/lvgl/src" -DLV_CONF_INCLUDE_SIMPLE)
sdk_flags=("${common[@]}")
if [[ ${SANITIZE:-0} == 1 ]]; then
    common+=(-g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -no-pie)
fi

# Build the SDK's LVGL sources once for all simulated displays. The SDK is
# external to the apps, so only instrument the application and test sources.
drivers="$sdk/third_party/lv_drivers"
flags=(-D_GNU_SOURCE -DLV_MAKE_BY_MIPS -DMAKE_SCREEN_RESOLUTION=2 -DMAKE_FBIO_WAITFORVSYNC -DLV_LVGL_H_INCLUDE_SIMPLE -I"$drivers" -I"$drivers/display" -I"$drivers/indev")
(
    cd "$work"
    find "$lv/source/src" -name '*.c' ! -name lv_freetype.c -print0 | xargs -0 -P "${JOBS:-2}" -n 12 gcc "${sdk_flags[@]}" -O0 -c
    ar rcs host.a ./*.o
)
for app in theremin plasma trainer; do
    dir="fiio-disc-$app/examples/$app"
    echo "Testing $app"
    for t in test_bt test_prefs; do
        gcc "${common[@]}" -I"$dir" "tests/$t.c" "$work/host.a" -ldl -lm -o "$work/$t"
        "$work/$t"
    done
    gcc "${common[@]}" "${flags[@]}" -D"${app^^}" -I"$dir" tests/test_touch.c "$dir"/hebrew_*.c "$work/host.a" -lm -o "$work/touch"
    "$work/touch"
    if [[ $app == theremin ]]; then
        gcc "${common[@]}" "$dir/test_synth.c" -lm -o "$work/synth"
        "$work/synth"
        continue
    fi
    gcc "${common[@]}" -D"${app^^}" -I"$dir" tests/test_stream.c -ldl -lm -o "$work/stream"
    "$work/stream"
    gcc "${common[@]}" "$dir/test_browser.c" -o "$work/browser"
    "$work/browser"
    gcc "${common[@]}" "$dir/test_hebrew.c" "$dir"/hebrew_*.c "$work/host.a" -lm -o "$work/hebrew"
    "$work/hebrew"
done
echo "Testing Files"
gcc "${common[@]}" "${flags[@]}" fiio-disc-files/examples/files/{test_files,hebrew_*}.c "$work/host.a" -lm -o "$work/files"
cp -R fiio-disc-files/examples/files/{testdata,icon.png} "$work/"
(cd "$work" && ./files)
gcc "${common[@]}" fiio-disc-plasma/examples/plasma/test_globe.c -lm -o "$work/globe"
"$work/globe"
gcc "${common[@]}" fiio-disc-trainer/examples/trainer/test.c -lm -o "$work/trainer"
"$work/trainer" > "$work/tones.txt"
echo "Trainer combinations passed: $(wc -l < "$work/tones.txt")"
echo "Testing Recorder"
dir=fiio-disc-recorder/examples/recorder
gcc "${common[@]}" "${flags[@]}" "$dir"/{test_recorder,record,hebrew_20}.c "$work/host.a" -lm -o "$work/recorder"
(cd "$work" && ./recorder)
sh -n "$dir/headset.sh"
script="$PWD/$dir"
(cd "$work" && sh "$script/test_headset.sh" "$script/headset.sh")

echo "Testing Toolbox and Trainer key detection"
dir=fiio-disc-toolbox/examples/toolbox
gcc "${common[@]}" "$dir/test_toolbox.c" -lm -o "$work/toolbox-theory"
"$work/toolbox-theory"
gcc "${common[@]}" "${flags[@]}" "$dir/test_ui.c" "$work/host.a" -lm -o "$work/toolbox-ui"
(cd "$work" && ./toolbox-ui)
gcc "${common[@]}" fiio-disc-trainer/examples/trainer/test_key.c -lm -o "$work/key-test"
"$work/key-test"
