#!/bin/sh
[ "$1" = open ] || exit 1
case "$2" in
    /org/bluealsa/hci0/dev_12_34_56_78_9A_BC/hfpag/source) yes '123456789' | head -c 500000 ;;
    /org/bluealsa/hci0/dev_12_34_56_78_9A_BC/a2dpsnk/source) yes '1234567' | head -c 16000000 ;;
    *) exit 1 ;;
esac
