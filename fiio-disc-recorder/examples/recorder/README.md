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
- `headset.sh` follows the SDK's Bluetooth power and UART startup sequence. It requests the BlueALSA HFP and HSP audio gateway profiles and checks the selected address, source direction, mono channel count, 8 kHz sampling and S16_LE format. It contains no Wi-Fi startup code.
- `session.h` talks to the helper over a socket. Only **Record** and **Record again** start `bluealsa-cli open` on the chosen source. It reads PCM without blocking the display on Bluetooth, handles startup timeouts and attempts to finalize a partial clip on a disconnect or termination signal. Leaving stops the app's Bluetooth session.
- `record.c` opens `/tmp/sdcard/Recordings` and creates a unique WAV after receiving a complete sample. It preserves odd input fragments until the next read, periodically updates the header and checks available space. It reserves about 1 MiB and caps a file below 4 GiB. The file is flushed on a normal stop. Unexpected power loss or card removal can still damage it.
- `test_recorder.c` uses simulated touches, a fake headset and a generated PCM signal. It checks device selection, header sizes, output boundaries, storage errors, disconnection and timeouts. `test_headset.sh` supplies mock Bluetooth commands and checks profile filtering without accessing radio hardware.

## Verification limits

The V2.73 BlueALSA utility reported CVSD for both gateway profiles. An additional emulator check used a simulated BlueALSA D-Bus microphone and the firmware's `bluealsa-cli`. All 4,096 test bytes matched the WAV payload from the MIPS build of the file writer. This verifies the PCM path with simulated input. It does not exercise actual pairing, the radio link or microphone quality.

The included `icon.png` is a 144 × 144 rendering of `icon.svg`. The Hebrew fallback font and notices follow the other DISC apps.
