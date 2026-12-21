# Trainer for FiiO SNOWSKY DISC

Practice a song in a different key or at a slower tempo. Trainer plays audio directly from your TF card and leaves the original files untouched.

![Trainer home screen, playback controls and Hebrew file browser](Trainer-UI.png)

## Install

Use DISC firmware with third-party app support and the FiiO decoder. Copy the complete `apps/trainer` folder from the TF package to the card, open `apps/trainer/app.json` in File Browser and confirm installation. Start at low volume. Trainer takes over playback and supports wired headphones and Bluetooth.

[Download Trainer for the TF card](downloads/Trainer-Plus-TF.zip) · [Bluetooth pairing guide](examples/trainer/Bluetooth.md)

Bluetooth routing was tested with simulated audio devices. Pairing and playback on the DISC still need verification.

## Practice

1. Tap **Open** and select an audio file. The browser supports Hebrew filenames. **Show all** reveals other extensions. Playback depends on the firmware decoder.
2. Adjust **Pitch** by up to six semitones in either direction. For A minor to B minor use **+2**.
3. Set **Speed** between 50% and 150% in 5% increments. Try **75%** to practice a difficult passage.
4. Hold a plus or minus button to repeat. Tap the value to reset that row.

## Build on Linux or WSL

From this repository's root, run the following commands in a Linux filesystem with Git, Make and the SDK compiler dependencies installed.

```sh
git clone https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application.git ../disc-sdk
git -C ../disc-sdk checkout 6289c1dde513f51773eb4c9e9f6382515e772755
cp -R examples/trainer ../disc-sdk/examples/
make -C ../disc-sdk/examples/trainer package
```

The TF card files are in `../disc-sdk/examples/trainer/build/tfcard/`. See the [build and test notes](examples/trainer/README.md) for host tests and limitations. The latest UI was rendered with LVGL on a host computer. Device testing is still needed.

## Credits

Trainer uses the SDK's wooden_fish example and hardware interface. The SDK supplies the compiler, libraries and device drivers separately. Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved. See [third-party notices](notices/) for LVGL, lv_drivers, FreeType, tinyalsa and Noto Sans Hebrew. No additional license is granted for upstream components.
