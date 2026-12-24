# Trainer for FiiO SNOWSKY DISC

Practice a song in a different key or at a slower tempo. Trainer plays audio directly from your TF card and leaves the original files untouched.

![Trainer home screen, playback controls and Hebrew file browser](Trainer-UI.png)

## Install

Use DISC firmware with third-party app support and the FiiO decoder. Copy the complete `apps/trainer` folder from the TF package to the card, open `apps/trainer/app.json` in File Browser and confirm installation. Start at low volume. Trainer takes over playback and supports wired headphones and Bluetooth.

[Download Trainer for the TF card](downloads/Trainer-Plus-TF.zip) · [Bluetooth pairing guide](examples/trainer/Bluetooth.md)

Bluetooth routing was tested with simulated audio devices. Pairing and playback on the DISC still need verification.

## Practice

1. Tap **Open** and select an audio file. The browser supports Hebrew filenames. **Show all** reveals other extensions. Playback depends on the firmware decoder.
2. Adjust **Pitch** by up to six semitones in either direction. For A minor to B minor use **+2**.
3. Set **Speed** between 50% and 150% in 5% increments. Try **75%** to practice a difficult passage.
4. Hold a plus or minus button to repeat. Tap the value to reset that row.
5. The key row estimates the original key during playback and displays the current key after transposition. For example, `Am > Bm` at +2.


## Key detection

The built-in lightweight chroma/profile estimator uses original decoded PCM, before pitch and speed processing. It runs progressively over approximately the first minute of non-silent audio; typically several seconds are needed before showing a stable result. It finds major/minor keys, not individual chords or modulations. It may be uncertain or wrong for short tracks, unusual tuning, sparse harmony, percussion or songs changing key. No tags or files are modified. It is not the libKeyFinder implementation.

## Credits

Trainer uses the SDK's wooden_fish example and hardware interface. The SDK supplies the compiler, libraries and device drivers separately. Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved. See [third-party notices](notices/) for LVGL, lv_drivers, FreeType, tinyalsa and Noto Sans Hebrew. No additional license is granted for upstream components.

[Build and test instructions](../BUILDING.md) · [All DISC apps](../README.md)
