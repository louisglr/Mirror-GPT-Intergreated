# MIЯЯOЯ — v1.6.0 development candidate

**Local quality-development source, not a new commercial release.**

Build 43 passed its universal macOS build, four CTest suites and AU validation.
The newer local quality changes have not yet passed a complete native AU/VST3
build or real-vocal listening acceptance. These are separate verification states;
see [RELEASE_STATUS.md](RELEASE_STATUS.md).

This candidate adds a live vector UI, persistent Harmony Mix / Output,
channel-aware MIDI ownership, optional refined interpolation and full-processor
regression tests. Read [RELEASE_STATUS.md](RELEASE_STATUS.md) for exact scope,
verification status and remaining release gates. [QUICK_START.md](QUICK_START.md)
documents the new workflow; the v1.5 notes below describe the retained foundation.

Harmony Mix is now an independent, smoothed 0–100% harmony-bus level, not a
dry/wet crossfade. The ignored old `harmony` parameter is retained for session
compatibility. Old sessions restore the new mix at 100% and the Original engine.
All internal presets preserve Harmony Mix, Output, Tracking Range, Key and Scale.

**Sound Version → Classic / Enhanced** separates session compatibility from
new processing. Existing states without that parameter restore Classic; new
instances use Enhanced. The separate Original / Refined choice still controls
pitch interpolation. Presets preserve both choices. **Copy Info** copies the
build identity and audio settings locally for a useful test report.

## Instruments and Auto development pass

Source now offers **Vocal / Instruments**, independently of **Manual / MIDI /
Auto** harmony control. Instruments is for one melodic source, including winds;
it extends tracking to 2 kHz, preserves more upper harmonics and expressive
pitch movement, and uses a gentler low-level gate. It does not track polyphonic
chords. Auto arranges diatonic triads within your chosen Key / Scale, favouring
small voice movements and ignoring brief passing notes. Choose Close / Open /
Air and Slow / Balanced / Fast. Chromatic deliberately uses parallel fifths
and octaves, because it supplies no major/minor context.

This is deterministic musical logic, not backing-track chord recognition or
automatic key detection. Only enabled/solo-participating voices receive notes.
The original two-value Manual/MIDI automation mapping is preserved. Read
[EXPERIMENTAL_MODES.md](EXPERIMENTAL_MODES.md) for behaviour and listening checks.

The actual JUCE editor is 840 × 640; tests can capture its six UI states with:

```sh
"build/MirrorIntegrationTests_artefacts/Release/MirrorIntegrationTests" "$PWD/ui-snapshots"
```

The commercial packaging script is deliberately separate from evaluation CI:
see `scripts/package-macos.sh`. It requires approved legal documents, successful
tests, real Developer ID identities and a configured notarisation profile.

## Retained v1.5 foundation

MIЯЯOЯ is a four-voice vocal harmonizer for macOS. It combines scale-aware
Manual harmonies with playable MIDI harmony, per-voice tone shaping and a
compact two-page workflow.

This branch is a release candidate for listening and compatibility testing. It
is not the final signed commercial installer.

## What changed in v1.5

### Sound and long-session stability

- The pitch-synchronous engine now keeps a continuous sample phase when the
  detected vocal period changes. New grains follow the strongest active grain
  and reject ambiguous pitch marks, reducing renewed combing and scratchy
  transitions on real vocals.
- A one-cent Fine Tune value now reaches the pitch engine. Exact unison remains
  a transparent, fixed-latency path without the former ±3.5-cent dead zone.
- The band-limited reader interpolates both fractional phase and anti-alias
  cutoff, removing small timbre steps during glides and vibrato.
- Saturation now uses first-order antiderivative anti-aliasing (ADAA),
  zero-centred asymmetry and DC removal for smoother colour without adding a
  hidden latency stage. Its exact curve is precomputed outside the audio
  callback and evaluated with continuous Hermite interpolation, avoiding a
  sustained bank of expensive transcendental operations.
- Transport restarts, seeks and loop jumps clear old pitch, grain, delay and
  filter history before rendering the new position.
- Dry Pitch preserves the input stereo side around the shifted centre instead
  of collapsing every non-zero setting to mono.

### CPU and response

- YIN pitch analysis is divided into deterministic, bounded slices. The old
  low-note analysis could create a roughly 177,000-operation burst every
  10 ms; the new path performs at most 640 small analysis units per input
  sample and allocates nothing in the callback.
