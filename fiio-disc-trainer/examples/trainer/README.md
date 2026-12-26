# Trainer for SNOWSKY DISC

Requires third-party app firmware with the FiiO decoder. Extract Trainer-Plus-TF.zip to the TF card root, merging apps with any existing directory. Leave music in its existing folders. In File browser open apps/trainer/app.json and confirm installation. Launch Trainer from Home. Start with headphones off your ears and adjust the bottom volume controls cautiously.

Tap Open to browse the card. Tap a folder to enter it, Up for its parent or Back to cancel. Use the arrows to change pages. Show all includes unfamiliar extensions. Tap a file to start playback immediately. Play/Pause keeps the position. Previous rewinds the current track, or selects the preceding audio file when within two seconds of its beginning. Next selects the next recognized audio file. Both continue playing if already playing. The green + and - buttons transpose by one semitone even during playback. Tap the number to reset. For A minor to B minor select +2. Exit returns to the stock UI. Reopen after adding files. Swipe left while playing or paused for the elapsed/total-time slider and ±10s controls; swipe right outside the slider or tap Back to return. See the [seek guide](../../README.md#seek-within-the-current-track).

Hold either pitch or speed adjustment to repeat. Tap the Pitch or Speed value to reset that setting. The browser highlights the current track and returns to its page when reopening its folder.

Pitch ranges from −12 to +12 semitones, and speed from 25% to 400% (0.25×–4×) in steps of 5%. Tap the Speed value to reset to 100%. Tap the Pitch value to reset to zero. Both controls work during playback. Swipe up again to adjust fine tuning (±50 cents in 1-cent steps), volume, or save the HQ MP3. Try +2 and 75% to practice an A minor song in B minor at three-quarter speed. Extreme settings may produce audible artifacts.

This standalone player supports the DISC DAC and Bluetooth transmit. It cannot modify the stock player's stream. It estimates the original key using decoded PCM before pitch/tempo changes, and shows the transposed key. Save exports to a new MP3 beside the source, using the selected pitch, cents and speed. See the [usage guide](../../README.md#save-a-high-quality-mp3). Playback depends on the firmware decoder and DAC. Only mono or stereo sources are accepted. Show all also lists non-audio files, so choose audio files only. The browser can be tested with `gcc test_browser.c -o build/browser-test && build/browser-test` after building the app. Hebrew filenames and folder names use embedded Noto Sans Hebrew with LVGL bidirectional text. Other scripts and vowel mark placement may be limited. Run `bash check-hebrew.sh` from examples/trainer to test the fonts and text order. Large shifts or complex material may sound rough, especially on percussion. Device performance and firmware compatibility are unverified.

## Build in WSL

From the repository root run `./scripts/build.sh trainer` with SDK_ROOT set to the SDK checkout. The script prepares the pinned C++ compiler and LAME and links the optional exporter against the DISC V2.73 C++ runtime. The complete package is `dist/Trainer-Plus-TF.zip`. See [BUILDING.md](../../../BUILDING.md).

Based on the wooden_fish example (decoder, PCM, display, input and build code) from https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application at 6289c1dde513f51773eb4c9e9f6382515e772755.

From examples/trainer run the host DSP test with

    gcc -O2 -ffunction-sections -Wl,--gc-sections -I../../include -I../../third_party/fiio_decoder/include test.c -lm -o build/test
    ./build/test

The test substitutes a frequency counter for hardware output. It checks 592 pitch, cents and speed combinations covering every 5% speed step, the octave limits and all pitches at representative speeds, stereo equality, frame count and exact bypass at zero pitch and 100% speed.

See [Bluetooth setup](Bluetooth.md) for wireless playback.

The Plus version uses a 24-tap band-limited resampler, a raised-cosine crossfade and normalized stereo waveform matching. Neutral playback bypasses filtering. Large pitch or tempo changes can still color complex recordings and stretch percussion. The extra processing may be demanding for high sample rates. For host measurements run `gcc -O3 quality.c -lm -o build/quality && build/quality` after building.

Key detection uses a bounded-memory FFT, pitch-class accumulation and major/minor profile correlation (not libKeyFinder). Compile `gcc -O2 test_key.c -lm -o /tmp/test-key` and run it for all 24 isolated triad tests. It is approximate and requires real-song and on-device validation.
