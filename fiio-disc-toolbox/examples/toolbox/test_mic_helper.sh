#!/bin/sh
# Standalone test fixture, installed beside the host test only.
while IFS="$(printf '\t')" read -r operation address; do
    case "$operation" in
        SCAN)
            printf 'STATUS\tSearching\nDEVICE\t12:34:56:78:90:AB\tpaired\tTest headset\n'
            printf 'DEVICE\t00:11:22:33:44:55\tnew\tOther\nLIST\t\n'
            ;;
        CONNECT)
            [ "$address" = "12:34:56:78:90:AB" ] || exit 1
            printf 'STATUS\tChecking voice profile\nMIC\t/org/bluealsa/hci0/dev_12_34_56_78_90_AB/hfpag/source\t8000\n'
            ;;
    esac
done
