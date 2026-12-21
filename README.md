# FiiO DISC Apps

Two independent apps for the **FiiO SNOWSKY DISC** round touchscreen. Use **Trainer** to practice a song in a different key or at a slower tempo. Use **Plasma** to turn music into a touch-responsive light show.

| App | Download for the TF card | Source |
| --- | --- | --- |
| Trainer | [Trainer-BT-TF.zip](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-trainer/downloads/Trainer-BT-TF.zip) | [Trainer source](fiio-disc-trainer/examples/trainer/) |
| Plasma | [Plasma-BT-TF.zip](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-plasma/downloads/Plasma-BT-TF.zip) | [Plasma source](fiio-disc-plasma/examples/plasma/) |

## Installation

You need a SNOWSKY DISC running firmware with third-party app support and a microSD (TF) card.

1. Download either or both ZIP files above.
2. Extract them to the root of the card. Merge the `apps` folders and keep each app's files together.
3. On the DISC, open **File Browser** and select `apps/trainer/app.json` or `apps/plasma/app.json`.
4. Confirm installation, then launch the app from the home screen.

Both apps play music directly from the card and support Hebrew filenames. Tap **Open** to browse your folders and select a track. Audio format support depends on the firmware decoder. Tap **Exit** to return to the stock player.

## Trainer

![Trainer showing pitch, speed and the Hebrew file browser](fiio-disc-trainer/Trainer-UI.png)

Try practicing a song in **A minor** in **B minor** at three-quarter speed. Set **Pitch** to **+2** and **Speed** to **75%**. The original file stays unchanged.

| Control | Range | Tap the value to reset |
| --- | --- | --- |
| Pitch | −6 to +6 semitones | 0 |
| Speed | 50% to 150% in 5% steps | 100% |

Hold **+** or **−** to adjust continuously. Large changes can introduce audible artifacts, especially on vocals and percussion.

## Plasma

![Plasma showing playback controls and filaments following a touch](fiio-disc-plasma/Plasma.png)

Bass makes the center pulse. Treble adds movement to the filaments. Drag your finger across the globe to draw the light toward it, even when no music is playing. The controls hide during playback. Tap the globe to bring them back.

[Watch the simulated Plasma demo](fiio-disc-plasma/Plasma-demo.mp4)

> **Photosensitivity warning** — Plasma contains flickering light.

## Bluetooth headphones and speakers

The DISC closes the stock Bluetooth connection when a third-party app starts. Both apps can start Bluetooth again from their own controls.

1. Lower the volume on your headphones or speaker and put it in pairing mode.
2. Tap the **Bluetooth** icon between **Exit** and **Open**. Opening this screen stops playback.
3. Select your device and wait for **Connected**. Tap **Back** and leave Bluetooth switched on.
4. Check that the Bluetooth button is blue, then open a track or press **Play**.

The apps use A2DP with the SBC codec and support pairing without a PIN. You may need to select your device again after restarting the app. Bluetooth compatibility can vary by firmware and receiver.

## Build from source

On Linux or WSL, run these commands from the root of this repository. The [SNOWSKY DISC SDK](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application) supplies the MIPS cross-compiler and device libraries.

```bash
git clone https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application.git ../disc-sdk
git -C ../disc-sdk checkout 6289c1dde513f51773eb4c9e9f6382515e772755

for app in trainer plasma; do
    cp -R "fiio-disc-$app/examples/$app" ../disc-sdk/examples/
    make -C "../disc-sdk/examples/$app" package
done
```

Each build creates a card-ready `apps` folder under `../disc-sdk/examples/<app>/build/tfcard/`. See the [Trainer notes](fiio-disc-trainer/examples/trainer/README.md) and [Plasma notes](fiio-disc-plasma/examples/plasma/README.md) for test instructions and dependencies.

## Feedback and credits

[Report an issue](https://github.com/motiwert/FiiODisCApps/issues) with the app name, DISC firmware version and steps to reproduce it. For audio issues, include the file format and whether you used wired or Bluetooth output.

These are unofficial community apps based on the SDK's Wooden Fish example. See the third-party notices for [Trainer](fiio-disc-trainer/examples/trainer/notices/) and [Plasma](fiio-disc-plasma/examples/plasma/notices/).
