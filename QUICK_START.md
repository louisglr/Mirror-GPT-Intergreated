# MIRROR · Quick start

## Start here

Use a clean, predominantly monophonic vocal. Set **Mode → Manual**, choose your
song's **Key / Scale**, and open **Harmony** to choose intervals. Start with two
voices, then add the other two if the arrangement needs them.

**Harmony Mix** controls the complete harmony bus, including its ambience:
0% = no generated harmonies; 100% = the existing full harmony balance.
It does not turn down the lead. This is an additive harmony-level control,
not a crossfade: for harmonies-only output, set **Lead Level** to Off.
The percentage is linear gain, so 50% is approximately -6 dB on the harmony bus.
Per-voice Level remains independent. Output trims the complete final signal.
The final safety limiter and global Warmth still operate on the combined output.

## MIDI

Select **MIDI**, then route MIDI from your DAW to the plugin. The exact routing
depends on the host; in Logic, use the MIDI-controlled Audio Unit effect routing
and provide the vocal as its audio input/side chain as appropriate to your setup.
Do not expect a normal audio insert to receive keyboard notes automatically.
Manual interval menus are disabled in MIDI mode because played notes determine
the pitches. Key / Scale remain saved but do not constrain the MIDI chord.

**Live** applies incoming note events immediately; it does not remove the pitch
engine's audio latency. **Aligned** delays note events by the reported processing
latency to follow a recorded vocal. Change routing/timing/mode between phrases,
then re-play the chord. Up to eight unique notes form the palette for four voices.
When more than eight notes are held, the eight lowest form the active palette.
Note ownership and sustain are independent on all 16 MIDI channels. Repeated
Note On on the same channel/note retriggers; it is not an overlapping-note counter.

## Shape the sound

- **Lead:** level, pan, pitch, width and gentle formant-like tone shaping.
- **Ensemble:** Humanize, Voice Colour, Width and the overall ensemble style.
- **Space & Colour:** short reflections (Space), plus global saturation (Warmth).
- **Harmony → Advanced:** per-voice Fine, Tone, Sat, Delay, Vibrato and Rate.
- **Original / Refined:** Original preserves v1.5's interpolation behavior.
  Refined smooths the interpolation-method transition near small upward shifts.
  Enhanced + Refined also uses stronger filtering for large upward shifts;
  this costs more CPU, especially with several voices two octaves up.
  It is not a new formant-preserving resynthesis engine.
- **Sound Version → Classic / Enhanced:** Classic retains the previous MIDI
  glide and ensemble behavior for an existing song. Enhanced enables the latest quality
  updates. This is separate from the Original / Refined interpolation choice.
  New instances use Enhanced; states saved before this control existed load
  Classic. Choose Enhanced explicitly to evaluate the new sound in an old song.
  Both versions receive the shared pitch-mark and alignment corrections.
  The longer filter support adds 20 samples of fixed alignment (about 0.42 ms
  at 48 kHz); selecting a sound version does not change the reported latency.

Use MIRROR's own **PRESET** menu to keep Key, Scale, Source, Tracking Range,
Sound Version, pitch engine, Harmony Mix and Output. All sounds recall voice
levels, Lead Level and Advanced settings. Old sessions load Original and
Harmony Mix 100% automatically. Tracking / Transition stay internally at their
existing fixed settings; nonfunctional knobs are no longer displayed.

Voices 01 has five groups of three sounds. The first twelve follow your chosen mode.

| Group | Sounds |
| --- | --- |
| Signature | **Cold Water** opens the chord with a low octave and a quiet ninth. **Paper Voices** keeps four parts close and dry. **Velvet Wire** pairs octaves with warmer saturation. |
| Intimate | **Second Skin** adds two staggered doubles. **Understory** sits below the lead. **Two Chairs** adds a single third above it. |
| Hooks | **Gold Rush** lifts the chorus. **Sunday Linen** adds a close second and wider sixths. **Basement FM** keeps low layers near the centre. |
| Wide & Cinematic | **Still Air** suspends fourths and fifths. **North Brass** keeps wind attacks short. **Afterimage** delays and spreads the highest layers. |
| MIDI Keys | **Cold Water Keys** responds to the bass note. **Paper Voices Keys** brings close chords to the front. **Velvet Wire Keys** responds strongly to velocity. |

Select a **Keys** sound to switch to MIDI with Close, Root and Aligned.
The three velocity sensitivities are 41%, 18% and 79%, respectively.
Play a new chord after switching. Key and Scale are hidden in MIDI and kept
intact. Pick a standard sound in the same editor to go back to Manual or Auto
if you started there. Starting in MIDI keeps you in MIDI. Changing Mode
yourself takes priority. The MIDI performance settings remain available.

In Auto and MIDI the mode supplies the notes. Each sound still determines
the active voices, their mix, colour and placement. To play a four-part
voicing exactly, try four distinct notes with **Close** and **Root**.
External AU and VST3 preset files recall a complete setup, including mode,
key and mix. Check those controls after loading a file from your DAW.

