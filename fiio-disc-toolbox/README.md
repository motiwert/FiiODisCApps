# Musician's Toolbox for SNOWSKY DISC

A compact, offline toolkit for practising an instrument on the round DISC display.
No internet connection or changes to stock firmware are required. The optional live BT tuner needs a compatible Bluetooth headset microphone.

[Download the TF card ZIP](downloads/Toolbox-TF.zip) · [Build and testing guide](../BUILDING.md)

![Toolbox screens on the simulated 360×360 display](Toolbox-UI.png)

## Install

Extract the ZIP to the TF card root, merge the `apps` directory and open
`apps/toolbox/app.json` in the DISC file browser. Confirm installation.
Start with wired headphones off your ears and low volume. Swipe right on the Toolbox controls to exit, or use the DISC's long-press exit. The stock player is not modified.

## Swipe navigation

Swipe up on the home screen for Circle of fifths, BT tuner and Bluetooth. Within a tool, swipe up/down between its control pages. Metronome separates tempo/start from rhythm and volume; Tuning whistle separates instrument/sound, direct note selection, octave and reference options; Scales and Chords separate selectors, diagrams and options; BT tuner has a second calibration page. Back returns to the tool menu.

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
Stop sound before removing headphones. Guitar voicings are generated
from note membership, bass inversion, fret span and a simple fingering/barre
heuristic; unusual grips may be harder than familiar textbook shapes.
No audio files are created or changed.

## Bluetooth audio

1. Put the receiver in pairing mode and start at low volume.
2. Swipe up from the Toolbox home screen and tap **Bluetooth**, select the speaker or headphones, wait for Connected, then tap Back.
3. Start the metronome, tuning whistle, scale drill or chord preview. The volume control shows **BT** and uses a separate 0–10 wireless level. The last successful connection and wireless volume are shared with the other apps via `apps/.last-bt`; tap Bluetooth to reconnect. Cancel or failure opens the usual device search.
4. Disconnect or switch Bluetooth off before using wired output. A failed wireless stream does not automatically switch to the jack.

A2DP output has transport latency; wired audio is preferable for low-latency metronome practice.

## BT tuner (headset microphone)

1. Swipe up from the Toolbox home screen and open **Bluetooth**, connect your headset and wait for **Connected**. Tap Back.
2. Swipe up from Home and open **BT tuner**. It reuses the connected headset and opens its HFP/HSP microphone automatically, without another scan or pairing. If no headset is connected, it displays **Bluetooth not connected** with a shortcut to the Bluetooth menu. A2DP-only speakers do not provide a microphone.
3. Play one sustained note near the headset mic. The display shows the note, measured frequency, signed cents and a flat/center/sharp meter. Within ±5 cents it shows **In tune**.
4. Tap the mode to cycle through Chromatic, Guitar and Violin. Guitar and violin modes target the nearest standard open string; chromatic targets the nearest semitone. Swipe up to use the A4 minus/plus buttons to calibrate the reference (415–466 Hz).
5. **Pause** stops microphone capture; **Listen** resumes on the same link. **Back** closes capture without deliberately disconnecting the headset. Playback stops while tuning; headset-specific profile compatibility needs physical testing.

The tuner accepts mono S16_LE HFP/HSP audio at 8 or 16 kHz and analyzes samples locally using YIN with fractional-period refinement (tested approximately A1–E6). It is a monophonic tuner. Headset noise suppression and call-audio bandwidth may affect accuracy; no microphone audio is saved, played back, or transmitted elsewhere.

## Source

See [source and tests](examples/toolbox/) and [BUILDING.md](../BUILDING.md).
The app uses the same SDK framebuffer, touchscreen and DAC interfaces as
the other DISC apps. The simulated Bluetooth/audio tests, touchscreen tests and MIPS pitch detector tests pass. Actual Bluetooth pairing, microphone capture, headset-specific accuracy and latency require physical hardware testing.
