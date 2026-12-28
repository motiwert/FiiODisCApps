#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=$(realpath "${SDK_ROOT:-../disc-sdk}")
lv="$sdk/third_party/lvgl"
mkdir -p dist
for app in plasma toolbox theremin recorder systemtools; do
    cmp fiio-disc-trainer/examples/trainer/bt_prefs.h "fiio-disc-$app/examples/$app/bt_prefs.h"
done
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
echo "Testing System Tools"
dir=fiio-disc-systemtools/examples/systemtools
mkdir -p "$work/system-tools"
gcc -O2 -fPIC -shared "$dir/test_fake_alsa.c" -o "$work/system-tools/libasound.so.2"
gcc "${common[@]}" -D_GNU_SOURCE "$dir"/{test_system,diagnostics,capture,usb_role,usb_diag}.c -ldl -o "$work/system-tools/diagnostics"
gcc "${common[@]}" -D_GNU_SOURCE -DMIC_PCM_TOOL=\"$PWD/$dir/test_fake_bluealsa.sh\" "$dir"/{test_bluetooth,bluetooth,diagnostics,capture}.c -ldl -o "$work/system-tools/bt"
(cd "$work/system-tools" && ./bt)
(cd "$work/system-tools" && sh "$OLDPWD/fiio-disc-toolbox/examples/toolbox/test_headset.sh" "$OLDPWD/$dir/disc-demo.sh")
cmp "$dir/headset.sh" fiio-disc-recorder/examples/recorder/headset.sh
(cd "$work/system-tools" && sh "$OLDPWD/fiio-disc-recorder/examples/recorder/test_receiver.sh" "$OLDPWD/$dir/headset.sh")
gcc "${common[@]}" "${flags[@]}" -DMIC_PCM_TOOL=\"$PWD/$dir/test_fake_bluealsa.sh\" "$dir"/{test_ui,diagnostics,capture,bluetooth,usb_role,usb_diag}.c "$work/host.a" -ldl -lm -o "$work/system-tools/ui"
(cd "$work/system-tools" && LD_LIBRARY_PATH="$work/system-tools" ./diagnostics && LD_LIBRARY_PATH="$work/system-tools" ./ui)
for app in theremin plasma trainer; do
    dir="fiio-disc-$app/examples/$app"
    echo "Testing $app"
    for t in test_bt test_prefs; do
        gcc "${common[@]}" -I"$dir" "tests/$t.c" "$work/host.a" -ldl -lm -o "$work/$t"
        "$work/$t"
    done
    gcc "${common[@]}" "${flags[@]}" -D"${app^^}" -I"$dir" tests/test_touch.c "$dir"/hebrew_*.c "$work/host.a" -lm -o "$work/touch"
    (cd "$work" && ./touch)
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
gcc "${common[@]}" fiio-disc-plasma/examples/plasma/test_visualizer.c -lm -o "$work/visualizer"
"$work/visualizer"
gcc "${common[@]}" fiio-disc-trainer/examples/trainer/test.c -lm -o "$work/trainer"
"$work/trainer" > "$work/tones.txt"
echo "Trainer combinations passed: $(wc -l < "$work/tones.txt")"
gcc "${common[@]}" -D_GNU_SOURCE fiio-disc-trainer/examples/trainer/test_seek.c -ldl -lm -o "$work/seek"
"$work/seek"
gcc "${common[@]}" fiio-disc-trainer/examples/trainer/test_output.c -ldl -o "$work/output"
"$work/output"
echo "Testing Recorder"
dir=fiio-disc-recorder/examples/recorder
gcc "${common[@]}" "${flags[@]}" "$dir"/{test_recorder,record,hebrew_20}.c "$work/host.a" -lm -o "$work/recorder"
(cd "$work" && ./recorder)
sh -n "$dir/headset.sh"
script="$PWD/$dir"
(cd "$work" && sh "$script/test_headset.sh" "$script/headset.sh")
(cd "$work" && sh "$script/test_receiver.sh" "$script/headset.sh")
gcc "${common[@]}" "$dir"/{test_wired_preview,wired_preview}.c -o "$work/wired-preview"
"$work/wired-preview"

echo "Testing Toolbox and Trainer key detection"
dir=fiio-disc-toolbox/examples/toolbox
gcc "${common[@]}" "$dir/test_toolbox.c" -lm -o "$work/toolbox-theory"
"$work/toolbox-theory"
gcc "${common[@]}" "$dir/test_tuner.c" -lm -o "$work/toolbox-tuner"
"$work/toolbox-tuner"
for t in test_bt test_prefs; do
    gcc "${common[@]}" -I"$dir" "tests/$t.c" "$work/host.a" -ldl -lm -o "$work/toolbox-$t"
    "$work/toolbox-$t"
done
gcc "${common[@]}" "$dir/test_mic_radio.c" "$work/host.a" -lm -o "$work/toolbox-mic-radio"
"$work/toolbox-mic-radio"
gcc "${common[@]}" "${flags[@]}" "$dir/test_ui.c" "$dir/mic_session.c" "$work/host.a" -lm -o "$work/toolbox-ui"
(cd "$work" && ./toolbox-ui)
mkdir -p "$work/mic-test"
gcc -O2 "$dir/test_mic_pcm.c" -lm -o "$work/mic-test/bluealsa-cli"
gcc "${common[@]}" -D_GNU_SOURCE -DMIC_PCM_TOOL=\"$work/mic-test/bluealsa-cli\" "$dir/test_mic_session.c" "$dir/mic_session.c" -lm -o "$work/mic-test/session"
"$work/mic-test/session"
sh -n "$dir/disc-demo.sh"
script="$PWD/$dir"
(cd "$work/mic-test" && sh "$script/test_headset.sh" "$script/disc-demo.sh")
gcc "${common[@]}" fiio-disc-trainer/examples/trainer/test_key.c -lm -o "$work/key-test"
"$work/key-test"

echo "Testing Trainer high quality export (host libmp3lame.so.0 required)"
dir=fiio-disc-trainer/examples/trainer
gcc "${common[@]}" -fPIC -c "$dir/export_path.c" -o "$work/export-path.o"
gcc "${common[@]}" -c "$dir/export_loader.c" -o "$work/export-loader.o"
# Do not reuse executable -no-pie flag when creating shared library.
g++ -std=c++11 -O2 -fPIC -shared "$dir/export_hq.cpp" "$dir/export_path.c" -ldl -lm -o "$work/libtrainerhq.so"
g++ -std=c++11 "${common[@]}" "$dir/test_export.cpp" "$work/export-path.o" "$work/export-loader.o" -ldl -lm -o "$work/hq-export"
mkdir -p "$work/export"
(cd "$work/export" && LD_LIBRARY_PATH="$work${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ../hq-export)
if command -v ffmpeg >/dev/null; then
    python3 scripts/test-export.py "$work/export/kuku+2x75%.mp3" "$work/export"/kuku{+12,-12}x{25,400}%.mp3 "$work/export"/kuku{+2.25x75,-0.25x100,+12.50x400,-12.50x25}%.mp3
fi
