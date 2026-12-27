# FiiO DISC Apps

Seven community apps for the round touchscreen on the **FiiO SNOWSKY DISC**. Play a tune with one finger, practice a song in a different key, turn music into a light show, organize your TF card, record a voice memo through a Bluetooth headset, use offline musician's tools, or inspect the hardware.

**[Download all seven apps](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/downloads/DISC-Apps.zip)** · [Installation](#installation) · [Build from source](BUILDING.md) · [SHA-256 checksums](downloads/SHA256SUMS)

| App | What it does | Install package | Code |
| --- | --- | --- | --- |
| [Theremin](fiio-disc-theremin/) | Play continuous notes by moving your finger | [Theremin ZIP](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-theremin/downloads/Theremin-TF.zip) | [Source](fiio-disc-theremin/examples/theremin/) |
| [Trainer](fiio-disc-trainer/) | Change pitch and tempo independently; estimate keys; export high-quality MP3 | [Trainer ZIP](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-trainer/downloads/Trainer-Plus-TF.zip) | [Source](fiio-disc-trainer/examples/trainer/) |
| [Visualizations](fiio-disc-plasma/) | Interactive plasma, live spectrogram, spectrum analyzer and oscilloscope | [Visualizations ZIP](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-plasma/downloads/Visualizations-TF.zip) | [Source](fiio-disc-plasma/examples/plasma/) |
| [Files](fiio-disc-files/) | Manage card files, browse system files read-only, edit MP3 tags and preview files | [Files ZIP](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-files/downloads/Files-TF.zip) | [Source](fiio-disc-files/examples/files/) |
| [Musician's Toolbox](fiio-disc-toolbox/) | Metronome, reference pitches, scales, chords, circle of fifths, Bluetooth playback and headset tuner | [Toolbox ZIP](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-toolbox/downloads/Toolbox-TF.zip) | [Source](fiio-disc-toolbox/examples/toolbox/) |
| [Recorder](fiio-disc-recorder/) | Record Bluetooth headset voice memos or incoming stereo audio | [Recorder ZIP](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-recorder/downloads/Recorder-TF.zip) | [Source](fiio-disc-recorder/examples/recorder/) |
| [System Tools](fiio-disc-systemtools/) | USB microphone/host-mode tests, Bluetooth microphone and receiver diagnostics, audio capture and touchscreen testing | [System Tools ZIP](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-systemtools/downloads/System-Tools-TF.zip) | [Source](fiio-disc-systemtools/examples/systemtools/) |

## Installation

Use DISC firmware with third-party app support and a backed-up microSD (TF) card. The ZIPs include compiled binaries and the files each app needs.

1. Download the combined ZIP or choose individual apps above.
2. Extract to the card root. Merge the `apps` folder with any existing one. Keep the complete folder for each app, including its bundled shell scripts.
3. On the DISC, open **File Browser** and select **apps → app name → app.json**. For example, open `apps/theremin/app.json`.
4. Confirm installation for each app you want, then launch it from Home. Start at low volume.

To update, exit the app, copy the new files over the same folder and reinstall from its manifest. Preserve `apps/.last-bt` if you want to keep the shared saved Bluetooth device.

## Larger touch controls

Swipe up or down to move between full-screen control pages. Trainer has separate playback/Bluetooth, pitch/tempo and fine-tuning/save pages. Toolbox separates tools, note selection, diagrams and options. Visualizations uses swipeable playback/audio controls, Recorder has a swipeable home and headset list, and Files retains its vertically draggable list with larger actions. Theremin has separate swipeable settings so playing gestures never change pages. **Swipe right on the app controls to exit**: the screen follows your finger and slides off-screen on release; a short swipe returns it to its original position. Theremin requires Settings, and Visualizations requires visible controls so playing/Plasma gestures remain available. Finish or cancel an active file edit, export or recording before exiting.

## Theremin

![Theremin pitch guides and live note display](fiio-disc-theremin/Theremin.png)

Start near the bottom of the pad. Slide right to raise pitch and up to increase volume. Lift your finger to fade out. The center starts at A4 (440 Hz). Rock your finger sideways for vibrato, open **Settings** to tap **−** or **+** to change octave, and tap the tone name to switch between Classic, Pure and Reed.

[Listen to the three tones](fiio-disc-theremin/Theremin.wav) · [Playing guide](fiio-disc-theremin/examples/theremin/README.md)

## Trainer

![Trainer playback, pitch, fine tuning and track position](fiio-disc-trainer/Trainer-UI.png)

To practice a song in A minor in **B minor at three-quarter speed**, set **Pitch** to **+2** and **Speed** to **75%**. The original file stays unchanged. Swipe up twice to **Fine tuning & save**, then tap **Save MP3** to render both settings to a new MP3 in the same folder, e.g. `kuku+2x75%.mp3`.

- Adjust pitch from −12 to +12 semitones (one octave each way) and speed from 25% to 400% (0.25×–4×) in 5% steps. Fine-tune pitch by ±50 cents in one-cent steps; +2 semitones and +25 cents exports as `kuku+2.25x75%.mp3` at 75% speed.
- Hold either adjustment button to repeat. Tap the displayed value to reset that control.
- Large changes can introduce audible artifacts, especially on vocals and percussion.
- Trainer estimates the original major/minor key from decoded audio while playing, then displays the transposed key on all three pages, updating as you change pitch. Allow several seconds; short, ambiguous or modulating tracks may produce no estimate or an incorrect estimate.

While playing or paused in Trainer, swipe **left** to open **Track position**. Drag the elapsed-time slider to seek, or tap −10s/+10s for smaller jumps. Playback retains the selected key, fine tuning and tempo. Swipe right or tap Back to return to the controls. The time refers to the original track, not the tempo-adjusted output. If the firmware's seek API or track duration cannot be verified, the scrubber is disabled instead of guessing.

Trainer and Visualizations have an **Auto next: ON/OFF** switch (middle page in Trainer, audio page in Visualizations). It is off when the app starts; when enabled, natural completion starts playing the next recognized audio file in the current folder, stopping at the end. Pausing and errors do not advance. Play/Pause resumes from the same position. Previous restarts the current file, or goes to the preceding file if within its first two seconds; Next selects the following audio file. Both continue playing if playback was active.

## Musician's Toolbox

A metronome with tap tempo and gradual ramp, directly selectable guitar/violin notes and chromatic reference pitches, scales, keyboard and guitar chord dictionary, reverse chord lookup and interactive circle of fifths. Volume uses the DISC hardware attenuation range, from 0 to 10. Supports wired or Bluetooth A2DP output and a live **BT tuner** using an HFP/HSP headset microphone. See the [Toolbox guide](fiio-disc-toolbox/).

## Visualizations

![Four visualizations and mode selector](fiio-disc-plasma/Visualizations.png)

Open a song, then tap the current view name to select **Plasma**, **Spectrogram**, **Spectrum analyzer** or **Oscilloscope**. Switching views keeps the track playing. Tap the display to show playback controls, then tap **Show visual** to hide them. The graph views use decoded stereo audio; the spectrum and spectrogram show logarithmic frequency bands, and the oscilloscope shows the left and right waveforms over 20 ms.

Drag a finger across Plasma to attract the light. Bass pulses the center and treble adds movement. The controls hide automatically during playback.

[Visualizations guide](fiio-disc-plasma/) · [Original Plasma demo](fiio-disc-plasma/Plasma-demo.mp4)

> **Photosensitivity warning** — Plasma contains flickering light.

## Files

![Files browser, actions, delete confirmation and image preview](fiio-disc-files/Files.png)

Choose **Tools → System /** or **Tools → /usr/data** to browse system files in read-only mode. Select **… → Copy to TF** on a file or folder, navigate to a card destination, and tap **Paste copy**. System links and special nodes are not copied; live kernel filesystems are metadata-only. See the [system file guide](fiio-disc-files/examples/files/README.md#browse-internal-system-files-read-only).

Tap an MP3 to change its title, artist, album, track, album artist, disc, year or genre. Tap **Done** after editing each field, then **Save** to update the song. Leave enough free space for a temporary copy. See [MP3 tag support](fiio-disc-files/examples/files/README.md#edit-mp3-tags) for format limits.

Tap a filename to read UTF-8 text or preview a PNG, JPEG, BMP or GIF image. GIF previews show the first frame. Files also creates folders, shows available space and supports English and Hebrew input.

Tap **…** beside an item to copy, move or rename it. For a copy or move, navigate to the destination and tap **Paste** or **Move here**. To permanently remove a file or empty folder, choose **Delete**, check the name and confirm.

Avoid moving installed app folders. An interrupted copy can leave a partial destination folder. See the [Files guide](fiio-disc-files/examples/files/README.md) before managing important files.

## Recorder

![Recorder on a simulated DISC display](fiio-disc-recorder/Recorder.png)

In **Recorder 3.0**, tap **Headset mic**, choose a headset and wait for **MIC READY**. Tap **Record**, speak, then tap **Stop & save**. On the **Saved** screen, **Play** sends the memo back to the headset. **Delete** asks for confirmation. **Done** keeps the file and closes the app.

Choose **BT audio receiver** to receive A2DP audio from a phone or PC. Recorder displays the negotiated codec and PCM format, then saves stereo WAV directly at that rate and bit depth. Receiver playback is through wired headphones. Incoming pairing and playback still need a real-device check.

Recorder writes WAV files to **Recordings** on the card. The mic still uses the 8 kHz Bluetooth voice channel, converted to 48 kHz stereo. If earlier recordings sound too fast on the DISC, swipe up to **Old WAVs → Convert** to make a separate 48 kHz copy. See the [Recorder guide](fiio-disc-recorder/) for installation, storage and testing notes.

## System Tools

![System Tools scan, capture and touch diagnostics](fiio-disc-systemtools/System-Tools.png)

Run **System scan** before and after plugging in a USB-C microphone or sound card. Save reports directly to **System Tools** on the card. **Audio capture** tests a detected PCM input with a live meter or a short native WAV recording, **USB mic test** checks USB capture and offers an explicit temporary host-mode experiment; **Bluetooth tests** supports headset microphone capture and incoming stereo A2DP audio; **Touch test** measures simultaneous raw contacts. No console or firmware modification is required; actual USB capture and touchscreen support remain device-test questions. See the [System Tools guide](fiio-disc-systemtools/).

## Music and Bluetooth

Trainer and Visualizations play directly from your card. Tap **Open** or **Open music** to choose a track. Drag vertically to browse folders in both players and Files. Hebrew filenames are supported. Audio formats depend on the firmware decoder.

The DISC closes the stock Bluetooth connection when a third-party app starts. Trainer, Visualizations, Theremin and Toolbox can connect to headphones or speakers using A2DP with SBC.

1. Lower the receiver volume and put the device in pairing mode.
2. In Trainer, tap **BT** on the top page. In the other playback apps, swipe to the audio page (in Theremin first tap **Settings**, in Toolbox swipe up from Home), then tap **Bluetooth**. Opening this screen stops audio.
3. Select your receiver, wait for **Connected**, then tap **Back** with Bluetooth switched on.
4. Check for the Bluetooth indicator before playing. Use wired headphones for lower latency on Theremin and the Toolbox metronome.

The last successful headset/speaker connection and playback volume are shared across Trainer, Visualizations, Toolbox, Theremin and Recorder's headset mode in `apps/.last-bt` on the TF card. Older per-app preferences are imported from the newest valid record if the shared file is missing. No Bluetooth service starts when an app opens. Tap **Bluetooth** (or **Headset mic** in Recorder) to try reconnecting to the saved paired device. Tap **Cancel** during reconnection, or wait for failure, to search for devices and select one as usual. Successful selection updates the shared preference. Turning Bluetooth off or explicitly disconnecting in a playback app clears the shared choice; cancellation or failed reconnection keeps it. Recorder's stereo receiver remains separate. Pairing keys are managed by the firmware. Pairing without a PIN is required. Compatibility depends on the firmware and receiver. The Toolbox BT tuner uses a headset microphone in HFP/HSP mode, not A2DP. The tuner stops playback, reuses the headset already connected in the Toolbox Bluetooth menu, and opens only its voice microphone. If no headset is connected, use Bluetooth to connect one first. Back closes microphone capture without deliberately disconnecting the headset.

## Development and support

Each `fiio-disc-<name>/` directory contains a guide, previews, `downloads/` for installable ZIPs and `examples/<name>/` for C source, tests and third-party notices. The root [downloads](downloads/) folder contains the combined package. See [BUILDING.md](BUILDING.md) for the SDK revision and build scripts. The [test guide](BUILDING.md#test) covers the [shared tests](tests/), sanitizer checks and checks to run on the DISC.

The published packages are built from source; see BUILDING.md for verification. Toolbox and the updated Trainer have host tests. Trainer MP3 export additionally passed a MIPS emulation test using the actual V2.73 loader and runtime. The new features still need physical device testing. Host simulations cannot verify physical device latency, Bluetooth pairing or playback quality. [Report an issue](https://github.com/motiwert/FiiODisCApps/issues) with the app, firmware version and steps to reproduce it.

These unofficial apps use the [SNOWSKY DISC SDK](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application) and its Wooden Fish example. Third-party notices are included with [Theremin](fiio-disc-theremin/examples/theremin/notices/), [Trainer](fiio-disc-trainer/examples/trainer/notices/), [Visualizations](fiio-disc-plasma/examples/plasma/notices/), [Files](fiio-disc-files/examples/files/notices/) and [Recorder](fiio-disc-recorder/examples/recorder/notices/) [Toolbox](fiio-disc-toolbox/examples/toolbox/notices/) and [System Tools](fiio-disc-systemtools/examples/systemtools/notices/).

## License

The [MIT License](LICENSE) covers the original code written for these apps. Keep the copyright and permission notices with copies or substantial portions of that code.

Third-party software and fonts have separate terms. The Theremin, Trainer, Visualizations, Recorder and Toolbox ZIPs and the combined download include the SDK’s prebuilt hardware library, `libdisc_hw.so.1`. Check the vendor’s redistribution terms before sharing those packages. See [Third-party notices](THIRD_PARTY_NOTICES.md) for license texts and SDK details.
