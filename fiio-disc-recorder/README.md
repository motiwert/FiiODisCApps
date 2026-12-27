# Recorder 3.0

[Download Recorder for DISC](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-recorder/downloads/Recorder-TF.zip) · [Source and test notes](examples/recorder/) · [Checksums](../downloads/SHA256SUMS)

![Simulated DISC screens for starting Recorder, recording, replaying and confirming deletion](Recorder.png)

Recorder saves WAV files to the microSD card from either a Bluetooth headset microphone or a phone/PC streaming stereo audio to the DISC. Headset mic requires a Bluetooth Classic HFP or HSP headset that can pair without a PIN. BT audio receiver uses A2DP and keeps the negotiated stereo PCM rate and bit depth.

**Test a short recording first.** The receiver mode has passed simulated connection and native WAV tests, but incoming Bluetooth pairing, codec negotiation and wired playback have not yet been verified on a physical DISC.

When you tap **Headset mic**, Recorder first tries the last paired headset shared by the playback apps (`apps/.last-bt` on the TF card). Tap **Cancel** or wait for failure to search for another headset. A successful microphone connection updates the shared device; the separate stereo BT audio receiver does not change the shared headset preference.

## Install or update

1. Close Recorder. Extract [Recorder-TF.zip](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-recorder/downloads/Recorder-TF.zip) to the top level of your card. Merge the `apps` folder and replace the files in `apps/recorder/`. Leave the separate `Recordings` folder in place.
2. On the DISC, open **File Browser → apps → recorder → app.json** and confirm installation, even if Recorder is already installed.
3. Open **Recorder** from Home. Check that **RECORDER 3.0**, **Headset mic** and **BT audio receiver** appear. Swipe up for **Old WAVs**, or swipe right to exit when not recording or converting. Use Stop & save first while recording. No firmware update or Wi-Fi access is needed.

## Record a memo

1. Disconnect the headset from your phone and put it in pairing mode.
2. Tap **Headset mic**. The DISC starts a separate Bluetooth session for this app. Choose the headset by name and address. Swipe up or down to change pages or **Scan** to search again.
3. Wait for **MIC READY**. This means the headset has exposed a compatible voice input. Audio capture starts only when you tap **Record**.
4. Speak for at least five seconds. Check that the level bars respond. Tap **Stop & save** and wait for **SAVED** before exiting or removing the card.
5. On **Saved**, tap the green **Play** button to hear the take on the same headset. Start with low volume. Tap **Stop** to end playback early. If the connection dropped, **Play** tries to reconnect.
6. Tap **Delete**, check the filename and tap **Delete** again to erase that take, or **Keep** to cancel. **Record again** keeps the previous file and starts a new take. **Done** keeps the file and exits.

The review buttons appear immediately after saving. To listen later, open **File Browser → Recordings**. Record only with the consent of those involved. Recorder stores audio locally. The filename uses the DISC clock and a suffix if needed to avoid overwriting an existing memo.

## Record incoming Bluetooth stereo audio

1. Disconnect other Bluetooth sources from the DISC and choose **BT audio receiver** in Recorder. Do not start the stock Bluetooth receiver first; Recorder starts its own receiver session and confirms the Audio Sink service before allowing pairing. If the PC already paired in stock or another app mode, remove DISC from its Bluetooth devices and re-pair while Recorder is listening. For service-registration and sender diagnostics, use the System Tools Bluetooth receiver test, which shares the same receiver helper.
2. On your phone or PC, open Bluetooth settings and pair or connect to the DISC. Start a brief audio stream if **AUDIO READY** does not appear yet.
3. The ready screen displays the sender, codec, sample rate and bit depth. Tap **Record**, then play the audio you want to record.
4. Tap **Stop & save**. The recording appears in **Recordings** with a unique `BT-…wav` filename. **Play wired** previews it through the DISC's headphone output (low fixed playback volume). Connect wired headphones before previewing. **Record again**, **Delete**, and **Done** work as in headset mode.

This captures decoded incoming media audio, not a higher-quality headset microphone signal. It saves the negotiated stereo PCM without resampling, supporting 16-, 24- and 32-bit samples at rates from 8 to 192 kHz. The actual Bluetooth codec and format depend on the DISC firmware and sender; SBC is the baseline, and other codecs are attempted only when advertised by the installed receiver. Bluetooth compression may already be lossy; recording to WAV does not reverse that compression. For reference, 44.1 kHz/16-bit stereo uses 10.6 MB/minute, 48 kHz/16-bit uses 11.5 MB/minute, and 96 kHz/24-bit uses 34.6 MB/minute. A single WAV stays below 4 GiB. Do not remove the card until **SAVED** appears. Record audio you have permission to capture.

## If earlier memos sound too fast

Swipe up on Recorder's first screen and open **Old WAVs**. Check the filename and use **Next** to skip to another memo. Tap **Convert** to create a separate file ending in `-48k.wav` in **Recordings**. Play that copy in the DISC file browser. The original stays on the card. **Cancel** discards the unfinished copy.

This option recognizes the original Recorder's unmodified 8 kHz mono WAV files with their original names. It skips files that already have a converted copy. You can do this without a headset.

## Headset mic sound quality and storage

The V2.73 hands-free link provides 8 kHz, 16-bit mono speech. Recorder resamples it to 48 kHz, 16-bit PCM and writes the same audio to both channels for the DISC player. The conversion preserves pitch and duration. It cannot recover frequencies the microphone link did not capture. Allow **11.5 MB per minute**, about 12 times the original file size. A single WAV is limited to just over six hours if there is enough space.

## If it doesn't work

| Screen | What to try |
| --- | --- |
| No headsets found / Pairing failed | Put the headset back in pairing mode, disconnect other devices and scan again. |
| No 8 kHz headset mic | The device connected but no compatible voice input appeared. Check for a hands-free or calls option on the headset. |
| Mic did not open / No headset audio | The headset may still be connected to another device. Try again or test a different Classic Bluetooth headset. |
| No stereo Bluetooth stream / Bluetooth source not ready | Connect the phone or PC to the DISC from its Bluetooth settings and play a short stream. Disconnect additional senders and retry. |
| Wired playback failed | Check using the file browser or a computer. The recording is already saved. |
| Very low signal | Check the microphone mute switch. Listen to the saved file before relying on this setup. |
| Mic disconnected / Mic stalled | If **SAVED** appears, the app saved the samples it received. Open the file to check it. |
| Playback unavailable / Playback timed out | Make sure the headset is on and close to the DISC. Tap **Play** again to reconnect. The file is already saved. |
| File changed | The file no longer matches the saved take. Check the card in the file browser. |
| Card nearly full / Save failed | Check the card on a computer and free space. Keep the card inserted while recording. |

If a short memo fails, [report the exact screen message](https://github.com/motiwert/FiiODisCApps/issues) with the headset model, firmware version, and whether the bars moved. No recording or Bluetooth address is needed.
