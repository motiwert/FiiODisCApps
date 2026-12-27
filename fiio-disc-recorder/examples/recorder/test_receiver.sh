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
printf 'Authorize service 0000110d-0000-1000-8000-00805f9b34fb (yes/no):' >> "$work/agent-log"
agent_prompts
printf 'Authorize service 00001124-0000-1000-8000-00805f9b34fb (yes/no):' >> "$work/agent-log"
agent_prompts
printf 'Accept pairing (yes/no):' >> "$work/agent-log"
agent_prompts
printf 'Confirm passkey 123456 (yes/no):' >> "$work/agent-log"
agent_prompts
exec 3>&-
printf 'yes\nyes\nno\nyes\nno\n' > "$work/agent-expected"
cmp "$work/agent-replies" "$work/agent-expected"
# Local UUID and live service are required before we allow pairing.
printf 'UUID: Audio Source (0000110a-0000-1000-8000-00805f9b34fb)\n' > adapter-fixture
rx_source_uuid adapter-fixture
! rx_sink_uuid adapter-fixture
bluez=$$ audio=$$
show_count=0
have_sink=no
bt() {
    case "$1" in
      show)
        show_count=$((show_count+1))
        printf 'Controller AA:BB:CC:DD:EE:FF\n Powered: yes\n Discoverable: yes\n'
        if [ "$have_sink" = yes ]; then printf ' UUID: Audio Sink (0000110b-0000-1000-8000-00805f9b34fb)\n'; fi ;;
      info)
        [ "$2" = "$address" ] || exit 30
        printf 'Connected: yes\nPaired: yes\nAlias: PC\n'
        [ "$remote_source" != yes ] || printf 'UUID: Audio Source (0000110a-0000-1000-8000-00805f9b34fb)\n' ;;
      *) exit 31 ;;
    esac
}
sleep() { :; }
run() {
    case "$1 $2" in
      "bluealsa-cli list-pcms") : ;;
      "dbus-send --system")
        case "$*" in
          *NameHasOwner*) echo 'boolean true' ;;
          *ObjectManager.GetManagedObjects*) cat objects-fixture ;;
          *Device1.ConnectProfile*)
            [ "$6" = /org/bluez/hci0/dev_12_34_56_78_90_AB ] || exit 32
            [ "$8" = string:0000110a-0000-1000-8000-00805f9b34fb ] || exit 33
            echo requested >> connect-attempts
            echo 'method return' ;;
          *) exit 34 ;;
        esac ;;
      *) exit 35 ;;
    esac
}
if rx_wait_sink > rx-response; then exit 36; fi
[ "$show_count" = 10 ]
have_sink=yes
rx_wait_sink > rx-response
grep -q 'Local Audio Sink UUID registered' rx-response
# Verify no pairing on a controller missing the local Audio Sink UUID.
have_sink=no
receiver_agent() { echo wrong > pairing-attempt; return 1; }
listen_receiver > rx-response
grep -q 'Audio Sink UUID missing' rx-response
[ ! -f pairing-attempt ]
# Only one already-connected remote Audio Source is eligible for ConnectProfile.
cat > objects-fixture <<'OBJ'
  object path "/org/bluez/hci0/dev_12_34_56_78_90_AB"
  string "Adapter"
  variant object path "/org/bluez/hci0"
  string "Connected"
  variant boolean true
  object path "/org/bluez/hci0/dev_00_11_22_33_44_55"
  string "Connected"
  variant boolean false
  object path "/org/bluez/hci0/dev_00_11_22_33_44_55/service0000"
  string "Connected"
  variant boolean true
OBJ
[ "$(rx_connected_paths objects-fixture)" = /org/bluez/hci0/dev_12_34_56_78_90_AB ]
rx_observed= rx_requested= remote_source=no
: > connect-attempts
rx_probe_link > rx-response
grep -q 'Connected; no Audio Source UUID' rx-response
[ ! -s connect-attempts ]
remote_source=yes
rx_probe_link > rx-response
grep -q 'Requesting A2DP Source profile' rx-response
rx_probe_link > rx-response
[ "$(wc -l < connect-attempts)" -eq 1 ]
cat >> objects-fixture <<'OBJ'
  object path "/org/bluez/hci0/dev_00_11_22_33_44_55"
  string "Connected"
  variant boolean true
OBJ
rx_requested=
rx_probe_link > rx-response
grep -q 'Disconnect extra senders' rx-response
[ "$(wc -l < connect-attempts)" -eq 1 ]
echo 'Recorder: A2DP advertisement gate, connected-source profile request, codec/rate/format and pairing agent filtering passed'
