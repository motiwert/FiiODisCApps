#!/bin/bash
set -e
lv=../../third_party/lvgl
src=$lv/source/src
mkdir -p build
gcc -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -I$lv/include -I$lv/include/lvgl/src -DLV_CONF_INCLUDE_SIMPLE test_hebrew.c hebrew_*.c $src/font/lv_font{,_fmt_txt,_montserrat_14,_montserrat_20}.c $src/misc/lv_{bidi,txt,utils,mem,log,math,tlsf}.c -o build/test_hebrew
build/test_hebrew
