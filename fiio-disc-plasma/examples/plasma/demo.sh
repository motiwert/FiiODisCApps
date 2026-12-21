#!/bin/bash
set -eu
mkdir -p build
gcc -O2 -ffunction-sections -Wl,--gc-sections -I../../include -I../../third_party/fiio_decoder/include demo.c -lm -o build/demo
build/demo >build/demo.raw
ffmpeg -y -loglevel error -f rawvideo -pix_fmt bgra -s 360x360 -r 25 -i build/demo.raw -f s16le -ar 48000 -ac 1 -i build/demo.pcm -c:v libx264 -pix_fmt yuv420p -crf 16 -c:a aac -movflags +faststart build/Plasma-demo.mp4
