# Auto transition fix — 2026-11-12

This is the historical implementation/test note for Build 43. That build later
passed its native CI gate. The 2026-12-01 local follow-up extends bounded
transitions to Enhanced MIDI, improves source tracking and resampling, and
adds further tests. See RELEASE_STATUS.md for current evidence and limitations;
the native requirements recorded below describe the earlier stage.

## Scope

- Remove the 32 ms exponential smoothing of Auto's complete target/source
  pitch ratio. It took about 96 ms to settle by 95%, introducing a pitch sweep
  even when the desired harmony note was held and only the input note changed.
- Use a separate validated, octave-guarded pre-EMA source estimate, followed
  by an exact, bounded 2 ms compensation ramp. Legacy detector EMA remains.
- Give Auto its own hysteretic melody decision so the legacy EMA does not
  supply intermediate notes during a leap. Existing planner dwell is retained.
- Crossfade only changed harmony targets over exactly 8 ms. The prepared
  alternate reader inherits fixed playback state before either branch renders
  the current sample. Smoothstep weights sum to one, avoiding a correlated
  equal-power gain bump. At completion the canonical reader adopts that state.
- During a fade, retain both audible branches and consider the latest request
  afterwards. No growing note queue, allocation, extra lookahead or changed
  reported latency. The alternate reader is idle outside a note transition.
- Hold source compensation during invalid tracking while the confidence gate
  releases, rather than making a tail fall towards unison.
- Preserve the actual current ratio on Auto entry/exit, including unfinished
  fades. Instrument source expression keeps its stable-anchor blend.

## Additional confirmed quality defect

All three VoiceBuffer rising-crossing helpers interpolated a crossing with
`i - previous / slope`, although previous belongs to sample `i-1`. The correct
coordinate is `(i-1) - previous / slope`. The one-sample-late result could fail
the subsequent pitch-mark validity check. The corrected helpers now have
analytic-position and self-validation regression tests.

This shared correction affects the synthesis phase in Manual/MIDI as well.
Their routing, parameter IDs, presets, and 38/26 ms glide behavior are retained;
do not promise bit-identical output to the old incorrect markers.

## Completed isolated C++ verification

The local Mac has no Xcode/SDK. A SHA-verified portable Zig 0.14.1 compiler was
used only in a temporary directory, targeting WASI and executed with Node.
The DSP headers use a math-only adapter for JUCE min/max/clamp/map/constants;
no fake processor, APVTS, audio host or UI was used. This executes the actual
C++ core, but is NOT a native JUCE/AU/VST3 build or DAW CPU measurement.

- Existing AutoHarmonyTests: passed.
- Existing DspSmokeTests before/after: passed.
- New AutoTransitionTests: optimized and debug/undefined-behavior-trap passes,
  with warning-clean `-Wall -Wextra -Wpedantic` compilation.
- Three sample rates: 44.1, 48 and 96 kHz. Sources include 65, 220 and 1700 Hz.
- Tests cover exact ramp/fade completion, source changes with a held target,
  latest-target interruptions, steady wrapper/canonical equivalence, unity
  handoffs, mode-entry seeding, reset, invalid values, pitch errors and
  transition sample-difference energy. Marker tests cover all three helpers.
- A four-voice isolated allocation harness rendered 48,000 samples with
  rapid/interrupted/unity transitions and resets: zero new/new[]/aligned-new
  calls while rendering, all output finite. This is not a full-processor
  allocation or native realtime callback-peak measurement.

In the synthetic target-step window, measured new pitch error was approximately
0.0014-3.34 cents, compared with 77.55-89.85 cents for the old 32 ms controller
on the same corrected core. An initially failing 44.1 kHz/1700 Hz case went
from 41.31 cents to 0.00139 cents after the marker correction. Test thresholds
were not loosened to pass that defect.

The real-detector synthetic rapid-source diagnostic still has transient
tracking error: about 166.6 cents mean absolute transition error versus 316.2
for the legacy-controller comparison. This is evidence of improvement in that
fixture, not a listening score or proof that every scratch is eliminated.
The YIN history and granular source reads still span different time intervals.

## Required before distributing a new plugin binary

1. Native universal JUCE build and all four CTest suites. Added processor
   integration coverage includes fast Auto phrases, Freeze, mode changes and
   unchanged reported latency; it has not been run by the portable core tests.
2. AU validation, VST3 scan and real editor snapshots, including the pending
   clearer UI wording from the preceding local pass.
3. Level-matched listening on the owner's failing vocal phrase and production
   songs. Check fast runs, octave jumps, consonants, held chords and silence.
4. Low-buffer realtime callback-peak/long-session tests. Two readers run briefly
   during note transitions, so average synthetic runtime is not sufficient.

No installed plugin has been replaced by these local source edits. A GitHub
test build needs the owner's approval; this is not a commercial release.
