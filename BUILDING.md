# Building and testing the DISC apps

Use an x86-64 Linux machine or WSL2. Keep both checkouts on a Linux filesystem so that the cross-compiler keeps its executable permissions. You need Git, Bash, GNU Make, GCC/G++, binutils, Python 3, Zip, curl and dpkg-deb. Trainer export host tests also use FFmpeg and the host LAME shared library (e.g. `libmp3lame0` on Debian/Ubuntu).

## Set up the SDK

Run from the root of this repository. Use a separate checkout for the [SNOWSKY DISC SDK](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application). The scripts default to `../disc-sdk`.

```bash
git clone https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application.git ../disc-sdk
git -C ../disc-sdk checkout 6289c1dde513f51773eb4c9e9f6382515e772755
```

If you already have the SDK, set `export SDK_ROOT=/path/to/snowsky_disc_third_party_application` instead. Use the pinned revision for binary comparisons. The bundled MIPS GCC may require the host library `libisl.so.19` from Debian's libisl19 package. If it is installed outside the system path, add the directory containing it to `LD_LIBRARY_PATH`.

## Build

```bash
# Build all seven apps
./scripts/build.sh

# Build one or more selected apps
./scripts/build.sh theremin trainer

# Rebuild and compare every unpacked file with the published packages
VERIFY=1 ./scripts/build.sh
```

Builds use fresh subdirectories under `dist/` and leave the SDK unchanged. Each ZIP in `dist/` contains a complete card-ready app. The build script never overwrites published packages. Verification checks package contents independently of ZIP timestamps.

Trainer additionally prepares pinned Debian cross C++ compiler headers and LAME, plus the exact V2.73 runtime libraries for link compatibility; see `scripts/prepare-export-deps.sh`. The runtime libraries are not bundled. Both optional shared libraries are compiled with `-mnan=2008` (the V2.73 loader rejects legacy-NaN DSOs); the existing playback executable retains the SDK ABI. Set `DISC_ROOTFS` to an extracted V2.73 root filesystem to use its libraries rather than downloading them. The dependency cache defaults to `dist/export-deps`; override with `EXPORT_DEPS`.

For byte-for-byte verification, use the pinned toolchain with the SDK checkout at `/tmp/sdk` and set `SDK_ROOT=/tmp/sdk`. The linker embeds the absolute path to `crt1.o` in the executable, so the same SDK at another location can produce a different build ID.

## Test

Run these commands from the repository root with the same SDK checkout. The host suite needs GCC and the SDK headers and LVGL sources. It runs without a player or a Bluetooth adapter.

```bash
./scripts/test.sh
SANITIZE=1 ./scripts/test.sh
sha256sum -c downloads/SHA256SUMS
```

The second run enables AddressSanitizer and UndefinedBehaviorSanitizer for the app and test code. Install the GCC runtime libraries for both sanitizers if needed. The SDK's LVGL library is built separately without instrumentation. Test programs, simulated card files, screenshots and Trainer frequency results stay in a fresh directory under `dist/test.*/`. The two player tests each inject one expected PCM write failure.

