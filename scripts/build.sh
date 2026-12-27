#!/usr/bin/env bash
# Build from clean, isolated source copies. Never modify the SDK checkout.
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=$(realpath "${SDK_ROOT:-../disc-sdk}")
test -f "$sdk/include/disc_hw.h" || { echo "Set SDK_ROOT to the DISC SDK directory." >&2; exit 1; }
mkdir -p dist
work=$(mktemp -d "$PWD/dist/build.XXXXXXXX")
apps=(trainer plasma files theremin recorder toolbox systemtools)
if (($#)); then apps=("$@"); fi
for app in "${apps[@]}"; do
    case "$app" in
        trainer) package=Trainer-Plus-TF.zip ;;
        plasma) package=Visualizations-TF.zip ;;
        files) package=Files-TF.zip ;;
        theremin) package=Theremin-TF.zip ;;
        recorder) package=Recorder-TF.zip ;;
        toolbox) package=Toolbox-TF.zip ;;
        systemtools) package=System-Tools-TF.zip ;;
        *) echo "Unknown app: $app" >&2; exit 1 ;;
    esac
    mkdir -p "$work/$app"
    git_source="fiio-disc-$app/examples/$app"
    cp -R "$git_source/"*.{c,h,json,png} "$git_source/Makefile" "$git_source/notices" "$git_source/Noto-LICENSE.txt" "$work/$app/"
    if [[ $app == trainer ]]; then
        export EXPORT_DEPS=$(realpath -m "${EXPORT_DEPS:-$PWD/dist/export-deps}")
        SDK_ROOT="$sdk" ./scripts/prepare-export-deps.sh
        export LD_LIBRARY_PATH="$EXPORT_DEPS/toolchain/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
        cp -R "$git_source/vendor" "$work/$app/"
        cp "$git_source/"*.cpp "$work/$app/"
    fi
    for helper in "$git_source"/disc-demo.sh "$git_source"/headset.sh; do
        if [[ -f "$helper" ]]; then
            sh -n "$helper"
            cp "$helper" "$work/$app/"
        fi
    done
    make -s -j"${JOBS:-2}" -C "$work/$app" SDK_ROOT="$sdk" EXPORT_DEPS="${EXPORT_DEPS:-}" package
    (cd "$work/$app/build/tfcard" && zip -qr "$work/$package" apps)
    mv "$work/$package" "dist/$package"
    echo "Built dist/$package"
    if [[ ${VERIFY:-0} == 1 ]]; then
        python3 scripts/verify.py "$app" "dist/$package" "fiio-disc-$app/downloads/$package"
    fi
done
