#!/bin/sh
# Bluetooth power and UART sequence adapted from the DISC SDK Wooden Fish example.
# stdout is a tab-delimited protocol. Audio goes directly to the app on another pipe.
export LC_ALL=C
umask 077
emit() { printf '%s\t%s\n' "$1" "$2"; }
fail() { emit ERROR "$1"; exit 1; }

run() {
    "$@" <> "${input:-/dev/null}" &
    cmd=$!
    wait "$cmd"
    rc=$?
    cmd=
    return "$rc"
}
stop() {
    [ -n "$1" ] || return 0
    kill "$1" 2>/dev/null
    wait "$1" 2>/dev/null
}
cleanup() {
    trap '' HUP INT TERM
    stop "$cmd"
    stop "$audio"
    stop "$bluez"
    if [ -n "$power" ]; then
        hciconfig hci0 down 2>/dev/null
        stop "$uart"
        printf '0\n' > "$power"
    fi
    if [ -n "$work" ]; then
        rm -f "$work"/input "$work"/result "$work"/paired "$work"/pcm
        rmdir "$work"
    fi
}

bt() { run bluetoothctl --timeout 4 "$@"; }

start() {
    patch=/lib/firmware/bt_bcm/BCM4343A1_001.002.009.1026.1055.hcd
    [ -r "$patch" ] || fail 'Missing DISC radio firmware'
    for tool in brcm_patchram_plus hciconfig bluetoothctl bluealsa bluealsa-cli; do
        command -v "$tool" >/dev/null || fail "Missing $tool"
    done
    if pidof bluetoothd bluealsa brcm_patchram_plus hciattach >/dev/null; then
        fail 'Bluetooth busy. Restart DISC.'
    fi
    for dev in /sys/class/rfkill/rfkill*; do
        [ -r "$dev/type" ] && [ -r "$dev/name" ] || continue
        [ "$(cat "$dev/type")" = bluetooth ] || continue
        case "$(cat "$dev/name")" in hci[0-9]*) continue ;; esac
        power=$dev/state
        break
    done
    [ -n "$power" ] || fail 'No Bluetooth power control'
    printf '0\n' > "$power" || fail 'Radio power reset failed'
    sleep 1
    printf '1\n' > "$power" || fail 'Radio power failed'
    sleep 1
    brcm_patchram_plus --enable_hci --no2bytes --tosleep 200000 --baudrate 3000000 \
        --patchram "$patch" /dev/ttyS0 </dev/null >&2 &
    uart=$!
    i=0
    while [ "$i" -lt 20 ]; do
        kill -0 "$uart" 2>/dev/null || fail 'Radio startup failed'
        if run hciconfig hci0 up 2>/dev/null && run hciconfig hci0 version >/dev/null 2>&1; then
            break
        fi
        i=$((i+1))
        sleep 1
    done
    [ "$i" -lt 20 ] || fail 'Radio startup timed out'
    input=$work/input
    mkfifo "$input" || fail 'Bluetooth input unavailable'
    /usr/project/bluetoothd -n --noplugin=sap --plugin=a2dp,avrcp --mode=source </dev/null >&2 &
    bluez=$!
    i=0
    while [ "$i" -lt 8 ]; do
        kill -0 "$bluez" 2>/dev/null || fail 'Bluetooth service stopped'
        if bt show > "$result" && grep -q 'Controller ' "$result"; then
            bt power on >&2 || fail 'Cannot power up adapter'
            # We are the audio gateway. Avoid advertising music playback profiles.
            bluealsa -S --device=hci0 -p hfp-ag -p hsp-ag </dev/null >&2 &
            audio=$!
            sleep 1
            kill -0 "$audio" 2>/dev/null || fail 'Voice service failed'
            return
        fi
        i=$((i+1))
        sleep 1
    done
    fail 'No Bluetooth adapter'
}

