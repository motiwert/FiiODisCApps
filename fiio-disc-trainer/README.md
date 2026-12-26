# Trainer for FiiO SNOWSKY DISC

Practice a song in a different key or at a slower tempo. Trainer plays audio directly from your TF card and leaves the original files untouched.

![Trainer playback, pitch and tempo, fine tuning and save, and track position pages](Trainer-UI.png)

## Install

Use DISC firmware with third-party app support and the FiiO decoder. Copy the complete `apps/trainer` folder from the TF package to the card, open `apps/trainer/app.json` in File Browser and confirm installation. Start at low volume. Trainer takes over playback and supports wired headphones and Bluetooth.

[Download Trainer for the TF card](downloads/Trainer-Plus-TF.zip) · [Bluetooth pairing guide](examples/trainer/Bluetooth.md)

Bluetooth routing was tested with simulated audio devices. Pairing and playback on the DISC still need verification.

## Practice

1. Tap **Open** and select an audio file. The browser supports Hebrew filenames. **Show all** reveals other extensions. Playback depends on the firmware decoder.
2. Swipe up to **Pitch & tempo**. Adjust **Pitch** by up to twelve semitones (one octave) in either direction. For A minor to B minor use **+2**.
3. Set **Speed** between 25% and 400% (0.25×–4×) in 5% increments. Try **75%** to practice a difficult passage.
4. Hold a plus or minus button to repeat. Tap the value to reset that row.
5. The original and transposed key are shown on the pitch page itself, as well as on playback and fine tuning. For example, `Am > Bm` at +2. The estimate updates during playback and the transposition updates immediately. At ±12 semitones the key name remains the same because the pitch moves by one full octave. Very large pitch or speed changes can introduce audible artifacts, particularly in real-time playback.


The top page has **Open**, **BT**, and the playback controls. **Play/Pause** keeps the current position when paused. Previous restarts the current track, or selects its predecessor if within the first two seconds of playback. Next selects the following recognized audio file. Both arrows continue playback if it was active; if paused or stopped, press Play to start the selected file.

**Auto next** is on the middle page (off by default). When enabled, reaching the end of a track starts the next recognized audio file automatically until the end of the folder. Pause and playback errors do not advance. Pitch, cents and speed remain selected, and the key is estimated separately for each track.

Swipe up again to **Fine tuning & save**. The first row adjusts pitch by one cent at a time (±50 cents, hold to repeat, tap the value to reset). The key display includes the cents offset. Use the volume controls or Save MP3 on this page. Automatic advance is suspended during export confirmation or export.

Swipe down to return. Swipe right on playback, audio controls or the file picker to close Trainer. The screen moves with your finger; release after a short drag to slide back instead of exiting. The file picker still supports vertical dragging. Finish or cancel the export before exiting.

## Seek within the current track

While playing or paused, swipe left from the controls to open **Track position**. The slider displays source-file elapsed and total time; drag it to a new position and release to seek, or tap **−10s** / **+10s**. Play/Pause works here as well. Pitch, fine tuning and tempo remain selected. Swipe right outside the slider or tap Back to return to Trainer's control pages.

Wired playback reopens the PCM output after a successful seek to discard old audio and recover cleanly. Trainer advances the playback clock only after confirmed frame writes, with a real-time pacing safeguard; a stalled output reports an error instead of silently fast-forwarding.

The firmware SDK exposes `AudioCodecSeek` without specifying its units. Trainer checks the runtime interface once per app session using a temporary diagnostic WAV in `/tmp` (removed afterward), then uses the verified unit on the track. If the unit cannot be established or duration is unavailable, the seek controls are disabled. Some formats may seek approximately or reject a jump. This path has simulated decoder and MIPS-loader tests; the actual proprietary decoder still needs testing on DISC.

## Save a high-quality MP3

On the **Fine tuning & save** page, tap **Save MP3**, check the filename and pitch/cents/tempo, then tap **Save** again. For `kuku.mp3` at +2 semitones and 75%, the new file is `kuku+2x75%.mp3` in the same directory. With an additional +25 cents, it is `kuku+2.25x75%.mp3`. A cents-only change is also supported. The original is never overwritten; an existing export with that name is not replaced. Other decoded audio inputs can also be exported as MP3.

The offline exporter uses Signalsmith Stretch instead of the lightweight real-time processing, followed by LAME MP3 encoding at 320 kbps (32/44.1/48 kHz; lower valid bitrates at lower sample rates). It preserves stereo and applies peak attenuation only if needed to avoid clipping. It supports standard MP3 sample rates (8–48 kHz); the original sample rate must be supported. It does not copy ID3 metadata or artwork. This is not Audacity's exact algorithm.

Playback stops during export. Rendering and encoding progress appear on screen; **Cancel** discards unfinished output. Export uses a temporary floating-point PCM file of roughly 21 MB per minute of output at 44.1 kHz stereo, plus the resulting MP3. Allow enough free card space. Processing may take considerably longer than playback on the DISC; the export path now has both host tests and MIPS emulation tests using the V2.73 runtime, but still needs testing on hardware.

If an older build reports **HQ engine unavailable**, replace the complete Trainer folder with the latest ZIP. The corrected build uses the NaN2008 ABI required by the firmware loader. The cents feature requires the new matching HQ library; always replace the complete folder rather than just the executable.

## Key detection

The built-in lightweight chroma/profile estimator uses original decoded PCM, before pitch and speed processing. It runs progressively over approximately the first minute of non-silent audio; typically several seconds are needed before showing a stable result. It finds major/minor keys, not individual chords or modulations. It may be uncertain or wrong for short tracks, unusual tuning, sparse harmony, percussion or songs changing key. No tags or files are modified. It is not the libKeyFinder implementation.

## Credits

Trainer uses the SDK's wooden_fish example and hardware interface. The SDK supplies the compiler, libraries and device drivers separately. Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved. See [third-party notices](examples/trainer/notices/) for LVGL, lv_drivers, FreeType, tinyalsa, Noto Sans Hebrew, Signalsmith Stretch/Linear and LAME. No additional license is granted for upstream components.

[Build and test instructions](../BUILDING.md) · [All DISC apps](../README.md)
