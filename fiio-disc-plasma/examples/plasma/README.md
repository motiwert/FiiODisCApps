# Plasma for FiiO SNOWSKY DISC

Copy apps/plasma from Plasma-Plus-TF.zip to the card root under apps. On third-party app firmware, open apps/plasma/app.json in File Browser and confirm. This installs separately from Trainer.

Tap Open to browse the TF card. Choose a track to start playback. Start with headphones off your ears and check volume. Previous and next select an adjacent file and stop playback. Tap Play to start it. Stop resets playback to the beginning.

Drag on the globe to gather electric filaments under your finger, even in silence. Hold or drag to hide the controls, or wait about 3.4 seconds during playback. A quick tap on the globe toggles the controls. Tap Exit to return to the stock interface.

Bass expands the central electrode and brightens the arcs. High frequencies increase their movement and fine detail. Plasma analyzes its own decoded stereo PCM before DAC volume adjustment. The firmware suspends the stock player while an app runs. Audio formats depend on the firmware decoder. The display contains flickering light. Avoid use if sensitive to flashing visuals.

## Building

Copy this source directory to `examples/plasma` at the root of the SNOWSKY DISC SDK, then run `make -C examples/plasma package` on Linux or WSL. The card payload appears in examples/plasma/build/tfcard. The bundled compiler may need libisl19. Based on the wooden_fish example from https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application at 6289c1dde513f51773eb4c9e9f6382515e772755.

From examples/plasma run `bash demo.sh` with GCC and FFmpeg to check the frequency response and render a simulated 25 fps preview using a synthesized audio loop and scripted touch. Run `bash check-hebrew.sh` and `gcc test_browser.c -o build/browser && build/browser` for the font and directory tests. Actual frame rate, latency and device compatibility are unverified.

Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved. See notices for third-party credits.

See [Bluetooth setup](Bluetooth.md) for wireless playback.
