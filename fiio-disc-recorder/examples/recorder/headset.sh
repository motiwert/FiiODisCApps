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
    stop "$agent"
    stop "$audio"
    stop "$bluez"
    if [ -n "$power" ]; then
        hciconfig hci0 down 2>/dev/null
        stop "$uart"
        printf '0\n' > "$power"
    fi
    if [ -n "$work" ]; then
        rm -f "$work"/input "$work"/result "$work"/paired "$work"/pcm "$work"/agent-input "$work"/agent-log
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
    btmode=source
    [ "$mode" != receiver ] || btmode=sink
    /usr/project/bluetoothd -n --noplugin=sap --plugin=a2dp,avrcp --mode="$btmode" </dev/null >&2 &
    bluez=$!
    if [ "$mode" = receiver ]; then
        sleep 1
        # Some firmware builds use upstream BlueZ without the vendor --mode flag.
        if ! kill -0 "$bluez" 2>/dev/null; then
            wait "$bluez" 2>/dev/null || :
            /usr/project/bluetoothd -n --noplugin=sap --plugin=a2dp,avrcp </dev/null >&2 &
            bluez=$!
        fi
    fi
    i=0
    while [ "$i" -lt 8 ]; do
        kill -0 "$bluez" 2>/dev/null || fail 'Bluetooth service stopped'
        if bt show > "$result" && grep -q 'Controller ' "$result"; then
            bt power on >&2 || fail 'Cannot power up adapter'
            if [ "$mode" = receiver ]; then
                # Prefer optional codecs only if this exact binary advertises sink
                # support. SBC is mandatory. Do not force a sample rate.
                run bluealsa --help > "$result" 2>&1 || :
                capabilities=$(awk 'tolower($1)=="a2dp-sink:" {print tolower($0)}' "$result")
                set -- -S --device=hci0 -p a2dp-sink
                case "$capabilities" in *aac*) set -- "$@" --codec=aac ;; esac
                case "$capabilities" in *ldac*) set -- "$@" --codec=ldac ;; esac
                bluealsa "$@" </dev/null >&2 &
                audio=$!
                sleep 1
                if ! kill -0 "$audio" 2>/dev/null; then
                    wait "$audio" 2>/dev/null || :
                    bluealsa -S --device=hci0 -p a2dp-sink </dev/null >&2 &
                    audio=$!
                fi
            else
                # Headset mode is unchanged: voice audio gateway, no A2DP.
                bluealsa -S --device=hci0 -p hfp-ag -p hsp-ag </dev/null >&2 &
                audio=$!
            fi
            sleep 1
            kill -0 "$audio" 2>/dev/null || fail 'Bluetooth audio service failed'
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
        grep -Eq 'Sampling:[[:space:]]+8000 Hz' "$result" || continue
        emit MIC "$path"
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
        if [ "${2:-}" = resume ]; then emit ERROR 'Headset no longer paired'; return; fi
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
            emit ERROR 'No 8 kHz headset mic'
        else
            emit ERROR 'Connection failed'
        fi
    fi
}

# Accept just the selected sender's A2DP sink capture endpoint. A BlueALSA
# "source" PCM is read by the app, even though the local device is A2DP sink.
receiver_pcm() {
    wanted=$1
    run bluealsa-cli list-pcms > "$work/pcm" 2>/dev/null || return 1
    if [ -n "$wanted" ]; then
        dev=$(printf '%s' "$wanted" | tr ':' '_')
        path=/org/bluealsa/hci0/dev_$dev/a2dpsnk/source
        grep -Fxq "$path" "$work/pcm" || return 1
    else
        paths=$(grep -E '^/org/bluealsa/hci0/dev_([0-9A-Fa-f]{2}_){5}[0-9A-Fa-f]{2}/a2dpsnk/source$' "$work/pcm" | sort -u)
        [ -n "$paths" ] || return 1
        [ "$(printf '%s\n' "$paths" | wc -l)" -eq 1 ] || return 2
        path=$paths
    fi
    dev=$(printf '%s' "$path" | sed 's|^/org/bluealsa/hci0/dev_||;s|/a2dpsnk/source$||')
    addr=$(printf '%s' "$dev" | tr '_' ':' | tr '[:lower:]' '[:upper:]')
    printf '%s\n' "$addr" | grep -Eq '^([0-9A-F]{2}:){5}[0-9A-F]{2}$' || return 1
    run bluealsa-cli info "$path" > "$result" 2>/dev/null || return 1
    format=$(awk '/^[[:space:]]*Format:/ {print $2; exit}' "$result")
    rate=$(awk '/^[[:space:]]*Sampling:/ {print $2; exit}' "$result")
    channels=$(awk '/^[[:space:]]*Channels:/ {print $2; exit}' "$result")
    codec=$(awk '/Selected codec:/ {sub(/^.*Selected codec:[[:space:]]*/, ""); print; exit}' "$result" | tr -cd '[:alnum:] ._+-' | cut -c1-20)
    case "$format" in S16_LE|S24_3LE|S24_LE|S32_LE) ;; *) return 3 ;; esac
    case "$rate" in ''|*[!0-9]*) return 3 ;; esac
    [ "${#rate}" -le 6 ] && [ "$rate" -ge 8000 ] && [ "$rate" -le 192000 ] && [ "$channels" = 2 ] || return 3
    bt info "$addr" > "$result" 2>&1 && grep -q 'Connected: yes' "$result" || return 1
    name=$(awk '/^[[:space:]]*Alias:/ {sub(/^[[:space:]]*Alias:[[:space:]]*/, ""); print; exit}' "$result" | tr -d '[:cntrl:]' | cut -c1-100)
    last=$addr
    printf 'RECEIVER\t%s\t%s\t%s\t%s\t%s\t%s\n' "$addr" "$path" "$rate" "$format" "${codec:-A2DP}" "${name:-$addr}"
}

