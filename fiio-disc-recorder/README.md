# Recorder

[Download Recorder for DISC](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-recorder/downloads/Recorder-TF.zip) · [Source and test notes](examples/recorder/) · [Checksums](../downloads/SHA256SUMS)

![Simulated DISC screens for finding a headset, selecting it, recording and saving a memo](Recorder.png)

Recorder takes voice notes through a Bluetooth headset microphone and saves them to the microSD card. It uses the hands-free voice channel at 8 kHz, 16-bit mono. Allow about 1 MB per minute.

**Experimental on DISC V2.73.** The controls and file writer have been tested with simulated audio. Pairing, voice routing and real microphone capture still need a physical DISC and headset. Try a short memo first. Use a headset with Bluetooth Classic HFP or HSP that can pair without entering a PIN. Music-only speakers and LE Audio-only devices will not work.

## Install

1. Extract [Recorder-TF.zip](https://github.com/motiwert/FiiODisCApps/raw/refs/heads/main/fiio-disc-recorder/downloads/Recorder-TF.zip) to the top level of your card. Keep the entire `apps/recorder/` folder together.
2. On the DISC, open **File Browser → apps → recorder → app.json** and confirm installation.
3. Open **Recorder** from Home. This is a third-party app. It uses the Bluetooth tools in V2.73 and needs no firmware update or Wi-Fi access.

## Record a memo

1. Disconnect the headset from your phone and put it in pairing mode.
2. Tap **Find headset**. The DISC starts a separate Bluetooth session for this app. Choose the headset by name and address. Use the arrows to change pages or **Scan** to search again.
3. Wait for **MIC READY**. This means the headset has exposed a compatible voice input. Audio capture starts only when you tap **Record**.
4. Speak for at least five seconds. Check that the level bars respond. Tap **Stop & save** and wait for **SAVED** before exiting or removing the card.
5. Choose **Record again** to keep using this headset or **Done** to return to the player. Open **File Browser → Recordings** to play the WAV and check the sound.

Record only with the consent of those involved. Recorder stores audio locally. The timestamp in the filename follows the DISC clock. Existing files are kept, even if the clock is reset.

## If it doesn't work

| Screen | What to try |
| --- | --- |
| No headsets found / Pairing failed | Put the headset back in pairing mode, disconnect other devices and scan again. |
| No 8 kHz headset mic | The device connected but no compatible voice input appeared. Check for a hands-free or calls option on the headset. |
| Mic did not open / No headset audio | The headset may still be connected to another device. Try again or test a different Classic Bluetooth headset. |
| Very low signal | Check the microphone mute switch. Listen to the saved file before relying on this setup. |
| Mic disconnected / Mic stalled | If **SAVED** appears, the app saved the samples it received. Open the file to check it. |
| Card nearly full / Save failed | Check the card on a computer and free space. Keep the card inserted while recording. |

If a short memo fails, [report the exact screen message](https://github.com/motiwert/FiiODisCApps/issues) with the headset model, firmware version, and whether the bars moved. No recording or Bluetooth address is needed.
