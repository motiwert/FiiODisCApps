# Visualizations for FiiO SNOWSKY DISC

Copy apps/plasma from Visualizations-TF.zip to the card root under apps. On third-party app firmware, open apps/plasma/app.json in File Browser and confirm. This replaces the previous Plasma installation and retains its internal folder.

Tap Open to browse the TF card. Choose a track to start playback. Start with headphones off your ears and check volume. Play/Pause resumes at the same position. Previous restarts the track, or selects the prior audio file if within the first two seconds. Next selects the following audio file. Both continue playing if playback was active.

Tap the view name to select Plasma, Spectrogram, Spectrum analyzer or Oscilloscope without changing playback. Drag on the globe to gather electric filaments under your finger, even in silence. Hold or drag to hide the controls, or wait about 3.4 seconds during playback. A quick tap on the globe toggles the controls. Swipe right on the controls to return to the stock interface.

Bass expands the central electrode and brightens the arcs. High frequencies increase their movement and fine detail. Visualizations analyzes its own decoded stereo PCM before DAC volume adjustment. The firmware suspends the stock player while an app runs. Audio formats depend on the firmware decoder. The display contains flickering light. Avoid use if sensitive to flashing visuals.

## Building

Copy this source directory to `examples/plasma` at the root of the SNOWSKY DISC SDK, then run `make -C examples/plasma package` on Linux or WSL. The card payload appears in examples/plasma/build/tfcard. The bundled compiler may need libisl19. Based on the wooden_fish example from https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application at 6289c1dde513f51773eb4c9e9f6382515e772755.

From examples/plasma run `bash demo.sh` with GCC and FFmpeg to run the legacy Plasma preview. Run test_visualizer.c through the repository test suite for frequency, stereo and graph tests. Run `bash check-hebrew.sh` and `gcc test_browser.c -o build/browser && build/browser` for the font and directory tests. Actual frame rate, latency and device compatibility are unverified.

Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved. See notices for third-party credits.

See [Bluetooth setup](Bluetooth.md) for wireless playback.
