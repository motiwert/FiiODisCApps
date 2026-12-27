#!/bin/sh
# Emit a native 16-bit nonzero test stream, including more data than needed.
[ "$1" = open ] || exit 1
[ "$2" = /org/bluealsa/hci0/dev_12_34_56_78_9A_BC/hfpag/source ] || exit 1
# Repeated nonzero ASCII bytes interpreted as signed 16-bit samples.
yes '123456789' | head -c 500000
