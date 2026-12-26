#!/bin/sh
# Test the existing Bluetooth helper without starting radio hardware.
set -eu
sed '/^case "\$1" in bluetooth)/,$d' "$1" > functions.sh
. ./functions.sh
work_dir=$PWD
result_file=$work_dir/result
address=12:34:56:78:90:AB
bt_link=$address
devpath=/org/bluealsa/hci0/dev_12_34_56_78_90_AB
rate=8000
profile=hfpag
connected=yes
paired=yes
allow_profile=no
bt() {
    [ "$1" = info ] && [ "$2" = "$address" ] || exit 20
    printf 'Paired: %s\nConnected: %s\nAlias: Studio Buds\n' "$paired" "$connected"
}
run() {
    case "$1 $2" in
        "bluetoothctl --timeout") [ "$4" = connect ] && [ "$5" = "$address" ] || exit 28 ;;
        "bluealsa-cli list-pcms")
            echo "/org/bluealsa/hci0/dev_00_11_22_33_44_55/hfpag/source"
            echo "$devpath/hfpag/sink"
            echo "$devpath/$profile/source" ;;
        "bluealsa-cli info")
            [ "$3" = "$devpath/$profile/source" ] || exit 25
            printf 'Format: S16_LE\nChannels: 1\nSampling: %s Hz\n' "$rate" ;;
        "dbus-send --system")
            [ "$6" = "/org/bluez/hci0/dev_12_34_56_78_90_AB" ] || exit 26
            [ "$7" = org.bluez.Device1.ConnectProfile ] || exit 27
            echo "$8" >> profile-attempts
            [ "$allow_profile" = yes ] || return 1
            profile=hfpag ;;
        *) exit 21 ;;
    esac
}
sleep() { :; }
: > profile-attempts
bluetooth_mic > selected.txt
grep -q "^MIC.*$devpath/hfpag/source.*8000$" selected.txt
[ ! -s profile-attempts ]
profile=hspag
rate=16000
bluetooth_mic > selected.txt
grep -q "^MIC.*$devpath/hspag/source.*16000$" selected.txt
[ ! -s profile-attempts ]
profile=a2dpsnk
allow_profile=yes
bluetooth_mic > selected.txt
grep -q "^MIC.*$devpath/hfpag/source.*16000$" selected.txt
grep -q 'string:0000111e-' profile-attempts
rate=44100
allow_profile=no
bluetooth_mic > selected.txt
grep -q '^MIC_ERROR.*No compatible headset mic' selected.txt
: > profile-attempts
address=00:11:22:33:44:55
bluetooth_mic > selected.txt
grep -q '^MIC_ERROR.*Bluetooth not connected' selected.txt
address=$bt_link
connected=no
bluetooth_mic > selected.txt
grep -q '^MIC_ERROR.*Bluetooth not connected' selected.txt
[ -z "$bt_link" ] && [ ! -s profile-attempts ]
connected=yes
bluetooth_resume > selected.txt
grep -q "^LINK.*$address" selected.txt
grep -q '^ROW.*Studio Buds' selected.txt
connected=no
bluetooth_resume > selected.txt
grep -q '^STATUS.*Reconnect failed' selected.txt
! grep -q '^LINK' selected.txt
paired=no
bluetooth_resume > selected.txt
grep -q '^STATUS.*Reconnect failed' selected.txt
echo 'Toolbox: reuse connected headset, voice-profile negotiation without discovery, PCM validation and disconnected cases passed'