| Area | What the host tests check |
| --- | --- |
| System Tools | Simulated USB/ALSA scan and re-scan, capture enumeration, native PCM negotiation, partial reads, overrun recovery, sample levels, WAV and report integrity, cancellation, shared Bluetooth reconnect and discovery fallback, HFP/HSP PCM probing, local Audio Sink UUID/service registration gate, connected-source profile request, receiver waiting-screen diagnostics, incoming A2DP receiver native stereo PCM/WAV and 24-bit packing, USB role switch guards and restoration, powered-state read-only diagnostic snapshot/report, USB-only capture, raw touch protocols, and UI navigation |
| Trainer | 592 pitch, cents and tempo combinations across ±12 semitones, ±50 cents and 25–400% speed, duration, stereo passthrough, control changes and restoring normal playback |
| Visualizations (plasma) | Stereo bass/treble peaks, touch attraction, decay, animation rollover, hiding controls, four-mode switching without playback restart, FFT frequency and amplitude at six sample rates, spectrogram history, stereo scope and silence |
| Theremin | 225 note, tone and octave combinations, gain, glide, release, button taps and silencing a held note after an output change |
| Both players | Short tracks, invalid decoder results, output errors, pause/resume without losing samples, EOF, restart, Hebrew filenames, scrolling and sparse files larger than 2 GiB |
| Bluetooth | Simulated routing, partial writes, underruns, retry limits, disconnects, fragmented helper messages and shared preference migration, damaged records, manual-start reconnect, failure, cancel-to-discovery and explicit disconnect across Bluetooth playback apps and Recorder headset mode |
| Files system view | Separate read-only root/persistent-data mode, symlink target navigation, TF-only copy with pinned paths, mount guards, no overwrite, skipped links/special entries, cancellation and preservation of originals |
| Files | Copy, move, rename, interrupted reads, cancellation, folder boundaries, UTF-8 pagination, keyboard input, scrolling, delete confirmation, replaced items, nonempty folders, PNG, progressive JPEG, BMP, GIF, transparency, scaling and invalid images |
| Recorder | Simulated Bluetooth discovery and pairing, HFP and HSP microphone filtering, touch controls, fragmented samples, WAV rate and pitch, headset replay and reconnection, confirmed deletion, older memo conversion, storage failures, disconnects and timeouts; A2DP source selection, native stereo 16/24/32-bit WAV and receiver preview |
| Toolbox | All 732 keyboard chord/inversion combinations, complete guitar shape pitch classes, exact reverse chord lookup, reference frequency, metronome sample clock, BT/wired routing, screen navigation and touch input |
| Toolbox BT tuner | 336 pitch/harmonic cases across 8/16 kHz, cents calibration, silence and noise, fragmented PCM, connected-headset reuse without discovery, HFP/HSP filtering, listen/pause/resume, disconnect/timeouts and UI |
| Trainer wired PCM | Repeated seek/reopen; zero and partial kernel writes; interrupted writes and XRUN recovery; bounded stall failure, real-time output pacing, safe failed reopen |
| Trainer seeking | Diagnostic WAV ABI probe for fractional, seconds, percent, millisecond and duration-unit seeks; unsupported-unit fallback, source timeline, playback/paused seek, queued PCM discard and slider drag isolation |
| Trainer MP3 export | Output naming, duration, pitch and stereo at standard settings, fractional-semitone settings and octave/speed extremes, 320 kbps encoding, unsupported rates, cancellation, error handling and no overwrite |
| Trainer key detection | All 24 isolated major/minor reference triads, silence and key transposition |
| MP3 tags in Files | ID3v2.3 and v2.4, creating tags, Hebrew and Unicode, preserved audio and artwork, canceled saves, short reads and stale files |

The shared [test programs](tests/) compile against each corresponding app. App-specific tests live alongside the source. All seven UIs run on simulated 360 × 360 displays. Touch tests cover full-page up/down gestures, rotation-aware animated horizontal exits (finger tracking, snap-back and completion) and safeguards on playing surfaces, recording and edits, button actions after scrolling, Trainer slider gesture isolation, track-position screen, live original/transposed key labels, pitch/export and both players’ natural completion auto-next (including end of folder, skipped non-audio entries, pause and error paths), Toolbox tools and BT tuner, Recorder headset and input selection, and Theremin settings without triggering a note.

### Test the export with the firmware loader under QEMU

With an extracted V2.73 root filesystem and `qemu-mipsel` (or a static binary), run:

```bash
export DISC_ROOTFS=/path/to/extracted-disc-v273
./scripts/build.sh trainer
./scripts/test-mips-export.sh dist/Trainer-Plus-TF.zip
```

Set `QEMU_MIPSEL` to an alternative QEMU executable if needed. This test validates the NaN2008 ELF attributes, loads both packaged DSOs from the app's RUNPATH using the firmware's own dynamic loader, and runs the MP3 export tests on MIPS without a device decoder or DAC. If FFmpeg is installed it checks decoded duration and channel frequencies too.

### Test the visualization DSP with the firmware loader

With the same SDK, V2.73 rootfs and MIPS emulator, run `./scripts/test-mips-visualizations.sh`. It checks the PCM ring and spectrum, spectrogram and oscilloscope calculation on MIPS; it does not measure hardware display frame rate.

### Check on the DISC

Use a backed-up card and start at low volume. These checks require physical hardware.

