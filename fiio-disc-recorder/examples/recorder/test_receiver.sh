#!/bin/sh
# Mock only D-Bus-facing commands, not the receiver selection/validation logic.
set -eu
sed '/^main() {/,$d' "$1" > receiver-functions.sh
. ./receiver-functions.sh
work=$PWD
result=$work/receiver-result
last=
address=12:34:56:78:90:AB
rx=/org/bluealsa/hci0/dev_12_34_56_78_90_AB/a2dpsnk/source
other=/org/bluealsa/hci0/dev_00_11_22_33_44_55/a2dpsnk/source
fixture_path=$rx
fixture_rate=44100
fixture_format=S16_LE
fixture_channels=2
fixture_codec=SBC
fixture_connected=yes
bt() {
    [ "$1" = info ] && [ "$2" = "$address" ] || exit 20
    printf 'Connected: %s\nAlias: Source Phone\n' "$fixture_connected"
}
run() {
    case "$1 $2" in
        "bluealsa-cli list-pcms")
            echo '/org/bluealsa/hci0/dev_12_34_56_78_90_AB/a2dpsrc/sink'
            printf '%s\n' "$fixture_path" ;;
        "bluealsa-cli info")
            [ "$3" = "$rx" ] || exit 21
            printf 'Format: %s\nChannels: %s\nSampling: %s Hz\nSelected codec: %s\n' "$fixture_format" "$fixture_channels" "$fixture_rate" "$fixture_codec" ;;
        *) exit 22 ;;
    esac
}
receiver_pcm '' > rx-response
grep -Fq "$(printf 'RECEIVER\t%s\t%s\t44100\tS16_LE\tSBC\tSource Phone' "$address" "$rx")" rx-response
[ "$last" = "$address" ]
fixture_rate=96000
fixture_format=S32_LE
fixture_codec=LDAC
check_receiver "$address" > rx-response
grep -Fq "$(printf '\t96000\tS32_LE\tLDAC\t')" rx-response
fixture_channels=1
if receiver_pcm "$address"; then exit 23; else [ "$?" -eq 3 ]; fi
fixture_channels=2
fixture_rate=999999
if receiver_pcm "$address"; then exit 24; else [ "$?" -eq 3 ]; fi
fixture_rate=48000
fixture_format=S24_LE
receiver_pcm "$address" > rx-response
grep -q 'S24_LE' rx-response
fixture_path=$(printf '%s\n%s' "$rx" "$other")
if receiver_pcm ''; then exit 25; else [ "$?" -eq 2 ]; fi
receiver_pcm "$address" > rx-response
fixture_path=$other
if receiver_pcm "$address"; then exit 26; fi
check_receiver '00:11:22:33:44:55' > rx-response
grep -q '^ERROR' rx-response
fixture_path=$rx
fixture_connected=no
if receiver_pcm "$address"; then exit 27; fi
# The resident pairing agent accepts incoming A2DP/AVRCP and just-works
# requests, not arbitrary services or numeric confirmation prompts.
: > "$work/agent-log"
agent_offset=0
exec 3> "$work/agent-replies"
printf 'Authorize service 0000110b-0000-1000-8000-00805f9b34fb (yes/no):' >> "$work/agent-log"
agent_prompts
agent_prompts
printf 'Authorize service 00001124-0000-1000-8000-00805f9b34fb (yes/no):' >> "$work/agent-log"
agent_prompts
printf 'Accept pairing (yes/no):' >> "$work/agent-log"
agent_prompts
printf 'Confirm passkey 123456 (yes/no):' >> "$work/agent-log"
agent_prompts
exec 3>&-
printf 'yes\nno\nyes\nno\n' > "$work/agent-expected"
cmp "$work/agent-replies" "$work/agent-expected"
echo 'Recorder: A2DP sink, codec/rate/format, selected device and pairing agent filtering passed'
