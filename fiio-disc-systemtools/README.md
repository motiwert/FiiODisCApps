# System Tools

A hardware diagnostic application for the FiiO SNOWSKY DISC. No console or modified firmware is needed.

![System Tools simulated screens](System-Tools.png)

**[Download System-Tools-TF.zip](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-systemtools/downloads/System-Tools-TF.zip)**

## Install

Extract the ZIP to the TF card root, retaining `apps/systemtools/`. In the DISC File Browser, open `apps/systemtools/app.json`, confirm installation, and launch **System Tools** from Home. Swipe right on the normal controls to exit; use Back on the touch-test page so two-finger gestures do not exit. Stop active capture before leaving.

## USB and audio input investigation

1. With no external USB audio device attached, select **System scan**, then **Save report**. Find `system-report-0001.txt` (or the next unused number) in the **System Tools** folder at the TF card root.
2. Connect a driverless USB-C sound card with a microphone input, or a USB-C microphone, and tap **Rescan**. Save a second report for comparison. If the DISC is connected to a PC as a peripheral rather than operating as a host, that isn't a test of external USB capture.
3. Return to Home and select **Audio capture → ALSA inputs**. Rescan if the device list changed. Use the arrows to select the newly detected `hw:card,device` entry. Select **Live level test** (up to 15 seconds); speak or play near the microphone and check that the level responds.
4. Select **Record 10s** for a short native WAV capture, or Stop to finish earlier. The app shows the negotiated sample rate, channels, bit depth, frame count and peak. The WAV is saved in **System Tools** on the card as `capture-test-NNNN.wav`.
5. On the result page, save a report including the most recent capture test. Compare the recorded sound on your PC.

A capture node is evidence of an ALSA interface, not proof of a physical input. A responsive level meter and intelligible recording establish that the signal reached that interface. A zero peak despite received frames may mean silence, muted input, an unwired socket, or an incorrect capture device.

The scan records the available kernel USB/audio configuration (when accessible), USB descriptors and audio interface classes, visible USB-audio driver/module evidence, USB role attributes when available, ALSA card and PCM listings, capture/playback nodes, mixer control names, and raw touch capability. The scan itself does not collect USB serial numbers, write mixer controls, load drivers, switch roles, start Bluetooth, or modify firmware. The scan is a snapshot, not a continuous USB monitor. Bluetooth is only started from the separate Bluetooth mic screen.

The capture test uses the firmware's `libasound.so.2` and hardware PCM devices in nonblocking mode. It tries 16-, packed 24- and 32-bit little-endian, stereo/mono and common sample rates (48, 44.1, 96, 32, 16 and 8 kHz), without resampling. Devices supporting only other formats (e.g. packed 24-bit) may not open. A failed scan or test is not definitive proof that hardware support is absent. The file contains exactly the format negotiated; some stock player configurations may not play every native WAV format correctly.

## USB-C microphone / temporary host test

The earlier DISC diagnostic reports showed the USB audio driver present, but the USB role remained `device` and no USB audio interface was enumerated. A digital, class-compliant USB microphone needs the DISC to operate as USB host.

1. Unplug the USB cable, charger and all accessories. Open **Audio capture → USB mic test**.
2. If the role is already **host**, connect the microphone. Otherwise **Try USB host mode** is available only if a recognized kernel USB role switch is writable. Read the confirmation and tap **Enable host** with the USB port unplugged. The app also checks that the USB device controller reports `not attached` before attempting the temporary switch. It reads the role back to verify the kernel accepted it.
3. If host mode is confirmed, connect only your USB-C microphone (no PC, charger, hub or storage), wait a few seconds, then **Rescan**. Check the counts for USB audio interfaces and USB capture nodes. Tap **Test USB input** to list only USB-associated capture PCMs, not the internal DMA nodes. Try the meter and native WAV recording, then save a report even if no devices are found.
4. Unplug the microphone and select **Restore USB role**. System Tools also tries to restore the previous role when leaving the USB test or exiting normally. If restoration fails, unplug all USB devices and restart the DISC.

If **Enable host** reports that the port is not confirmed idle, do not force the role switch. The USB microphone page shows the kernel UDC state (such as `powered`, `configured` or `not attached`). Tap **Save report** directly on that page, with the cable disconnected, even when activation is blocked. The fresh report includes the UDC safety check, available controller/USB-C/extcon and power-supply attributes, USB/VBUS regulator state, USB interrupt/module information, and a bounded tail of USB-related kernel messages. It does not clear the kernel log, mount debugfs, read raw controller registers, or write power settings. Missing telemetry is not proof of an idle port; the original role-switch safeguard remains unchanged.