scan() {
    emit STATUS 'Searching for headsets'
    run bluetoothctl --timeout 9 scan bredr > "$result" 2>&1
    if ! grep -Eq 'Discovery started|Discovering: yes|InProgress|NEW.*Device' "$result"; then
        run bluetoothctl --timeout 9 scan on > "$result" 2>&1
    fi
    bt paired-devices > "$work/paired" 2>&1
    bt devices > "$result" 2>&1
    # Keep known devices first and strip terminal colors from bluetoothctl.
    awk '
    {
        gsub(/\033\[[0-9;]*m/, "")
        if ($1 != "Device" || length($2) != 17 || $2 !~ /^[[:xdigit:]:]+$/) next
        addr=toupper($2)
        if (seen[addr]++) next
        sub(/^Device [^ ]+ */, "")
        gsub(/[[:cntrl:]]/, " ")
        printf "DEVICE\t%s\t%s\t%s\n",addr,(FILENAME == ARGV[1] ? "paired" : "new"),($0 ? $0 : addr)
        if (++count == 32) exit
    }' "$work/paired" "$result"
    emit LIST ''
}

# Require a capture PCM for the specific selected address. A generic "Connected"
# might only be a remote control or an A2DP playback transport.
microphone() {
    dev=$(printf '%s' "$1" | tr ':' '_')
    run bluealsa-cli list-pcms > "$work/pcm" 2>/dev/null || return 1
    for profile in hfpag hspag; do
        path=/org/bluealsa/hci0/dev_$dev/$profile/source
        grep -Fxq "$path" "$work/pcm" || continue
        run bluealsa-cli info "$path" > "$result" 2>/dev/null || continue
        grep -Eq 'Format:[[:space:]]+S16_LE' "$result" &&
        grep -Eq 'Channels:[[:space:]]+1$' "$result" &&
        grep -Eq 'Sampling:[[:space:]]+(8000|16000) Hz' "$result" || continue
        rate=$(awk '/Sampling:/ {print $2; exit}' "$result")
        case "$rate" in 8000|16000) ;; *) continue ;; esac
        printf 'MIC\t%s\t%s\n' "$path" "$rate"
        return 0
    done
    return 1
}

connect() {
    printf '%s\n' "$1" | grep -Eq '^([0-9A-F]{2}:){5}[0-9A-F]{2}$' || fail 'Invalid headset address'
    if [ -n "$last" ] && [ "$last" != "$1" ]; then
        bt disconnect "$last" >&2
    fi
    last=$1
    emit STATUS 'Connecting'
    bt info "$1" > "$result" 2>&1
    if ! grep -q 'Paired: yes' "$result"; then
        emit STATUS 'Pairing headset'
        run bluetoothctl --agent NoInputNoOutput --timeout 25 pair "$1" >&2
        bt info "$1" > "$result" 2>&1
        grep -q 'Paired: yes' "$result" || { emit ERROR 'Pairing failed'; return; }
    fi
    emit STATUS 'Checking voice profile'
    if ! microphone "$1"; then
        run bluetoothctl --timeout 12 connect "$1" >&2
        attempt=0
        while [ "$attempt" -lt 10 ]; do
            microphone "$1" && return
            attempt=$((attempt+1))
            sleep 1
        done
        if bt info "$1" > "$result" 2>&1 && grep -q 'Connected: yes' "$result"; then
            emit ERROR 'No compatible headset mic'
        else
            emit ERROR 'Connection failed'
        fi
    fi
}

main() {
    # Only the DISC's app launcher may be running during radio handover.
    for proc in /proc/[0-9]*; do
        [ -r "$proc/comm" ] || continue
        IFS= read -r process_name < "$proc/comm" || continue
        [ "$process_name" = mq_player ] || continue
        tr '\000' '\n' < "$proc/cmdline" | grep -Eq '^--app(-power)?(=|$)' && continue
        [ -d "$proc" ] && fail 'Stock player active'
    done
    work= input= cmd= audio= bluez= power= uart= last=
    trap 'cleanup >&2' EXIT
    trap 'exit 1' HUP INT TERM
    work=$(mktemp -d /tmp/disc-toolbox-mic.XXXXXX) || fail 'No temporary storage'
    result=$work/result
    start
    while IFS="$(printf '\t')" read -r operation address; do
        kill -0 "$audio" 2>/dev/null || fail 'Voice service stopped'
        case "$operation" in
            SCAN) scan ;;
            CONNECT) connect "$address" ;;
            QUIT) exit 0 ;;
        esac
    done
}
main
