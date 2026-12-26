# Theremin for FiiO SNOWSKY DISC

Play a continuous tone with one finger. Start with headphones off your ears and touch near the bottom of the display. Use wired headphones for the quickest response. Bluetooth adds audible delay.

## Installation

Extract Theremin-TF.zip to the card root. On a DISC with third-party app firmware, use File Browser to open `apps/theremin/app.json`, confirm installation and launch Theremin from Home. Keep the complete folder together.

## Playing

- Slide right to raise pitch, left to lower it. The center is A4 (440 Hz) on the default range. Each vertical line marks a semitone. Slide between lines for continuous pitch or rock your finger sideways for vibrato.
- Slide up for louder sound, down for quieter sound. Lift your finger to fade out. The first touch sets pitch and volume immediately, so start low on the screen.
- The display shows the nearest note, actual target frequency, cents above or below that note and a relative volume percentage. A cent is one hundredth of a semitone. The wave is a visual guide.
- Tap **Settings**, then **−** or **+** to change octave. The available ranges are A2–A4, A3–A5 and A4–A6. Tap the tone name to cycle through Classic, Pure and Reed.
- Swipe up in Settings and tap Bluetooth to pair a no-PIN A2DP receiver. Select it, wait for Connected, then go Back. Lower the receiver volume before playing. The app shares the last connected device and volume in `apps/.last-bt` on the TF card. Tap Bluetooth to reconnect; Cancel or failure opens the device search. Turning Bluetooth off clears the shared choice.
- Swipe right in Settings to return to Home. The instrument runs independently of the firmware music player and uses physical touch, with no proximity sensing.

## Building and testing

Copy this source directory to `examples/theremin` in the [SDK](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application) root under Linux or WSL. This app uses the wooden_fish example's screen, PCM and radio support from commit 6289c1dde513f51773eb4c9e9f6382515e772755. Run the following commands from the SDK root.

```bash
make -C examples/theremin package
cd examples/theremin
gcc -O2 test_synth.c -lm -o build/test_synth
build/test_synth
gcc -O2 demo.c -lm -o build/demo
build/demo | ffmpeg -f s16le -ar 48000 -ac 1 -i - build/Theremin.wav
```

The card payload is under `examples/theremin/build/tfcard/`. The demo plays Classic, Pure and Reed for four seconds each. The synthesizer runs at 48 kHz. Actual latency, Bluetooth and device operation have yet to be verified on hardware.

Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved. See notices for third-party credits.
