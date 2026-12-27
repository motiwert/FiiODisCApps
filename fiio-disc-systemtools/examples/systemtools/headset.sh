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
        rm -f "$work"/input "$work"/result "$work"/paired "$work"/pcm "$work"/agent-input "$work"/agent-log "$work"/bluez-log "$work"/audio-log "$work"/adapter "$work"/objects "$work"/remote-info "$work"/connect-result
        rmdir "$work"
    fi
}

bt() { run bluetoothctl --timeout 4 "$@"; }

# Audio Sink is a *local* UUID. A paired/connected remote alone does not
# establish a stereo audio service. Do not make the receiver discoverable
# until BlueZ has accepted an A2DP Sink endpoint from BlueALSA.
rx_sink_uuid() {
    grep -Eiq '0000110b-0000-1000-8000-00805f9b34fb' "$1"
}
rx_source_uuid() {
    grep -Eiq '0000110a-0000-1000-8000-00805f9b34fb' "$1"
}
rx_diag() {
    # Bounded single-line protocol; no pairing PINs, link keys or raw agent log.
    printf '%s\n' "$*" | tr -d '\r' | tr '\t' ' ' | tr -cd '[:print:]\n' | cut -c1-240 |
        awk '{print "DIAG\t" $0}'
}
rx_adapter_snapshot() {
    bt show > "$work/adapter" 2>&1 || :
    grep -E '^[[:space:]]*(Controller |Name:|Alias:|Class:|Powered:|Discoverable:|Pairable:|UUID:)' "$work/adapter" |
        head -n 24 | while IFS= read -r rx_line; do rx_diag "Adapter: $rx_line"; done
}
rx_log_errors() {
    for rx_log in bluez-log audio-log; do
        [ -r "$work/$rx_log" ] || continue
        grep -Ei 'error|fail|a2dp|endpoint|register|not supported|unknown option|invalid option' "$work/$rx_log" |
            tail -n 12 | while IFS= read -r rx_line; do rx_diag "$rx_log: $rx_line"; done
    done
}
rx_bluealsa_ready() {
    if run dbus-send --system --print-reply --reply-timeout=3000 --dest=org.freedesktop.DBus \
        /org/freedesktop/DBus org.freedesktop.DBus.NameHasOwner string:org.bluealsa > "$work/connect-result" 2>&1 &&
        grep -q 'boolean true' "$work/connect-result"; then return 0; fi
    run bluealsa-cli list-pcms > "$work/pcm" 2>/dev/null
}
rx_wait_sink() {
    rx_retry=0
    while [ "$rx_retry" -lt 10 ]; do
        kill -0 "$bluez" 2>/dev/null && kill -0 "$audio" 2>/dev/null || return 1
        if bt show > "$work/adapter" 2>&1 && rx_sink_uuid "$work/adapter" &&
            rx_bluealsa_ready; then
            rx_diag 'Local Audio Sink UUID registered; BlueALSA D-Bus service available'
            return 0
        fi
        rx_retry=$((rx_retry+1))
        sleep 1
    done
    return 1
}
rx_start_audio() {
    # First use the optional codecs the installed BlueALSA advertises. Fall
    # back to plain SBC A2DP sink if the endpoints fail to register.
    run bluealsa --help > "$result" 2>&1 || :
    capabilities=$(awk 'tolower($1)=="a2dp-sink:" {print tolower($0)}' "$result")
    set -- -S --device=hci0 --profile=a2dp-sink
    case "$capabilities" in *aac*) set -- "$@" --codec=aac ;; esac
    case "$capabilities" in *ldac*) set -- "$@" --codec=ldac ;; esac
    rx_diag "Starting BlueALSA $*"
    bluealsa "$@" </dev/null > "$work/audio-log" 2>&1 &
    audio=$!
    if rx_wait_sink; then return 0; fi
    rx_adapter_snapshot; rx_log_errors
    stop "$audio" || :; audio=
    rx_diag 'Retrying A2DP sink with mandatory SBC only'
    bluealsa -S --device=hci0 --profile=a2dp-sink --codec=sbc </dev/null > "$work/audio-log" 2>&1 &
    audio=$!
    rx_wait_sink
}
rx_start_stack() {
    # The firmware's BlueZ fork accepts --mode=sink; if it does not register
    # the service even though it remains alive, retry without the vendor flag.
    for rx_variant in sink default; do
        set -- -n --noplugin=sap --plugin=a2dp,avrcp
        [ "$rx_variant" != sink ] || set -- "$@" --mode=sink
        rx_diag "Starting bluetoothd $*"
        /usr/project/bluetoothd "$@" </dev/null > "$work/bluez-log" 2>&1 &
        bluez=$!
        controller_try=0
        while [ "$controller_try" -lt 8 ]; do
            kill -0 "$bluez" 2>/dev/null || break
            if bt show > "$work/adapter" 2>&1 && grep -q 'Controller ' "$work/adapter"; then
                # Keep the pairing window closed while endpoints register.
                if ! bt power on >&2; then break; fi
                bt discoverable off >&2 || :
                bt pairable off >&2 || :
                if rx_start_audio; then
                    # Temporary controller Class of Device: audio/rendering,
                    # Audio/Video major class, loudspeaker minor class.
                    if run hciconfig hci0 class 0x240414 > "$work/connect-result" 2>&1; then
                        rx_diag 'Requested speaker Class of Device 0x240414'
                    else
                        rx_diag 'Controller class command unavailable'
                    fi
                    rx_adapter_snapshot
                    return 0
                fi
                break
            fi
            controller_try=$((controller_try+1))
            sleep 1
        done
        rx_adapter_snapshot; rx_log_errors
        stop "$audio" || :; audio=
        stop "$bluez" || :; bluez=
        sleep 1
    done
    return 1
}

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
    if [ "$mode" = receiver ]; then
        emit STATUS 'Registering stereo audio sink'
        rx_start_stack || fail 'Audio Sink service not registered'
        return
    fi
    /usr/project/bluetoothd -n --noplugin=sap --plugin=a2dp,avrcp --mode=source </dev/null >&2 &
    bluez=$!
    i=0
    while [ "$i" -lt 8 ]; do
        kill -0 "$bluez" 2>/dev/null || fail 'Bluetooth service stopped'
        if bt show > "$result" && grep -q 'Controller ' "$result"; then
            bt power on >&2 || fail 'Cannot power up adapter'
            bluealsa -S --device=hci0 -p hfp-ag -p hsp-ag </dev/null >&2 &
            audio=$!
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
            if printf '%s' "$chunk" | grep -Eiq 'Authorize service (0000110[abcdef]-0000-1000-8000-00805f9b34fb)'; then
                printf 'yes\n' >&3
                rx_diag 'Authorized A2DP/AVRCP service'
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
# Return only device object paths with Connected=true. Do not ask other
# paired devices to connect, and never initiate a connection to a new device.
rx_connected_paths() {
    awk '
    /^[[:space:]]*object path "\/org\/bluez\/hci0\/dev_/ {
        p=$0;sub(/^.*object path "/,"",p);sub(/".*$/,"",p);
        if(p !~ /^\/org\/bluez\/hci0\/dev_[0123456789A-Fa-f][0123456789A-Fa-f](_[0123456789A-Fa-f][0123456789A-Fa-f])(_[0123456789A-Fa-f][0123456789A-Fa-f])(_[0123456789A-Fa-f][0123456789A-Fa-f])(_[0123456789A-Fa-f][0123456789A-Fa-f])(_[0123456789A-Fa-f][0123456789A-Fa-f])$/)p="";
        next
    }
    /^[[:space:]]*object path "/ { p="";next }
    /string "Connected"/ { test=1;next }
    test && /variant/ { if(p!="" && /boolean true/)print p;test=0 }
    ' "$1" | sort -u
}
rx_probe_link() {
    run dbus-send --system --print-reply --reply-timeout=3000 --dest=org.bluez / org.freedesktop.DBus.ObjectManager.GetManagedObjects > "$work/objects" 2>&1 || return 0
    rx_paths=$(rx_connected_paths "$work/objects")
    if [ -z "$rx_paths" ]; then
        if [ -n "$rx_observed" ]; then rx_diag 'No connected sender'; rx_observed=; rx_requested=; fi
        return 0
    fi
    if [ "$(printf '%s\n' "$rx_paths" | wc -l)" -ne 1 ]; then
        emit STATUS 'Disconnect extra senders'
        return 0
    fi
    rx_dev=$rx_paths
    rx_addr=$(printf '%s' "${rx_dev##*/dev_}" | tr '_' ':' | tr '[:lower:]' '[:upper:]')
    bt info "$rx_addr" > "$work/remote-info" 2>&1 || return 0
    grep -q 'Connected: yes' "$work/remote-info" || return 0
    rx_source=no
    if rx_source_uuid "$work/remote-info"; then rx_source=yes; fi
    rx_signature="$rx_addr source=$rx_source"
    if [ "$rx_signature" != "$rx_observed" ]; then
        rx_observed=$rx_signature
        rx_diag "Remote link connected; Audio Source UUID: $rx_source"
        grep -E '^[[:space:]]*(Name:|Alias:|Class:|Paired:|Trusted:|Connected:|UUID:)' "$work/remote-info" |
            head -n 20 | while IFS= read -r rx_line; do rx_diag "Sender: $rx_line"; done
    fi
    if [ "$rx_source" = yes ]; then emit STATUS 'Connected; waiting for stereo'
    else emit STATUS 'Connected; no Audio Source UUID'; fi
    if [ "$rx_source" = yes ] && [ "$rx_requested" != "$rx_dev" ]; then
        rx_requested=$rx_dev
        # ConnectProfile takes the remote Audio Source UUID (not local sink).
        # This is a request for the profile on an existing user-selected link.
        rx_diag 'Requesting A2DP Source profile on connected sender'
        run dbus-send --system --print-reply --reply-timeout=4000 --dest=org.bluez "$rx_dev"             org.bluez.Device1.ConnectProfile string:0000110a-0000-1000-8000-00805f9b34fb > "$work/connect-result" 2>&1 || :
        head -n 4 "$work/connect-result" | while IFS= read -r rx_line; do rx_diag "ConnectProfile: $rx_line"; done
    fi
    return 0
}
listen_receiver() {
    emit STATUS 'Checking Audio Sink service'
    if ! bt show > "$work/adapter" 2>&1 || ! rx_sink_uuid "$work/adapter"; then
        rx_adapter_snapshot; rx_log_errors; emit ERROR 'Audio Sink UUID missing'; return
    fi
    receiver_agent || { emit ERROR 'Pairing agent unavailable'; return; }
    bt pairable on >&2 && bt discoverable on >&2 || {
        receiver_hidden; emit ERROR 'Cannot enable discoverable mode'; return;
    }
    rx_adapter_snapshot
    if ! rx_sink_uuid "$work/adapter" || ! grep -Eq 'Discoverable:[[:space:]]+yes' "$work/adapter"; then
        receiver_hidden; emit ERROR 'Audio Sink or discovery not active'; return
    fi
    emit STATUS 'Audio sink ready; pair from PC'
    rx_observed= rx_requested=
    attempt=0
    while [ "$attempt" -lt 120 ]; do
        kill -0 "$audio" 2>/dev/null || fail 'Audio service stopped'
        agent_prompts
        receiver_pcm '' && { receiver_hidden; return; }
        rc=$?
        if [ "$rc" -eq 2 ]; then emit STATUS 'Disconnect extra senders'
        elif [ "$rc" -eq 3 ]; then emit STATUS 'Need supported stereo PCM'
        elif [ $((attempt%5)) -eq 0 ]; then rx_probe_link
        fi
        attempt=$((attempt+1))
        sleep 1
    done
    rx_adapter_snapshot; rx_log_errors
    receiver_hidden
    emit ERROR 'No stereo stream; remove and pair again'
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
