# MIЯЯOЯ v1.6.0 candidate — listening, MIDI and stability test

Do not replace a known-good production build until this checklist passes. Start
with a clean Logic project at 48 kHz / 64 samples, then repeat the marked tests
at 44.1 and 96 kHz.

## 1. Automated build gate

- Configure and build Release for arm64 and x86_64.
- Run `ctest --test-dir build -C Release --output-on-failure`.
- Confirm `MirrorProductQuality`, `MirrorEnsembleEffects`, `MirrorPitchQuality`
  `MirrorMidiTransition`, `MirrorHumanize`, `MirrorPitchTiming` and
  `MirrorRealtimeSafety` pass alongside the established suites. Keep their
  measurement logs; a passing finite-signal check is not a listening score.
- Record the architecture used for execution. A universal binary must be tested
  on arm64 and x86_64 separately before claiming coverage of both.
- Confirm the `MirrorDspSmoke` test passes across 22.05, 24, 29.4, 44.1, 48,
  96 and 192 kHz, including the saturation reference and invalid-state tests.
- Confirm `MirrorAutoTransitions` passes the bounded source compensation,
  note-crossfade, marker-coordinate, unity/reset and pitch-trajectory tests.
- Validate the MIDI-controlled Audio Unit with `auval -v aumf MIRR LGRL`.
- After building the VST3 bundle, run the separate host smoke executable:
  `"build/MirrorVst3HostTests_artefacts/Release/MirrorVst3HostTests" "$PWD/build/Mirror_artefacts/Release/VST3/MIRROR.vst3"`.
  It must scan, instantiate, process MIDI/audio, restore state and create an
  editor. Also scan/open the VST3 in the actual target DAW; the smoke executable
  is not a full third-party validation suite.
- Confirm `MirrorIntegration` passes state migration, master-mix isolation,
  Live/Aligned channel ownership and rendered pitch, buffer-size consistency,
  muted-voice isolation, silence wake-up, bypass PDC, automation and UI checks.
- Open AU and VST3 once and confirm the 840 × 640 editor renders.
- Inspect actual `ui-snapshots/` from the integration executable, not a mockup.
- Test at both normal and Retina/DAW-scaled display sizes.

## New release-candidate checks

- Mix=0 removes harmonies AND their ambience, but not the lead. Mix=100 restores
  the original balance. Output and Mix remain accessible on both pages.
- Save with Mix=42%, close/reopen: 42% must return. Load a v1.5 state into that
  same instance: Mix=100 and Pitch Engine=Original must return.
- Preset selection must preserve Key, Scale, Mode, Mix, master Output, Tracking
  Range, MIDI Velocity and Sound Version.
- New instances must select Enhanced. Load a Build 43 state into a previously
  Enhanced instance: Sound Version must return to Classic. Save/reload an
  explicitly Enhanced state and confirm Enhanced returns.
- Compare Classic and Enhanced on the same recorded phrase at matched loudness.
  Include MIDI note changes, Space, Micro Delay automation and maximum Width.
  Existing songs must remain on Classic until their new sound is accepted.
- At 48 kHz the longer interpolation support adds 20 samples (about 0.42 ms)
  of fixed alignment. Compare with host PDC enabled; Sound Version switching
  must not change reported latency. Classic retains previous effect behavior,
  but shared marker/priming fixes mean it is not a bit-identical old binary.
- Stress four simultaneous +24-semitone voices at 32/64 samples. Enhanced
  Refined filtering costs more CPU; record callback peaks and compare Original
  interpolation without confusing that control with Classic Sound Version.
- In every Ensemble Style, sweep Width and Space across their whole Enhanced
  range. The final 10% must remain responsive; Width zero must centre voices
  even with Voice Colour raised. Classic deliberately keeps the old mapping.
- Copy Info must identify build/source, Sound Version, sample rate, latency and
  settings. Merely opening or reading the summary must not change any parameter.
- On two MIDI channels, hold the same note and release just one. The other
  must remain. Repeat with separate sustain pedals and channel-specific panic.
- Refined: sweep through the 1.075 pitch ratio with bright input. Compare to
  Original; do not claim sonic improvement from the mathematical check alone.
- Auto: repeat fast phrases in Slow/Balanced/Fast, including held Freeze chords.
  Listen for a pitch sweep, clicks, amplitude holes and retained old syllables.
  Compare the same phrase and preset against the previous known-good build.
  Switch out of Auto during a chord transition and back during a sustained
  vowel. The new reader handoff must not insert a stale/default pitch.

## 2. Five-minute functional check

1. Insert MIЯЯOЯ on a mono recording and then a true stereo recording. The
   default Manual stack must arrive as one coherent sound.
2. Change Dry Pitch 0 → +1 → 0. The lead must remain stereo, return without an
   old fragment and produce no click at zero.
