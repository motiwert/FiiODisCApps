#!/bin/sh
# This file runs in a fresh test directory. Load the functions, never the hardware entry point.
set -eu
sed '/^main() {/,$d' "$1" > functions.sh
. ./functions.sh
work=$PWD
result=$work/result
last=
address=12:34:56:78:90:AB
devpath=/org/bluealsa/hci0/dev_12_34_56_78_90_AB
rate=8000
profile=hfpag
bt() {
    case "$1" in
        info) printf 'Paired: yes\nConnected: yes\n' ;;
        paired-devices) printf 'Device %s Studio Buds\n' "$address" ;;
        devices) printf '\033[0mDevice %s Studio Buds\nDevice 00:11:22:33:44:55 Travel\n' "$address" ;;
        *) exit 20 ;;
    esac
}
run() {
    case "$1 $2" in
        "bluetoothctl --timeout") echo 'Discovery started' ;;
        "bluealsa-cli list-pcms")
            echo "/org/bluealsa/hci0/dev_00_11_22_33_44_55/hfpag/source"
            echo "$devpath/hfpag/sink"
            echo "$devpath/$profile/source" ;;
        "bluealsa-cli info")
            [ "$3" = "$devpath/$profile/source" ] || exit 25
            printf 'Format: S16_LE\nChannels: 1\nSampling: %s Hz\n' "$rate" ;;
        *) exit 21 ;;
    esac
}
scan > devices.txt
[ "$(grep -c '^DEVICE' devices.txt)" -eq 2 ]
grep -q 'paired.*Studio Buds' devices.txt
grep -q 'new.*Travel' devices.txt
connect "$address" > selected.txt
grep -q "^MIC.*$devpath/hfpag/source.*8000$" selected.txt
profile=hspag
microphone "$address" > selected.txt
grep -q "^MIC.*$devpath/hspag/source.*8000$" selected.txt
rate=16000
microphone "$address" > selected.txt
grep -q "^MIC.*$devpath/hspag/source.*16000$" selected.txt
rate=44100
if microphone "$address"; then exit 22; fi
profile=a2dpsnk
rate=8000
if microphone "$address"; then exit 23; fi
if (connect "invalid") >/dev/null; then exit 24; fi
echo 'Toolbox: headset discovery, HFP/HSP source and PCM format checks passed'
