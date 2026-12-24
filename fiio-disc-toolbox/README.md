# Musician's Toolbox for SNOWSKY DISC

A compact, offline toolkit for practising an instrument on the round DISC display.
No microphone, internet connection or changes to stock firmware are required.

[Download the TF card ZIP](downloads/Toolbox-TF.zip) · [Build and testing guide](../BUILDING.md)

![Toolbox screens on the simulated 360×360 display](Toolbox-UI.png)

## Install

Extract the ZIP to the TF card root, merge the `apps` directory and open
`apps/toolbox/app.json` in the DISC file browser. Confirm installation.
Start with wired headphones off your ears and low volume. Use the Back button
or the DISC's long-press exit. The stock player is not modified.

## Tools

- **Metronome:** 20–300 BPM; tap tempo, 1–12 beats per bar, subdivisions 1–4,
  first-beat accent, and optional +2/+5 BPM every four bars. Tap Start/Stop.
- **Tuning whistle:** guitar (E2 A2 D3 G3 B3 E4), violin (G3 D4 A4 E5)
  and chromatic reference pitches C1–C7. Tap the desired string or note;
  use Oct −/+ to change chromatic octave. Options opens the A4 calibration
  (415–466 Hz) and pure/harmonic-rich tone controls. This is a reference pitch,
  not a microphone tuner.
- **Scales:** 12 roots, 12 scale formulas, keyboard or first-position guitar
  fretboard, note names and an ascending/descending repeating practice drill.
  Melodic minor uses the jazz/ascending formula in both directions.
- **Chord dictionary:** 12 roots and 16 chord types. Switch between keyboard
  and guitar, cycle inversions and up to four complete guitar shapes.
  Sound previews the displayed voicing; Find opens reverse chord lookup,
  where tapping piano keys identifies matching chord names.
- **Circle of fifths:** tap any major/relative-minor pair to see the
  key signature and its IV and V chords.

Volume uses the same 0–10 hardware attenuation range as Trainer, with
explicit −/+ controls. Maximum level is raised; start low.
Stop sound before removing headphones. Toolbox currently uses the wired DAC;
Bluetooth is not supported in this version. Guitar voicings are generated
from note membership, bass inversion, fret span and a simple fingering/barre
heuristic; unusual grips may be harder than familiar textbook shapes.
No audio files are created or changed.

## Source

See [source and tests](examples/toolbox/) and [BUILDING.md](../BUILDING.md).
The app uses the same SDK framebuffer, touchscreen and DAC interfaces as
the other DISC apps. On-device behavior, latency and sound levels require
physical hardware testing.
