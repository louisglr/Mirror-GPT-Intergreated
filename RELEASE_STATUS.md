# MIRROR 1.6.0 development candidate — not cleared for sale

## Factory presets after Build 48

The editor embeds Voices 01 with twelve standard sounds and three MIDI Keys
variations. All fifteen recall Advanced values for enabled and muted voices
and keep Key, Scale, Source, engine, Harmony Mix and Output. The Keys sounds
select MIDI and set voicing, inversion, timing and velocity sensitivity.
Projects still store actual parameter values. Native integration tests exercise
all 540 combinations of preset, root and scale, plus isolated harmony audio
and return from MIDI Keys. No host parameter IDs or DSP code changed.

## Scope of this pass

- New vector JUCE skin and 840 × 640 two-page layout; no screenshot backgrounds.
- Persistent, automatable Harmony Mix and Output on both pages.
- Separate appended `harmonyMix` parameter (version hint 2), unity by default.
  Legacy `harmony` remains ignored so old automation cannot change old mixes.
- Old state migration restores Mix=100% and Pitch Engine=Original, including
  when an old state is loaded into an already-used instance.
- Optional Refined interpolation with a continuous Hermite/sinc transition.
  New instances default to Refined; legacy songs remain Original.
- Shared channel-aware MIDI ownership in Live/Aligned modes, channel-specific
  sustain and CC120/121/123 handling; retained overflow note ownership.
- Queue overload fails closed instead of losing a release and hanging a voice.
- Long SysEx discarded before constructing owning MIDI messages on audio thread.
- Added full-processor, state migration, MIDI, UI and screenshot regression tests.
- Tighter one-cent test and explicit interpolation-boundary regression.
- A manually gated signing/notarisation/installer script. It is not connected to
  automatic publication and has not been run with release credentials.

## Verification status