Master controls keep the preset name. Editing the texture switches to Custom,
as does changing a Keys sound's MIDI controls or leaving MIDI. Choose the
sound again to restore it. Reopening the editor shows Custom and leaves all
saved controls in place.

Typed values accept decimal commas or points. For example, enter `2,5 ms`
for a voice delay or `-3.5 dB` for Output. Invalid text leaves the value intact.

Double-click controls to reset. Click values to type. Percentages are displayed
as whole numbers; dB, fine pitch and small delays retain one useful decimal.
Pan / Pitch / Formant / Fine have centred neutral positions; amounts start at
the left. Tab and arrow keys support keyboard adjustment. Hover for help.

## What the controls mean

The friendlier names below keep the established parameter IDs and automation
meaning. Existing DAW automation may still show the original names in parentheses.

| Control | What you hear / what it changes |
|---|---|
| **Warmth** (Glue / Global Saturation) | Gentle saturation on the **whole mix, including your lead**. Higher settings add more harmonic colour. This is not a bus compressor. At zero, this global saturation stage is clean; the separate automatic harmony-bus glue still operates. |
| **Voice Colour** (Character) | Small alternating tone-shaping differences between the harmony voices, plus a little darker filtering, saturation and stereo spread. Higher settings give the voices more tonal contrast. It does not choose different notes or process the lead. |
| **Humanize** | Slow, irregular pitch and level drift on the harmony voices. This is separate from regular Vibrato and does not modulate Micro Delay. |
| **Width** (Spread) | Scales each harmony's pan position. A centre-panned voice stays centred. This changes stereo placement, not the musical spacing of chord notes. |
| **Space** (Ambience) | Short stereo reflections shared by the harmonies. It adds a small sense of space, not a long reverb tail, and does not add reflections to the lead. |
| **Ensemble Style** (Style) | Scales Humanize, Width and Space together. Tight is compact; Natural is the reference; Wide adds separation; Choir is widest and most spacious, with slightly less drift than Natural. It does not add more singers or choose a chord. |
| **Tracking Range** (Vocal Range) | Limits where the detector searches for the input note. Full (previously Auto) is a fixed 55-1100 Hz range, not automatic voice learning. Narrower choices can avoid octave confusion, but notes outside their range may not track. Instruments ignores this vocal choice and uses 55-2000 Hz. |
| **Response** (Auto Movement) | How quickly **Auto** accepts a new melody note before reconsidering the harmony. It does not change audio latency, vibrato or Humanize. Slow ignores more brief passing notes; Balanced is the middle ground; Fast follows shorter notes. |

The Response choices retain the original mapping: Slow = Calm, Balanced = Flow,
Fast = Responsive. The internal settling times remain 65 / 30 / 12 ms, assessed
at pitch-detector updates; these are not total audible latency measurements.
The first reliable note and user context changes do not wait for this settling
time. A new melody note can still retain the same chord when that chord fits.

In Enhanced, Style changes the curve of Width and Space while keeping their
whole range useful: the top part of either knob continues to make a difference.
Width zero centres the harmony voices, including when Voice Colour is raised.
Classic retains the old macro mappings to protect saved mixes. Choir in this
menu remains an ensemble style; a separate full-choir generator is not included.

**Auto Harmony** is the simpler name on the live display that previously said
"Listening for a melody". Sing or play one melodic line, with Key and Scale set.
The display shows the selected chord once Auto has a reliable note. This is the
same Auto arranger, not a new effect, and it does not analyse a backing track.
In Chromatic, Auto uses fifths / octaves rather than diatonic chord choices.

Hover a control **or its label** for a plain-English explanation. The footer
shows a short summary immediately while the full tooltip explains the details.
Keyboard-focused controls also provide a footer summary when no hovered control
has an explanation. Press **?** for the built-in quick guide.

**Copy Info** copies a plain-text summary to your clipboard: version/build,
source revision, Sound Version, sample rate, latency and current controls.
Paste it with a test report so the exact setup can be identified. Nothing is
uploaded or written to a file by the plugin.

## Installation and removal

Evaluation builds are not commercial installers. Do not replace a production
installation while a song is open. Keep a backup of the current plugin and
render important vocal stems before evaluating a different version.

The planned signed installer uses `/Library/Audio/Plug-Ins/Components/MIRROR.component`
and `/Library/Audio/Plug-Ins/VST3/MIRROR.vst3`. Check for older per-user copies in
`~/Library/Audio/Plug-Ins/` before installing: two copies can confuse host scanning.
Do not remove another plugin's files. To uninstall, quit the DAW and move only
the MIRROR bundles you installed to Trash, then restart/rescan the host.

This candidate has not yet been approved for sale. See RELEASE_STATUS.md.
