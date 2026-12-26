# Visualizations for FiiO SNOWSKY DISC

Visualizations (formerly Plasma) plays music from your TF card and displays four live views. Choose a track with **Open music**, then tap the view name to switch modes without restarting playback.

![Visualizations on a simulated DISC display](Visualizations.png)

[Download Visualizations for the TF card](downloads/Visualizations-TF.zip) · [Original Plasma demo](Plasma-demo.mp4) · [Bluetooth pairing guide](examples/plasma/Bluetooth.md)

## Views

- **Plasma** — Bass expands the glowing center and treble adds movement. Drag across the globe to attract filaments.
- **Spectrogram** — A scrolling frequency history; newer samples arrive on the right. Low frequencies are at the bottom, high frequencies at the top. Brighter colors indicate higher spectral levels.
- **Spectrum analyzer** — Live logarithmically spaced frequency bars with peak indicators and a dBFS scale. Stereo power is combined without canceling opposing channel phases.
- **Oscilloscope** — Displays the left (mint) and right (amber) audio waveforms on a 20 ms time window; a rising zero crossing helps stabilize periodic signals.

Tap a view to show controls; tap **Show visual** to hide them. Swipe up on the controls for Bluetooth, volume and **Auto next**. Auto next is off when the app starts; toggle it on to play the next recognized audio file when the current track finishes, stopping at the end of the folder. Pause and playback errors do not advance. Play/Pause resumes at the same position. Previous restarts the track, or goes to the prior audio file when within the first two seconds. Next selects the following audio file. Both continue playing if playback was active. Playback carries on in the selected visualization. Swipe down to return to playback. Swipe right on the controls to exit; drag gestures on the visual surface remain available. Controls automatically hide during playback. Volume affects playback, not the displayed decoded sample levels. The frequency views use a 4096-point Hann-windowed FFT and cover approximately 40 Hz to the lower of 20 kHz and Nyquist. For very high sample rates, the analysis-only PCM is averaged to at most 48 kHz, so the graphs are approximate rather than calibrated measurement instruments. Samples are never written to another file or sent to a service.

## Install or update

Use DISC firmware with third-party app support. Extract the ZIP to the TF card root, overwriting the existing `apps/plasma` files if updating. Open `apps/plasma/app.json` in File Browser and confirm installation. The internal folder/executable remains `plasma` to make this an upgrade rather than a separate app. The launcher name is now **Visualizations**. Preserve `apps/.last-bt` to keep the saved Bluetooth receiver.

For Bluetooth output, swipe up on the controls and tap Bluetooth before choosing a song. Start at low volume. The Plasma view contains flickering light; avoid it if sensitive to flashing visuals.

The build and simulated touchscreen, stereo FFT, scrolling history, waveform, and audio playback tests pass. The visualization DSP and capture tests also pass under MIPS emulation with the V2.73 firmware loader. Physical-device rendering performance and Bluetooth latency still need testing.

[Build and test instructions](../BUILDING.md) · [All DISC apps](../README.md)