1. Launch and exit each app. Scroll past the last track, then tap a Hebrew filename and check that the highlighted track plays.
2. Swipe between control pages on the playback, editing and music-tool apps; ensure swiping over a button does not activate it and state persists between pages. Swipe right from each app’s controls to exit; confirm the screen follows your finger, and a short drag slides back without exiting. Verify playing-pad/Plasma gestures and protected recording/export/edits do not exit. Enable Auto next in Trainer and Visualizations and let a short track finish; verify the next audio file starts, and that the last file, Pause, and error paths do not advance. Test Trainer at +2 semitones and 75%, then at ±12 semitones and 25%/400% speed; try ±50 cents, reset the values, pause/resume, and use Previous to rewind then select the preceding track. While playing, swipe left for Track position; jump backward/forward via slider and 10-second buttons, repeat while paused, and check elapsed/total time at different tempos. Swipe right outside the slider to return. In Visualizations, select a song and switch between all four views without stopping it. Try a loud and quiet passage, tap the view to show controls, and verify smooth playback and rendering on wired and Bluetooth outputs.
3. Pair a headset in one playback app, launch a different app, verify no Bluetooth startup before tapping Bluetooth, then check shared address and volume. During reconnection tap Cancel and verify discovery; power the headset off and verify failed reconnect also opens discovery. Select a new device and confirm the shared preference updates. Turn Bluetooth off and verify the next app scans instead of reconnecting. Repeat with Recorder Headset mic, and verify stereo receiving stays separate.
4. In Theremin, slide on both axes, lift your finger and check for silence. Test wired and wireless output separately.
5. In Files, copy a test folder and compare the files on a computer. Cancel a second copy and confirm the original is unchanged. A canceled folder copy can leave completed files in the destination.
6. Open a transparent PNG, a JPEG, a BMP and a GIF in Files. Check the aspect ratio and the first GIF frame. Cancel deletion of a disposable file, then confirm deletion and check that only that file disappears. Try deleting a nonempty folder and verify that its contents remain.
7. On a spare copy of an MP3 with cover art, edit the artist and track. Cancel once, then save and reopen the file. Verify playback, artwork and new values after a library update.

8. In Recorder, connect an HFP headset, speak for ten seconds and tap **Stop & save → Play**. Check voice pitch and duration. Choose **Delete → Keep** and **Record again**. Save a second memo and confirm its deletion. Verify that the first memo still plays at normal speed in the DISC file browser. Test headset disconnection and reconnection during review. If an old Recorder WAV is available, use **Old WAVs → Convert** and compare the copy with the original. Then choose **BT audio receiver**, pair from a phone or PC, note the codec and rate, record a short stereo test signal, and check the saved WAV on a computer. Verify both channels, duration, wired preview, repeat recording, and sender disconnection.

9. In Toolbox, check reference pitches against an instrument, metronome timing, all tool pages, chord voicings and exit. Check Trainer key detection against known tracks at zero and +2 semitones. Test short and modulating tracks; treat estimates as approximate. In Toolbox test each guitar/violin string, all chromatic selectors, octave and volume buttons.
10. In Toolbox, pair a Bluetooth headset, test each sound preview and separate wired/BT volumes. Open BT tuner, verify the previous output stops and the currently connected headset microphone opens without searching or pairing again. Tune an open guitar or violin string and pause/resume. Press Back and verify Bluetooth playback still works without reconnecting. Disconnect the headset, enter the tuner and check that it displays Bluetooth not connected.
11. In Trainer, export a disposable +2/75% example. Confirm the file is named correctly and the original remains unchanged. Play the exported MP3 in the stock player; compare its duration and pitch. Test cancellation, insufficient space and duplicate export.

12. In System Tools, save an initial report, plug in a USB audio device and rescan. Save the updated report, select a capture interface, test its level, and record a native WAV. Compare the audio on a PC. Connect a headset under Bluetooth mic, run a live test and record the native WAV, save a report, then exit and reopen to verify shared reconnection. Test Bluetooth Audio receiver using an external sender, check the stereo codec/rate/levels and native WAV, and verify switching back to headset mode. With all USB accessories unplugged, try temporary host mode in USB mic test if offered; connect only a USB microphone, rescan and record the USB input, unplug the microphone, and restore the original role. Run Touch test with one and two fingers and save the maximum-contact result. Actual USB audio input and hardware multitouch are not assumed.

13. In Files, choose **Tools → System /** and **/usr/data**. Verify the RO indicator, browse directories and read a harmless text file. Use Copy to TF and paste into a disposable card folder. Confirm that the original remains unchanged and that editing controls are absent in system mode. Check link handling and return to TF mode.

## Update downloads

After testing, copy the changed ZIP from `dist/` into the corresponding `fiio-disc-*/downloads/` folder. Run `python3 scripts/bundle.py` to rebuild the combined archive and SHA-256 list, then run verification again. The three older root ZIP links are retained for existing users. The app directories contain the current packages.

Each app's source folder includes its own Makefile, app manifest, icon, tests and third-party notices. Keep its matching Bluetooth helper with the executable where applicable. Do not publish device-specific `.last-bt` files.
