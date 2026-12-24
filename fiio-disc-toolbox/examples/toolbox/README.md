# Toolbox source

See [installation and usage](../../README.md).

`theory.h` holds musical theory formulas, note spelling and guitar voicing
search. `reference.h` contains the sample-clock reference tone, isolated chord,
scale drill and metronome renderer. `main.c` uses LVGL and a separate, stoppable
PCM worker so the touchscreen stays responsive. Wired output uses the same
TinyALSA / hardware interface as Theremin. Tuning uses directly selectable
strings or chromatic notes and octave controls. The shared 0–10 volume control
uses hardware DAC attenuation; test actual volume on the device.

From repository root, set SDK_ROOT to the pinned SDK path (or use ../disc-sdk):

    ./scripts/build.sh toolbox
    ./scripts/test.sh

Host DSP/theory tests also work without the SDK:

    gcc -std=gnu11 -O2 test_toolbox.c -lm -o /tmp/test-toolbox
    /tmp/test-toolbox

The target binary and manifest are packaged in `dist/Toolbox-TF.zip`.
No firmware flashing is needed. The app is MIT-licensed with separately
licensed dependencies; see the notices folder and repository license.