[Build 46](https://github.com/louisglr/Mirror-GPT-Intergreated/actions/runs/46707705531)
passed the macOS universal build, CTest, AU validation and VST3 host smoke
at source revision `5d5c98ea6faef87adc21b23b8509e2de6f03d3bb`.

### Quality pass — 2026-12-15

- Double-precision biquad state and smoothing address large high-pass response
  errors and instability at high sample rates. This stability fix applies to
  both sound versions. Bass balance can change in previously affected sessions.
- Enhanced refines short-period pitch estimates and accepts the exact limits
  of each tracking range within one cent. Classic keeps its previous estimator.
- Manual scale notes are reused by the register filters. No audio lookahead
  or additional plugin latency is introduced.
- Six factory textures, localised numeric entry and live preset behaviour are
  covered by the native editor tests. CI also checks the wet signal by itself.
- See the workflow for this revision for its native results. The historical
  measurements below describe the earlier build.

### Local verification — 2026-12-01

Ten actual C++ component suites pass using SHA-verified Zig 0.14.1 targeting
WASI, executed by Node: AutoHarmony, DspSmoke, AutoTransition, ProductQuality,
EnsembleEffects, PitchQuality, MidiTransition, Humanize, PitchTiming and
RealtimeSafety. The adapter supplies only JUCE math and, for the two relevant
tests, a deterministic Random implementation; the native targets link JUCE.
It supplies no fake processor, APVTS, host or UI. Selected changed DSP suites
also pass unoptimised builds with undefined-behaviour traps.

- Corrected Space wet-path allpass magnitude/energy, fixed-tap delay changes,
  exact-zero pitch markers, shared-epoch priming and original interpolation
  compatibility are covered by signal regressions.
- Enhanced tracking uses newer YIN source pairs without increasing the pair
  count or work budget. In the held-440-Hz rapid-source fixture, mean transient
  error changes from 154.9/147.3/230.7 cents to 43.4/9.1/17.1 cents at
  44.1/48/96 kHz. These are fixture measurements, not listening scores.
- Enhanced resampling improves the tested upward-shift alias components, but
  is more expensive: the WASI four-reader microbenchmark is about 1.5x for
  representative ratios and 3.3x for four simultaneous +24-semitone readers.
  This is not a native callback-deadline measurement. Tables add about 1.57 MB
  per processor, allocated in prepare; the longest kernel has 64 taps.
- The composite four-voice test processes 120 synthetic seconds, 17 resets,
  automation, quality switches and NaN input with zero tracked heap calls,
  finite bounded output and a silent final tail. It does not execute the full
  AudioProcessor or establish a 30–60 minute Logic-session result.
- The larger interpolation support increases fixed reported alignment by
  20 samples (about 0.42 ms at 48 kHz), in both versions. Quality switches do
  not change reported latency. Classic also receives shared priming/marker
  correctness fixes and the negligible Humanize lookup approximation.

Full-processor MIDI pitch/buffer-size, muted-voice isolation, silence wake-up,
state migration, diagnostic and UI regressions are added but still need their
native run. The same applies to the actual-bundle VST3 host smoke and AU scan.

The local machine has no working Xcode SDK. Editing the workflow does not mean
that it has run. GitHub upload/build requires the owner's approval; none is
triggered automatically by this local quality pass. No installed plugin is
replaced and no release version number has been incremented.

### Compatibility and identification

- Old states missing `qualityRevision` restore **Classic**, which keeps the
  previous MIDI glide, ensemble effects and style mappings. New instances use
  **Enhanced**. Presets preserve that choice. Shared pitch-mark and alignment
  corrections apply to both; Classic is not promised to be bit-identical to
  Build 43.
- Original / Refined remains the separate interpolation control. Do not equate
  Original with Classic or Refined with Enhanced; these are independent choices.
- Standard sounds preserve performance controls. The dedicated MIDI Keys
  settings are described above.
- CI supplies a build number and exact source revision. Copy Info exposes those
  strings plus current audio/control settings without sending data anywhere.
- CI records the architecture that actually ran the tests. Universal compilation
  does not establish that both slices were executed.
- The new JUCE VST3 host executable scans and loads the built bundle, processes
  audio/MIDI, checks state and creates an editor. It is a smoke test, not a full
  third-party validator or evidence of every DAW's compatibility.

## Hard release gates

1. Build both architectures; run CTest and the new VST3 host smoke, validate AU,
   and perform independent target-host scans. Execute tests on both architectures.
2. Inspect real captured Main/MIDI/Harmony/Advanced pages, text entry, keyboard
   focus, tooltips and DAW display scaling. Test minimum supported macOS.
3. Level-matched vocal listening on at least three singers, including the two
   production songs. Verify Original playback against v1.5; document differences
   from corrected multichannel/overload MIDI handling rather than promising
   bit-identical behavior for every MIDI edge case.
4. 30–60 minute real-time low-buffer tests and offline bounce; measure callback
   peaks, not only average CPU. Confirm no crackle builds over time.
5. Developer ID Application + Installer identities and an Apple notarisation
   profile. Sign, notarise, staple and validate the exact tested build. Test
   install, DAW rescan, removal and rollback on a clean Mac.
6. Confirm an appropriate JUCE licence, third-party notices and branding rights.
   Owner-approved EULA, privacy, support contact, system requirements and refund
   terms. No artist endorsements or guaranteed imitation claims.
7. Decide checkout/download delivery and whether activation is needed. No DRM,
   subscription, telemetry, account signup or payment system was added implicitly.

## Deliberately deferred, not silently "fixed"

- Full formant-preserving resynthesis: the existing Formant control remains a
  four-band tonal shaper. A replacement needs its own vocal A/B qualification.
- Exact per-grain timestamp alignment is not claimed. Source-pair timestamps
  are diagnostic; a tested history lookup performed worse than recent pairs
  alone and was not integrated. Octave guards still deliberately require
  evidence before accepting a large jump.
- Classic intentionally retains the previous MIDI glide/fade behavior. Evaluate
  Enhanced against real song references before making it the choice in an old mix.
- Auto now exists as a key-aware melody arranger. Backing-track chord recognition,
  adaptive singer learning and a separate full-choir generator remain outside
  this change set.
- Windows/AAX support. Current distribution target remains macOS AU + VST3.

## Owner decisions needed

- Approve an isolated GitHub test branch/build (not a public release).
- Confirm availability of Apple Developer credentials and JUCE licensing.
- Provide a support address / seller identity, and choose the sales-delivery
  route and licence policy before legal copy and an installer can be finalized.

Sources checked 2026-09-24:
- Apple Developer ID: https://developer.apple.com/developer-id/
- Apple certificates: https://developer.apple.com/help/account/certificates/create-developer-id-certificates
- JUCE 9 licence: https://juce.com/legal/juce-9-licence/

These are release-engineering gates, not a legal opinion or certification.
