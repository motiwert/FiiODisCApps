# Trainer for FiiO SNOWSKY DISC

Practice a song in a different key or at a slower tempo. Trainer plays audio directly from your TF card and leaves the original files untouched.

![Trainer playback, pitch and tempo, and audio output pages](Trainer-UI.png)

## Install

Use DISC firmware with third-party app support and the FiiO decoder. Copy the complete `apps/trainer` folder from the TF package to the card, open `apps/trainer/app.json` in File Browser and confirm installation. Start at low volume. Trainer takes over playback and supports wired headphones and Bluetooth.

[Download Trainer for the TF card](downloads/Trainer-Plus-TF.zip) · [Bluetooth pairing guide](examples/trainer/Bluetooth.md)

Bluetooth routing was tested with simulated audio devices. Pairing and playback on the DISC still need verification.

## Practice

1. Tap **Open track** and select an audio file. The browser supports Hebrew filenames. **Show all** reveals other extensions. Playback depends on the firmware decoder.
2. Swipe up to **Pitch & tempo**. Adjust **Pitch** by up to twelve semitones (one octave) in either direction. For A minor to B minor use **+2**.
3. Set **Speed** between 25% and 400% (0.25×–4×) in 5% increments. Try **75%** to practice a difficult passage.
4. Hold a plus or minus button to repeat. Tap the value to reset that row.
5. The original and transposed key are shown on the pitch page itself, as well as on playback. For example, `Am > Bm` at +2. The estimate updates during playback and the transposition updates immediately. At ±12 semitones the key name remains the same because the pitch moves by one full octave. Very large pitch or speed changes can introduce audible artifacts, particularly in real-time playback.


Swipe up again from Pitch & tempo to adjust volume, connect Bluetooth or toggle **Auto next**. Auto next starts off for each session. Turn it on to play consecutive recognized audio files in the current folder; it stops at the end, on manual Stop or on a playback error. Pitch and speed remain selected as the next track starts. The new key is estimated separately. Automatic advance is suspended during export confirmation or export.

Swipe down to return. Swipe left on playback, audio controls or the file picker to close Trainer. The file picker still supports vertical dragging. Finish or cancel the export before exiting.

## Save a high-quality MP3

On the **Pitch & tempo** page, tap **Save MP3**, check the filename and pitch/tempo, then tap **Save** again. For `kuku.mp3` at +2 semitones and 75%, the new file is `kuku+2x75%.mp3` in the same directory. The original is never overwritten; an existing export with that name is not replaced. Other decoded audio inputs can also be exported as MP3.

The offline exporter uses Signalsmith Stretch instead of the lightweight real-time processing, followed by LAME MP3 encoding at 320 kbps (32/44.1/48 kHz; lower valid bitrates at lower sample rates). It preserves stereo and applies peak attenuation only if needed to avoid clipping. It supports standard MP3 sample rates (8–48 kHz); the original sample rate must be supported. It does not copy ID3 metadata or artwork. This is not Audacity's exact algorithm.

Playback stops during export. Rendering and encoding progress appear on screen; **Cancel** discards unfinished output. Export uses a temporary floating-point PCM file of roughly 21 MB per minute of output at 44.1 kHz stereo, plus the resulting MP3. Allow enough free card space. Processing may take considerably longer than playback on the DISC; the export path now has both host tests and MIPS emulation tests using the V2.73 runtime, but still needs testing on hardware.

If an older build reports **HQ engine unavailable**, replace the complete Trainer folder with the latest ZIP. The corrected build uses the NaN2008 ABI required by the firmware loader.

## Key detection

The built-in lightweight chroma/profile estimator uses original decoded PCM, before pitch and speed processing. It runs progressively over approximately the first minute of non-silent audio; typically several seconds are needed before showing a stable result. It finds major/minor keys, not individual chords or modulations. It may be uncertain or wrong for short tracks, unusual tuning, sparse harmony, percussion or songs changing key. No tags or files are modified. It is not the libKeyFinder implementation.

## Credits

Trainer uses the SDK's wooden_fish example and hardware interface. The SDK supplies the compiler, libraries and device drivers separately. Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved. See [third-party notices](examples/trainer/notices/) for LVGL, lv_drivers, FreeType, tinyalsa, Noto Sans Hebrew, Signalsmith Stretch/Linear and LAME. No additional license is granted for upstream components.

[Build and test instructions](../BUILDING.md) · [All DISC apps](../README.md)