3. Toggle the host's plug-in Bypass repeatedly on a sharp transient. Timing
   must remain sample-aligned with the declared latency, with no old delay
   fragment or hard edge when the effect returns.
4. Enable only Voice 1 and 2. Solo a disabled Voice 3; Voice 1 and 2 must keep
   playing. Solo an enabled voice; only that voice should remain.
5. Open Harmony → Advanced. Fine, Tone, Sat, Delay, Vibrato and Vib Rate must
   appear for all four voices and remain editable.
6. Select a preset, then change an audible parameter. The preset field must
   read SELECT / CUSTOM. Re-select the preset and confirm its Advanced values
   restore. Key and Scale must not change.

## 3. Pitch and sound quality

- On a sustained clean vocal, compare Unison, +3, +5, +7 and +12. Each harmony
  must hold its intended centre without renewed buzz at grain boundaries.
- Sweep Fine Tune slowly through −10…+10 cents, explicitly checking ±1 cent.
  Movement must be continuous; no central dead band or stepped timbre.
- Move Humanize, Character, Formant, Tone, Saturation and Vibrato separately,
  then together. Listen for movement—not saw-wave pulsing, zipper noise or
  periodic crackle.
- Use a bright soprano at +12 and a low baritone at −12. Check sibilance,
  aliasing, body and pitch centre. Extreme shifts may have processing character,
  but must stay finite, controlled and musically usable.
- Compare one, two and four voices at matched loudness. Adding voices should
  form a single stack rather than four unrelated copies; the centre must remain
  stable and the output limiter must not narrow left/right independently.
- Test Global Saturation and per-voice Sat at 0, 25, 50 and 100%. No DC thump,
  level runaway or brittle high-frequency foldback is acceptable.

## 4. MIDI mode

- Hold C4–E4 with only Voice 1–2 enabled. The audible pitches must be C and E;
  disabled voices may not consume notes.
- Hold C4–E4–G4–B4 and compare Close, Open and Wide. All three must produce
  audibly different registers even with four notes and four voices.
- Compare Root, 1st, 2nd, 3rd and Auto inversions. Auto should minimise motion;
  fixed inversions should be deterministic.
- Change one note in a held four-note chord. Unchanged tones should remain
  stable while only reassigned voices fade/retarget. Repeat with sustain pedal.
- In Enhanced, hold a MIDI chord while the source sings rapid leaps. Listen
  for bent held harmonies and scratching. Retarget by a fifth/octave and compare
  against Classic's known 26 ms ratio glide at matched loudness.
- Send repeated note-on, note-off, CC64, All Notes Off and All Sound Off. There
  must be no stuck tone, hard click or allocation-like overload.
- Compare **MIDI Timing: Live** while playing to **Aligned** on a recorded vocal.
  Live should feel immediate. Aligned should place the chord change on the
  matching processed syllable after accounting for the reported latency.
- Automate the timing mode only while no notes are held; confirm no delayed
  event appears afterwards.

## 5. Transport and session state

- Loop across a phrase boundary for five minutes. No audio from the previous
  loop may leak into the new loop and no crackle may build over time.
- Seek forward/backward while playing, stop/start, and restart from bar 1.
  Pitch/grain/delay history must re-prime silently.
- Save/reopen a project in Manual and MIDI modes. All APVTS parameters must
  restore; the non-state-backed preset selector should honestly show Custom.
- Automate Enable, Solo, Dry Pitch, Formant, Tone, Sat, Delay and Output Gain.
  No stale audio, NaN propagation or abrupt uncontrolled edge is acceptable.
- Sweep Dry Pan, Dry Pitch, MIDI Velocity, Vibrato and Vib Rate while audio is
  running. Their smoothing must prevent block-edge clicks and zipper steps.

## 6. Long-session and performance matrix

Run at least 30 minutes per critical configuration:

| Sample rate | Buffer | Voices | Required exercise |
|---|---:|---:|---|
| 44.1 kHz | 64 | 4 | Manual, Humanize/Character movement |
| 48 kHz | 32 or 64 | 4 | MIDI chord changes, Live and Aligned |
| 48 kHz | 128 | 4 | Loop/seek/stop-start stability |
| 96 kHz | 64 | 4 | Bright vocal, +12, saturation sweep |
| 96 kHz | 256 | 4 | 30-minute render and null/finite check |

Record Logic's CPU meter and any overload timestamp. A repeatable overload at
32 samples is important data; a single unrelated system spike is not evidence
of a plugin leak. Report DAW version, Mac model/chip, sample rate, buffer,
source, mode, preset and exact control values with every failure.

## 7. Release acceptance

The candidate is accepted only when:

- automated DSP tests, universal build and AU validation are green;
- no repeatable crackle or stale-history event occurs in the long-session matrix;
- MIDI note ownership, sustain, panic, voicing and timing all pass;
- preset/UI behaviour matches the audio state;
- at least three different vocal recordings have passed blind level-matched
  comparisons against the previous known-good build.