# Keep a BlueZ agent alive only while the user explicitly requests incoming
# pairing. Never answer an arbitrary service or numeric PIN challenge.
receiver_agent() {
    [ -z "$agent" ] || return 0
    mkfifo "$work/agent-input" || return 1
    exec 3<> "$work/agent-input"
    : > "$work/agent-log"
    bluetoothctl --agent NoInputNoOutput < "$work/agent-input" > "$work/agent-log" 2>&1 &
    agent=$!
    sleep 1
    kill -0 "$agent" 2>/dev/null || return 1
    printf 'default-agent\n' >&3
    agent_offset=0
    return 0
}
agent_prompts() {
    size=$(wc -c < "$work/agent-log")
    [ "$size" -gt "$agent_offset" ] || return 0
    chunk=$(tail -c +$((agent_offset+1)) "$work/agent-log" | tr -d '\r')
    case "$chunk" in
        *'Authorize service '*'(yes/no)'*)
            # A2DP and AVRCP only, for the explicit receiver pairing window.
            if printf '%s' "$chunk" | grep -Eiq 'Authorize service (0000110[abcef]-0000-1000-8000-00805f9b34fb)'; then
                printf 'yes\n' >&3
            else
                printf 'no\n' >&3
            fi
            agent_offset=$size ;;
        *'Accept pairing'*'(yes/no)'*) printf 'yes\n' >&3; agent_offset=$size ;;
        *'Confirm passkey'*'(yes/no)'*) printf 'no\n' >&3; agent_offset=$size ;;
    esac
    return 0
}
receiver_hidden() {
    bt discoverable off >&2 || :
    bt pairable off >&2 || :
    if [ -n "$agent" ]; then
        stop "$agent" || :
        agent=
        exec 3>&-
        rm -f "$work/agent-input" "$work/agent-log"
    fi
}
listen_receiver() {
    emit STATUS 'Starting receiver'
    receiver_agent || { emit ERROR 'Pairing agent unavailable'; return; }
    bt pairable on >&2 && bt discoverable on >&2 || {
        receiver_hidden; emit ERROR 'Cannot enable discoverable mode'; return;
    }
    emit STATUS 'Connect to DISC from sender'
    attempt=0
    while [ "$attempt" -lt 120 ]; do
        kill -0 "$audio" 2>/dev/null || fail 'Audio service stopped'
        agent_prompts
        receiver_pcm '' && { receiver_hidden; return; }
        rc=$?
        if [ "$rc" -eq 2 ]; then emit STATUS 'Disconnect extra senders'
        elif [ "$rc" -eq 3 ]; then emit STATUS 'Need supported stereo PCM'
        fi
        attempt=$((attempt+1))
        sleep 1
    done
    receiver_hidden
    emit ERROR 'No stereo Bluetooth stream'
}
check_receiver() {
    [ -n "$last" ] && [ "$1" = "$last" ] || { emit ERROR 'Bluetooth source not connected'; return; }
    receiver_pcm "$1" || emit ERROR 'Bluetooth source not ready'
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
    mode=${1:-headset}
    case "$mode" in headset|receiver) ;; *) fail 'Invalid Bluetooth mode' ;; esac
    work= input= cmd= audio= bluez= power= uart= last= agent=
    trap 'cleanup >&2' EXIT
    trap 'exit 1' HUP INT TERM
    work=$(mktemp -d /tmp/disc-recorder.XXXXXX) || fail 'No temporary storage'
    result=$work/result
    start
    while IFS="$(printf '\t')" read -r operation address; do
        kill -0 "$audio" 2>/dev/null || fail 'Audio service stopped'
        case "$operation" in
            SCAN) [ "$mode" != headset ] || scan ;;
            CONNECT) [ "$mode" != headset ] || connect "$address" ;;
            RESUME) [ "$mode" != headset ] || connect "$address" resume ;;
            LISTEN) [ "$mode" != receiver ] || listen_receiver ;;
            CHECK) [ "$mode" != receiver ] || check_receiver "$address" ;;
            QUIT) exit 0 ;;
        esac
    done
}
main "$@"