This is an explicit runtime experiment using the kernel's existing USB role interface, not a firmware change, persistent setting, driver load, manual GPIO/VBUS configuration or guarantee of USB host power. The DISC firmware, connector wiring, power delivery and microphone compatibility still determine whether the microphone can actually enumerate. A passive analog USB-C microphone is not a USB Audio Class peripheral.

## Bluetooth microphone test

1. Open **Bluetooth tests → Headset microphone** from System Tools. It automatically tries the last headset saved by Trainer, Toolbox, Recorder or another DISC app. Cancel reconnect to search and select a different device; failed reconnects also fall back to discovery. Previously paired devices are marked with an asterisk.
2. Select the headset if asked. Once connected, tap **Live level test** or **Record 10s**. System Tools asks BlueALSA for the microphone PCM on the existing connection, without pairing again. It uses the headset's native HFP/HSP voice stream (8 or 16 kHz, mono, signed 16-bit); the WAV isn't resampled or converted to stereo.
3. On the result page, tap **Save report**. It includes the remote service UUIDs advertised by the selected device, the negotiated PCM path and format, received frames and peak, and any capture error. The WAV is saved alongside the report under **System Tools** on the TF card.
4. Return with Back to repeat the test without reconnecting. Disconnect explicitly to forget the shared last-device preference, or exit System Tools to shut down the app's Bluetooth helper while retaining the preference.

This tests the microphone channel of a connected headset, not the stereo playback channel or the DISC's Bluetooth receiver mode. A device advertising a headset service may still fail to negotiate compatible input; actual microphone availability and sound quality must be tested on the DISC.

## Bluetooth receiver test

Select **Bluetooth tests → Audio receiver** to make the DISC the A2DP sink instead of a headset audio gateway. Wait for **Audio sink ready; pair from PC**. The helper checks BlueZ's local Audio Sink UUID and BlueALSA service before advertising, and requests the speaker class of device. If the computer already paired with DISC when it was in another mode, remove the DISC from the computer's Bluetooth devices and pair again while the receiver screen is open. Select DISC as your computer's sound output and start audio playback there. A temporary discovery/pairing window closes when a single supported stereo sender is detected; Cancel or Back stops the receiver. Tap **Live level test** or **Record 10s** and keep audio playing. The app rechecks the selected sender's negotiated PCM before capture; it displays the codec, sample rate, stereo levels and native sample precision. The WAV preserves 16-, 24- or 32-bit PCM without upsampling (24-bit padded samples are packed into the standard WAV format).

Save a report directly from the receiver waiting screen even if the computer never offers DISC as a sound output. It includes local adapter UUIDs/class, startup and fallback messages, the connected sender's advertised service UUIDs, and the result of any A2DP Source profile request. Save the capture result report to additionally record codec, rate, channel count, PCM path, frame count, left/right peaks and errors. Sender selection is independent of the shared headset preference. Switching between receiver and headset modes stops the previous Bluetooth service before launching the other; exiting the app stops both. This tests incoming audio, not playback monitoring or a headset microphone. The Recorder receiver helper is identical to the one packaged here. A failed local Audio Sink registration is reported separately from a successful Bluetooth link without an incoming stereo PCM. The firmware's vendor BlueZ sink mode and the default plugin configuration are attempted in turn if the first registration fails.

## Touchscreen test

Select **Touch test**, then place two fingers on the central area and lift them again. The test reads raw Linux input events using a separate non-exclusive file descriptor. **Contacts** is the current count and **Maximum** is the highest observed simultaneous contact count since Reset. **Advertised slots** is the driver's slot count, if it exposes a slot protocol; zero may also mean the non-slot protocol. A maximum of two or more is direct evidence of multiple reported contacts. A maximum of one after several attempts suggests a single-contact driver or touchscreen, but does not distinguish the hardware from its firmware. Save a report to include the measured maximum.

## Testing and limits

Cross-built against the same SDK as the other apps. Host regression tests simulate USB insertion, report storage, native PCM negotiation including partial reads and overrun recovery, WAV headers and data length, failed opens, cancellation, input protocols, shared Bluetooth preferences, reconnect cancellation/fallback, HFP/HSP PCM selection, native microphone and A2DP stereo WAV capture (including 24-bit packing), temporary USB role confirmation and restoration, powered-state rejection, read-only USB diagnostic snapshots and blocked-mode report saving, USB-only capture enumeration, and the actual LVGL touch navigation. The screenshots are simulated, not photographs of the physical device.

Actual Bluetooth microphone and receiver capture in System Tools, USB host-mode switching and power, USB microphone compatibility, electrical microphone input routing, and multitouch remain unverified until tested on the DISC. The application does not enable a missing driver or turn a headphone output into an input.

See the repository [build instructions](../BUILDING.md) and [source](examples/systemtools/).
