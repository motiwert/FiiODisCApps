# Recorder 2.0

[Download Recorder for DISC](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-recorder/downloads/Recorder-TF.zip) · [Source and test notes](examples/recorder/) · [Checksums](../downloads/SHA256SUMS)

![Simulated DISC screens for starting Recorder, recording, replaying and confirming deletion](Recorder.png)

Recorder takes voice notes through a Bluetooth headset, plays the latest take back to you and saves WAV files to the microSD card. You need a Bluetooth Classic HFP or HSP headset that can pair without a PIN. Music-only speakers and LE Audio-only devices lack the required voice profile.

**Test a short memo first.** A DISC owner confirmed microphone capture with the original app. The new replay and WAV format have passed simulated tests. Playback through a physical headset and the built-in player still needs checking on DISC V2.73.

## Install or update

1. Close Recorder. Extract [Recorder-TF.zip](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-recorder/downloads/Recorder-TF.zip) to the top level of your card. Merge the `apps` folder and replace the files in `apps/recorder/`. Leave the separate `Recordings` folder in place.
2. On the DISC, open **File Browser → apps → recorder → app.json** and confirm installation, even if Recorder is already installed.
3. Open **Recorder** from Home. Check that **RECORDER 2.0** and **Old WAVs** appear. No firmware update or Wi-Fi access is needed.

## Record a memo

1. Disconnect the headset from your phone and put it in pairing mode.
2. Tap **Find headset**. The DISC starts a separate Bluetooth session for this app. Choose the headset by name and address. Use the arrows to change pages or **Scan** to search again.
3. Wait for **MIC READY**. This means the headset has exposed a compatible voice input. Audio capture starts only when you tap **Record**.
4. Speak for at least five seconds. Check that the level bars respond. Tap **Stop & save** and wait for **SAVED** before exiting or removing the card.
5. On **Saved**, tap the green **Play** button to hear the take on the same headset. Start with low volume. Tap **Stop** to end playback early. If the connection dropped, **Play** tries to reconnect.
6. Tap **Delete**, check the filename and tap **Delete** again to erase that take, or **Keep** to cancel. **Record again** keeps the previous file and starts a new take. **Done** keeps the file and exits.

The review buttons appear immediately after saving. To listen later, open **File Browser → Recordings**. Record only with the consent of those involved. Recorder stores audio locally. The filename uses the DISC clock and a suffix if needed to avoid overwriting an existing memo.

## If earlier memos sound too fast

Open **Old WAVs** on Recorder's first screen. Check the filename and use **Next** to skip to another memo. Tap **Convert** to create a separate file ending in `-48k.wav` in **Recordings**. Play that copy in the DISC file browser. The original stays on the card. **Cancel** discards the unfinished copy.

This option recognizes the original Recorder's unmodified 8 kHz mono WAV files with their original names. It skips files that already have a converted copy. You can do this without a headset.

## Sound quality and storage

The V2.73 hands-free link provides 8 kHz, 16-bit mono speech. Recorder resamples it to 48 kHz, 16-bit PCM and writes the same audio to both channels for the DISC player. The conversion preserves pitch and duration. It cannot recover frequencies the microphone link did not capture. Allow **11.5 MB per minute**, about 12 times the original file size. A single WAV is limited to just over six hours if there is enough space.

## If it doesn't work

| Screen | What to try |
| --- | --- |
| No headsets found / Pairing failed | Put the headset back in pairing mode, disconnect other devices and scan again. |
| No 8 kHz headset mic | The device connected but no compatible voice input appeared. Check for a hands-free or calls option on the headset. |
| Mic did not open / No headset audio | The headset may still be connected to another device. Try again or test a different Classic Bluetooth headset. |
| Very low signal | Check the microphone mute switch. Listen to the saved file before relying on this setup. |
| Mic disconnected / Mic stalled | If **SAVED** appears, the app saved the samples it received. Open the file to check it. |
| Playback unavailable / Playback timed out | Make sure the headset is on and close to the DISC. Tap **Play** again to reconnect. The file is already saved. |
| File changed | The file no longer matches the saved take. Check the card in the file browser. |
| Card nearly full / Save failed | Check the card on a computer and free space. Keep the card inserted while recording. |

If a short memo fails, [report the exact screen message](https://github.com/motiwert/FiiODisCApps/issues) with the headset model, firmware version, and whether the bars moved. No recording or Bluetooth address is needed.
