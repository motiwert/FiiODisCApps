# Recorder source

Follow the [SDK setup](../../../BUILDING.md#set-up-the-sdk). From the repository root run the following commands.

```sh
./scripts/build.sh recorder
./scripts/test.sh
SANITIZE=1 ./scripts/test.sh
```

The package is `dist/Recorder-TF.zip`. The [user guide](../../README.md) covers installation and a device check.

## Design

- `main.c` uses the SDK framebuffer and touch drivers and LVGL on a 360 × 360 round screen. The elapsed time comes from received samples. The meter shows peak amplitude over successive intervals.
- `headset.sh` follows the SDK's Bluetooth power and UART startup sequence. It requests the BlueALSA HFP and HSP audio gateway profiles and checks the selected address, source direction, mono channel count, 8 kHz sampling and S16_LE format. In receiver mode it registers the A2DP sink profile, tries optional codecs advertised by the installed BlueALSA binary, and accepts only a single connected stereo A2DP source. A temporary pairing agent is enabled during the explicit pairing window. It contains no Wi-Fi startup code.
- `session.h` talks to the helper over a socket. Only **Record** and **Record again** start `bluealsa-cli open` on the chosen source. It reads PCM without blocking the display on Bluetooth, handles startup timeouts and attempts to finalize a partial clip on a disconnect or termination signal. Leaving stops the app's Bluetooth session.
- `record.c` writes a unique WAV under `/tmp/sdcard/Recordings`. A six-phase, 32-tap windowed-sinc filter converts each 8 kHz input sample to six 48 kHz stereo frames. Phase zero preserves the exact input sample. The writer buffers odd input bytes, flushes the filter tail at stop, updates the header periodically and limits output to just below 4 GiB. The receiver path instead preserves the negotiated stereo sample rate and PCM format, buffering partial frames and packing S24_LE to 24-bit WAV without resampling. Unexpected power loss or card removal can still damage a file.
- `preview.h` reads the first sample of each six-frame group from the saved file. It paces the original 8 kHz mono PCM into the same headset's voice sink, signals EOF for draining and allows early stop. On a dropped connection, Play can request a new connection to the selected headset. Review retains open file and directory descriptors. Before replay or confirmed deletion the app checks the directory entry, file identity, size and timestamps.
- `wired_preview.c` plays the native stereo receiver recording through the SDK DAC and tinyalsa in a separate child, at low fixed volume. The phone or PC is a Bluetooth sender, not a playback headset.
- `older.h` looks for the original Recorder's filenames and exact PCM layout. Conversion checks available space, creates an exclusive `-48k.wav` destination and reads the original in chunks so the UI can cancel.
- `test_recorder.c` simulates touch and a headset. It checks selection, odd input fragments, a one-second 440 Hz signal at both rates, channel duplication, exact recovered PCM, interrupted playback, reconnection, stale file protection, confirmation, conversion, cancellation, storage errors, disconnection and timeouts. `test_headset.sh` checks profile filtering with mock Bluetooth commands. `test_receiver.sh` checks A2DP source selection, PCM format validation, multiple senders and pairing prompts. The recorder test also exercises the new receiver flow and validates exact WAV bytes across four sample formats and four rates. `test_wired_preview.c` exercises sample conversion, partial ALSA writes, drain and cleanup against a mock DAC.

## Verification limits

The V2.73 BlueALSA utility reported CVSD for both gateway profiles. In an additional emulator check, a simulated BlueALSA D-Bus source supplied 16,000 test bytes to the firmware's MIPS `bluealsa-cli`. The MIPS file writer produced exactly one second of stereo 48 kHz WAV. The host replay code fed that file back through the emulated firmware utility to a simulated voice sink. All 16,000 bytes matched and the utility requested a drain. This check uses simulated Bluetooth endpoints. Physical playback quality and the built-in player's handling of the new files remain to be verified. Receiver registration, pairing, codec negotiation and wired preview still require physical testing on V2.73; simulated tests do not establish which codecs this firmware will accept.

The included `icon.png` is a 144 × 144 rendering of `icon.svg`. The Hebrew fallback font and notices follow the other DISC apps.
