# Plasma for FiiO SNOWSKY DISC

Plasma turns music into glowing filaments on the DISC touchscreen. Bass expands the center and treble adds movement. Drag a finger across the globe to attract the light, or tap to toggle playback controls.

![Plasma controls and touch response](Plasma.png)

[Download Plasma for the TF card](downloads/Plasma-Plus-TF.zip) · [Watch a simulated demo](Plasma-demo.mp4) · [Bluetooth pairing guide](examples/plasma/Bluetooth.md)

## Install

Use DISC firmware with third-party app support. Extract the download to the card root and open `apps/plasma/app.json` in File Browser. Confirm installation and launch Plasma. Start at low volume. Tap **Open** to choose a song. For Bluetooth, tap the Bluetooth icon first and select your headphones.

Plasma contains flickering light. Avoid use if sensitive to flashing visuals. The app runs its own player. Bluetooth routing and touch were tested in simulation. Performance and pairing on physical hardware remain unverified.

## Build on Linux or WSL

Run the following from the repository root.

```sh
git clone https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application.git ../disc-sdk
git -C ../disc-sdk checkout 6289c1dde513f51773eb4c9e9f6382515e772755
cp -R examples/plasma ../disc-sdk/examples/
make -C ../disc-sdk/examples/plasma package
```

See [build and test notes](examples/plasma/README.md) and [third-party notices](examples/plasma/notices/).
