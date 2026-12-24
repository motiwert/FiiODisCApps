# Musician's Toolbox for SNOWSKY DISC

A compact, offline toolkit for practising an instrument on the round DISC display.
No internet connection or changes to stock firmware are required. The optional live BT tuner needs a compatible Bluetooth headset microphone.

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
Stop sound before removing headphones. Guitar voicings are generated
from note membership, bass inversion, fret span and a simple fingering/barre
heuristic; unusual grips may be harder than familiar textbook shapes.
No audio files are created or changed.

## Bluetooth audio

1. Put the receiver in pairing mode and start at low volume.
2. Tap **Bluetooth** on the Toolbox home screen, select the speaker or headphones, wait for Connected, then tap Back.
3. Start the metronome, tuning whistle, scale drill or chord preview. The volume control shows **BT** and uses a separate 0–10 wireless level. The last successful playback connection is remembered on the card; reopen Bluetooth to reconnect.
4. Disconnect or switch Bluetooth off before using wired output. A failed wireless stream does not automatically switch to the jack.

A2DP output has transport latency; wired audio is preferable for low-latency metronome practice.

## BT tuner (headset microphone)

1. Tap **BT tuner**. Toolbox stops any reference playback and releases the A2DP service.
2. Tap **Find headset** and select a compatible headset in pairing mode. It must expose a mono S16_LE HFP/HSP microphone at 8 or 16 kHz. A2DP-only speakers will not work.
3. Play one sustained note close to the headset mic. The display shows the note, measured frequency, signed cents and a visual flat/center/sharp meter. Within ±5 cents it shows **In tune**.
4. Tap the mode button to cycle **Chromatic**, **Guitar**, and **Violin**. Guitar and violin modes target the nearest standard open string; chromatic mode targets the nearest semitone. Set A4 (415–466 Hz) with the top controls.
5. **Pause** stops microphone capture; **Listen** resumes. **Headsets** returns to device search. **Back** closes the mic and releases Bluetooth. Open **Bluetooth** again if you want to return to A2DP playback.

Pitch detection uses a locally computed YIN difference function with fractional-period refinement; the test range is approximately A1–E6 (55–1319 Hz) at 8 and 16 kHz. It is a monophonic tuner, not a chord detector. Headset noise suppression and restricted call-audio bandwidth may affect accuracy, especially for quiet, very low or very high notes. No microphone audio is saved, played back or transmitted elsewhere. The microphone mode and A2DP mode are deliberately not used simultaneously.

## Source

See [source and tests](examples/toolbox/) and [BUILDING.md](../BUILDING.md).
The app uses the same SDK framebuffer, touchscreen and DAC interfaces as
the other DISC apps. The simulated Bluetooth/audio tests, touchscreen tests and MIPS pitch detector tests pass. Actual Bluetooth pairing, microphone capture, headset-specific accuracy and latency require physical hardware testing.