- Pitch-mark renewal is staggered across the dry reader and four harmony
  readers, flattening the periodic CPU crest that could become audible in a
  long, low-buffer session. Silent voices and exact-unison readers sleep until
  they are needed, then re-prime behind a short fade.
- Pitch detection now retains the same low-frequency/DC behaviour from 22.05
  through 192 kHz instead of thinning the detector input at high sample rates.
- The locked 100% Tracking mapping was reversed in the old implementation. It
  now selects the intended fast 7 ms correction response.
- Manual voice transitions use a responsive 38 ms target instead of the old
  155 ms path. MIDI keeps a faster 26 ms target with click-free retarget fades.

### MIDI and workflow

- Open and Wide now reshape the notes of a complete four-note chord; they no
  longer affect only duplicated notes.
- Chord reassignment fades the affected voice out, changes its target at zero,
  then fades it back in. Unchanged chord tones stay stable.
- **MIDI Timing** offers two explicit behaviours:
  - **Live**: lowest playing latency; MIDI is applied at the incoming sample.
  - **Aligned**: chord changes are delayed by MIЯЯOЯ's reported granular
    latency so they address the matching recorded vocal syllable.
- The disabled-voice Solo edge case no longer silences every audible voice.
- The **PRESET** menu contains all 15 Voices 01 sounds with individual
  Advanced settings. Try Cold Water, Paper Voices or Velvet Wire. The twelve
  standard sounds work in Manual, Auto or MIDI. The three **MIDI Keys**
  variations select MIDI, Close, Root, Aligned and their own Velocity.
  Play a fresh chord. When browsing back to a standard sound, the editor
  returns to Manual or Auto if that is where the Keys audition began.
  External DAW preset files restore complete snapshots, including the key
  and master controls.
- The preset field honestly shows **SELECT / CUSTOM** after manual edits or a
  restored session. MIDI controls and Output Gain are exposed in the UI;
  Tracking and Transition remain fixed internally. Their dead UI controls are
  hidden in v1.6; the newly added Harmony Mix is active and independent.

## Build locally

Requirements: macOS, a selected working Xcode or Xcode Command Line Tools SDK,
CMake 3.22+, and an
internet connection on the first configure so CMake can fetch JUCE 9.0.1.

```sh
xcode-select --install
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DMIRROR_BUILD_ID=local -DMIRROR_SOURCE_REVISION=uncommitted
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
"build/MirrorVst3HostTests_artefacts/Release/MirrorVst3HostTests" \
  "$PWD/build/Mirror_artefacts/Release/VST3/MIRROR.vst3"
```

The Xcode generator (`-G Xcode`) requires the full Xcode application; it cannot
use a Command Line Tools-only installation. CI uses Xcode and writes its run
number and source commit into the plugin and `BUILD_INFO.txt`. A universal
binary containing both architectures does not prove that tests ran on both;
the QA artifact records the architecture actually used for execution.

The VST3 executable independently scans, loads and processes the built bundle,
checks MIDI/state and creates its editor. It is a host smoke test, not a complete
third-party validator or a substitute for testing the target DAWs.

AU, VST3 and Standalone artefacts are placed under
`build/Mirror_artefacts/Release/`.

## Install a local test build in Logic Pro

```sh
ditto "build/Mirror_artefacts/Release/AU/MIRROR.component" \
  "$HOME/Library/Audio/Plug-Ins/Components/MIRROR.component"
codesign --force --deep --sign - \
  "$HOME/Library/Audio/Plug-Ins/Components/MIRROR.component"
killall AudioComponentRegistrar
```

Restart Logic after installing.

## Before calling it a product release

Run [TESTING.md](TESTING.md) and complete [RELEASE_CHECKLIST.md](RELEASE_CHECKLIST.md).
A commercial macOS download still needs Developer ID signing, notarisation,
an installer/uninstaller, licence and privacy/support material. The GitHub
test artefact is ad-hoc signed for evaluation; Gatekeeper should not be treated
as complete until the final Apple credentials are configured.

## Quality scope

MIЯЯOЯ uses original time-domain, phase-locked pitch-synchronous DSP. Its goal
is a cohesive, expressive processed-vocal sound; it does not copy a proprietary
processor, endorse an artist, or guarantee an exact recording's sound on every
source. Moderate intervals and a clean, well-recorded lead remain the most
natural starting point for any real-time harmonizer.
