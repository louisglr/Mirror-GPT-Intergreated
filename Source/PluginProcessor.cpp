#include "PluginProcessor.h"
#include "PluginEditor.h"

MirrorAudioProcessor::MirrorAudioProcessor()
    : AudioProcessor(BusesProperties()
                          .withInput("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    cacheParameterPointers();
    for (auto& level : currentVoiceVisualLevels)
        level.store(0.0f, std::memory_order_relaxed);
    for (auto& note : currentHarmonyNotes)
        note.store(-1, std::memory_order_relaxed);
}

MirrorAudioProcessor::~MirrorAudioProcessor() {}

void MirrorAudioProcessor::cacheParameterPointers()
{
    const auto get = [this](const juce::String& id)
    {
        auto* value = apvts.getRawParameterValue(id);
        jassert(value != nullptr);
        return value;
    };

    parameterValues.rootNote = get("rootNote");
    parameterValues.scaleType = get("scaleType");
    parameterValues.vocalRange = get("vocalRange");
    parameterValues.harmonyStyle = get("harmonyStyle");
    parameterValues.tracking = get("tracking");
    parameterValues.glide = get("glide");
    parameterValues.freeze = get("freeze");
    parameterValues.mode = get("mode");
    parameterValues.midiVelocity = get("midiVelocity");
    parameterValues.midiVoicing = get("midiVoicing");
    parameterValues.midiInversion = get("midiInversion");
    parameterValues.midiTiming = get("midiTiming");
    parameterValues.dry = get("dry");
    parameterValues.dryPan = get("dryPan");
    parameterValues.dryFormant = get("dryFormant");
    parameterValues.dryPitch = get("dryPitch");
    parameterValues.dryWidth = get("dryWidth");
    parameterValues.humanize = get("humanize");
    parameterValues.character = get("character");
    parameterValues.spread = get("spread");
    parameterValues.ambience = get("ambience");
    parameterValues.harmony = get("harmony");
    parameterValues.harmonyMix = get("harmonyMix");
    parameterValues.engineQuality = get("engineQuality");
    parameterValues.qualityRevision = get("qualityRevision");
    parameterValues.inputProfile = get("inputProfile");
    parameterValues.autoHarmony = get("autoHarmony");
    parameterValues.autoVoicing = get("autoVoicing");
    parameterValues.autoMotion = get("autoMotion");
    parameterValues.globalSaturation = get("globalSaturation");
    parameterValues.outputGain = get("outputGain");

    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        const juce::String index(i + 1);
        parameterValues.voiceEnable[(size_t) i] = get("voiceEnable" + index);
        parameterValues.voiceSolo[(size_t) i] = get("voiceSolo" + index);
        parameterValues.voiceInterval[(size_t) i] = get("voiceInterval" + index);
        parameterValues.voiceLevel[(size_t) i] = get("voiceLevel" + index);
        parameterValues.voicePan[(size_t) i] = get("voicePan" + index);
        parameterValues.voiceFormant[(size_t) i] = get("voiceFormant" + index);
        parameterValues.voiceFineTune[(size_t) i] = get("voiceFineTune" + index);
        parameterValues.voiceTone[(size_t) i] = get("voiceTone" + index);
        parameterValues.voiceSaturation[(size_t) i] = get("voiceSaturation" + index);
        parameterValues.voiceMicroDelay[(size_t) i] = get("voiceMicroDelay" + index);
        parameterValues.voiceVibrato[(size_t) i] = get("voiceVibrato" + index);
        parameterValues.voiceVibratoRate[(size_t) i] = get("voiceVibratoRate" + index);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout MirrorAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    using Range = juce::NormalisableRange<float>;

    auto add01 = [&](const char* id, const char* name, float def)
    {
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ id, 1 }, name, Range(0.0f, 1.0f, 0.001f), def));
    };
    auto addBipolar = [&](const char* id, const char* name, float def)
    {
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ id, 1 }, name, Range(-1.0f, 1.0f, 0.001f), def));
    };

    // --- INPUT ---
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "rootNote", 1 }, "Key",
        juce::StringArray{ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "scaleType", 1 }, "Scale",
        juce::StringArray{ "Chromatic", "Major", "Minor" }, 1));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "vocalRange", 1 }, "Vocal Range",
        juce::StringArray{ "Auto", "Bass", "Baritone", "Tenor", "Alto", "Soprano" }, 0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "harmonyStyle", 1 }, "Harmony Style",
        juce::StringArray{ "Tight", "Natural", "Wide", "Choir" }, 1));

    // These three core performance stages are intentionally full-scale in MIRROR.
    // Per-voice level and the dry control still determine the musical balance.
    add01("tracking", "Tracking", 1.0f);
    add01("glide", "Glide", 1.0f);
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "freeze", 1 }, "Freeze", false));

    // --- MODE (kun Manual/MIDI) ---
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "mode", 1 }, "Mode",
        juce::StringArray{ "Manual", "MIDI" }, 0));
    add01("midiVelocity", "MIDI Velocity", 0.0f);
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "midiVoicing", 1 }, "MIDI Voicing",
        juce::StringArray{ "Close", "Open", "Wide" }, 1));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "midiInversion", 1 }, "MIDI Inversion",
        juce::StringArray{ "Auto", "Root", "1st", "2nd", "3rd" }, 0));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "midiTiming", 1 }, "MIDI Timing",
        juce::StringArray{ "Live", "Aligned" }, 0));

    // --- DRY VOICE ---
    add01("dry", "Dry Level", 0.7f);
    addBipolar("dryPan", "Dry Pan", 0.0f);
    addBipolar("dryFormant", "Dry Formant", 0.0f);
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "dryPitch", 1 }, "Dry Pitch", Range(-12.0f, 12.0f, 0.01f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("st")));
    add01("dryWidth", "Dry Width", 0.5f);

    // --- HARMONY (4 stemmer) ---
    const int defaultIntervalIdx[kNumHarmonyVoices] = { 3, 7, 13, 14 };
    const float defaultPans[kNumHarmonyVoices] = { -0.25f, 0.3f, -0.45f, 0.5f };
    const bool defaultEnabled[kNumHarmonyVoices] = { true, true, false, false };
    const float defaultLevels[kNumHarmonyVoices] = { 0.75f, 0.65f, 0.55f, 0.45f };
    const float defaultTone[kNumHarmonyVoices] = { 0.05f, 0.12f, 0.18f, 0.25f };
    const float defaultSaturation[kNumHarmonyVoices] = { 0.05f, 0.07f, 0.08f, 0.1f };
    // Keep the ensemble effect available, but do not make it part of the
    // default timing cost.  Users who want a pronounced "separate singers"
    // effect can still raise these controls.
    const float defaultMicroDelayMs[kNumHarmonyVoices] = { 0.0f, 3.0f, 6.0f, 9.0f };

    auto intervalNames = getIntervalNames();

    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        juce::String idx(i + 1);

        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{ "voiceEnable" + idx, 1 }, "Voice " + idx + " Enable", defaultEnabled[i]));

        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{ "voiceSolo" + idx, 1 }, "Voice " + idx + " Solo", false));

        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{ "voiceInterval" + idx, 1 }, "Voice " + idx + " Interval",
            intervalNames, defaultIntervalIdx[i]));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ "voiceLevel" + idx, 1 }, "Voice " + idx + " Level",
            Range(0.0f, 1.0f, 0.001f), defaultLevels[i]));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ "voicePan" + idx, 1 }, "Voice " + idx + " Pan",
            Range(-1.0f, 1.0f, 0.001f), defaultPans[i]));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ "voiceFormant" + idx, 1 }, "Voice " + idx + " Formant",
            Range(-1.0f, 1.0f, 0.001f), 0.0f));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ "voiceFineTune" + idx, 1 }, "Voice " + idx + " Fine Tune",
            Range(-50.0f, 50.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel("cents")));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ "voiceTone" + idx, 1 }, "Voice " + idx + " Tone",
            Range(0.0f, 1.0f, 0.001f), defaultTone[i]));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ "voiceSaturation" + idx, 1 }, "Voice " + idx + " Saturation",
            Range(0.0f, 1.0f, 0.001f), defaultSaturation[i]));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ "voiceMicroDelay" + idx, 1 }, "Voice " + idx + " Micro Delay",
            Range(0.0f, 45.0f, 0.1f), defaultMicroDelayMs[i],
            juce::AudioParameterFloatAttributes().withLabel("ms")));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ "voiceVibrato" + idx, 1 }, "Voice " + idx + " Vibrato",
            Range(0.0f, 1.0f, 0.001f), 0.0f));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ "voiceVibratoRate" + idx, 1 }, "Voice " + idx + " Vibrato Rate",
            Range(0.0f, 1.0f, 0.001f), 0.45f));
    }

    // --- CHARACTER / HUMANIZE ---
    add01("humanize", "Humanize", 0.3f);
    add01("character", "Character", 0.0f);
    add01("spread", "Spread", 0.5f);

    // --- AMBIENCE ---
    add01("ambience", "Ambience", 0.2f);

    // --- MIX ---
    add01("harmony", "Harmony", 1.0f);
    add01("globalSaturation", "Global Saturation", 0.0f);
    // Dedicated final trim. It is neutral at 0 dB and runs after colour,
    // before the safety limiter, so it cannot change the proven default tone.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "outputGain", 1 }, "Output Gain",
        Range(-18.0f, 12.0f, 0.01f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    // Append, never repurpose the ignored legacy "harmony" parameter. Old
    // automation must not unexpectedly attenuate existing songs. AU version
    // hint 2 keeps this new control after all original version-1 parameters.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "harmonyMix", 2 }, "Harmony Mix",
        Range(0.0f, 1.0f, 0.001f), 1.0f));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "engineQuality", 2 }, "Pitch Engine",
        juce::StringArray{ "Original", "Refined" }, 1));

    // Do not append choices to the old Manual/MIDI parameter: old normalised
    // MIDI automation (1.0) must still mean MIDI in an existing song.
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "inputProfile", 3 }, "Source",
        juce::StringArray{ "Vocal", "Instruments" }, 0));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "autoHarmony", 3 }, "Auto Harmony", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "autoVoicing", 3 }, "Auto Voicing",
        juce::StringArray{ "Close", "Open", "Air" }, 1));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "autoMotion", 3 }, "Auto Movement",
        juce::StringArray{ "Calm", "Flow", "Responsive" }, 1));

    // Appended sound revision: old sessions migrate to Classic explicitly.
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "qualityRevision", 4 }, "Sound Version",
        juce::StringArray{ "Classic", "Enhanced" }, 1));

    return { params.begin(), params.end() };
}

void MirrorAudioProcessor::prepareToPlay(double sampleRate, int)
{
    if (!std::isfinite(sampleRate) || sampleRate <= 1.0)
        sampleRate = 44100.0;
    currentSampleRate = sampleRate;
    enhancedQuality = parameterValues.qualityRevision->load(std::memory_order_relaxed) > 0.5f;

    voiceBuffer.prepare(sampleRate, 1.0f);
    voiceBuffer.setEnhancedResampling(enhancedQuality);
    pitchDetector.prepare(sampleRate);
    pitchDetector.setEnhancedTracking(enhancedQuality);
    pitchCorrector.prepare(sampleRate);
    autoPitchCorrector.prepare(sampleRate);
    autoSourcePitch.prepare(sampleRate);
    autoPlanner.reset();
    autoFrequencies.fill(440.0f);
    autoRevisionSamples = 0;
    lastAutoEnabled = false;
    instrumentBaseMidi = 69;
    instrumentBaseFrequency = 440.0f;

    dryVoice.prepare(sampleRate, 0.0f);
    reportedLatencySamples = dryVoice.getLatencySamples();
    dryAlignmentL.prepare(reportedLatencySamples + 8);
    dryAlignmentR.prepare(reportedLatencySamples + 8);
    bypassAlignmentL.prepare(reportedLatencySamples + 8);
    bypassAlignmentR.prepare(reportedLatencySamples + 8);
    dryAlignmentL.setDelaySamples(reportedLatencySamples);
    dryAlignmentR.setDelaySamples(reportedLatencySamples);
    bypassAlignmentL.setDelaySamples(reportedLatencySamples);
    bypassAlignmentR.setDelaySamples(reportedLatencySamples);
    setLatencySamples(reportedLatencySamples);

    dryFormantProcL.prepare(sampleRate);
    dryFormantProcR.prepare(sampleRate);

    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        // Spread pitch-mark renewal across each synthesis hop.  Five readers
        // searching on one sample created a periodic CPU crest; the offset is
        // phase-neutral inside each voice and makes callback cost more even.
        harmonyVoices[(size_t) i].prepare(sampleRate,
            (float) (i + 1) / (float) (kNumHarmonyVoices + 1));
        autoVoiceTransitions[(size_t) i].prepare(sampleRate,
            (float) (i + 1) / (float) (kNumHarmonyVoices + 1));
        harmonyFormant[(size_t) i].prepare(sampleRate);
        harmonyFilters[(size_t) i].prepare(sampleRate);
        harmonySaturators[(size_t) i].prepare(sampleRate);
        harmonyHumanize[(size_t) i].prepare(sampleRate, 1000 + i * 137);
        harmonyMicroDelay[(size_t) i].prepare(sampleRate);
        enhancedMicroDelay[(size_t) i].prepare(sampleRate);
        voiceRatioSmoothed[(size_t) i] = 1.0f;
        voiceVibratoPhase[(size_t) i] = (float) i * 0.91f;
        voiceLastMidi[(size_t) i] = 69.0f + (float) i * 3.0f;
    }

    harmonyGlueL.prepare(sampleRate);
    harmonyGlueR.prepare(sampleRate);
    globalSaturatorL.prepare(sampleRate);
    globalSaturatorR.prepare(sampleRate);
    outputLimiter.prepare(sampleRate);

    ambienceApL1.prepare((int) (sampleRate * 0.009), 0.55f);
    ambienceApL2.prepare((int) (sampleRate * 0.015), 0.45f);
    ambienceApR1.prepare((int) (sampleRate * 0.011), 0.55f);
    ambienceApR2.prepare((int) (sampleRate * 0.017), 0.45f);
    enhancedApL1.prepare((int) (sampleRate * 0.009), 0.55f);
    enhancedApL2.prepare((int) (sampleRate * 0.015), 0.45f);
    enhancedApR1.prepare((int) (sampleRate * 0.011), 0.55f);
    enhancedApR2.prepare((int) (sampleRate * 0.017), 0.45f);

    numHeldNotes = 0;
    midiNoteState.reset();
    midiAssignedNotes.fill(69);
    midiAssignedVelocities.fill(0.0f);
    midiAssignedFrequencies.fill(440.0f);
    midiPendingNotes.fill(69);
    midiPendingVelocities.fill(0.0f);
    midiPendingFrequencies.fill(440.0f);
    midiPendingTargets.fill(false);
    midiRetargetGains.fill(1.0f);
    midiVoiceHasTargets.fill(false);
    midiAssignmentsDirty = true;
    midiVoiceParticipates.fill(false);
    lastMidiVoicing = lastMidiInversion = -1;
    lastProcessingMode = -1;
    lastMidiTimingMode = -1;
    queuedMidiEventCount = 0;
    hasHostTransportPosition = false;
    hasHostPpqPosition = false;
    lastHostWasPlaying = false;
    lastHostSamplePosition = 0;
    lastHostPpqPosition = 0.0;
    lastHostBlockSize = 0;
    lastHandledPitchRevision = pitchDetector.getRevision();
    harmonyVoicing = 0.0f;
    inputEnvelope = 0.0f;
    voicingAttackCoeff = 1.0f - std::exp(-1.0f / (float) (sampleRate * 0.012));
    voicingReleaseCoeff = 1.0f - std::exp(-1.0f / (float) (sampleRate * 0.065));
    voicingUnvoicedReleaseCoeff = 1.0f - std::exp(-1.0f / (float) (sampleRate * 0.022));
    instrumentVoicingAttackCoeff = 1.0f - std::exp(-1.0f / (float) (sampleRate * 0.006));
    instrumentVoicingReleaseCoeff = 1.0f - std::exp(-1.0f / (float) (sampleRate * 0.090));
    // Express the lead envelope in time rather than samples.  The previous
    // fixed coefficients made the gate noticeably more aggressive at 96 kHz
    // than at 44.1/48 kHz.
    inputEnvelopeAttackCoeff = 1.0f - std::exp(-1.0f / (float) (sampleRate * 0.0003));
    inputEnvelopeReleaseCoeff = 1.0f - std::exp(-1.0f / (float) (sampleRate * 0.015));
    // Fast enough for a played MIDI chord, slow enough to remove hard grain
    // cuts on note-off and when a voice is disabled.
    voiceGateAttackCoeff = 1.0f - std::exp(-1.0f / (float) (sampleRate * 0.015));
    voiceGateReleaseCoeff = 1.0f - std::exp(-1.0f / (float) (sampleRate * 0.030));
    // Exact linear ramp lengths: unlike an exponential time constant, these
    // reach zero/one in the named time and do not turn a 7 ms fade into a
    // hidden 40+ ms MIDI delay.
    midiRetargetFadeOutStep = 1.0f / (float) juce::jmax(1.0, sampleRate * 0.006);
    midiRetargetFadeInStep = 1.0f / (float) juce::jmax(1.0, sampleRate * 0.012);
    velocitySmoothingCoeff = 1.0f - std::exp(-1.0f / (float) (sampleRate * 0.008));
    velocityGains.fill(1.0f);
    voiceRenderGains.fill(0.0f);
    voiceDspWasRunning.fill(false);
    voiceFilterNotes.fill(std::numeric_limits<int>::min());
    silentInputSamples = 0;
    silenceSleepSamples = juce::jmax(1, (int) std::lround(sampleRate * 0.250));
    formantControlPhase = 0;

    dryLevelSmoothed.reset(sampleRate, 0.03);
    harmonyLevelSmoothed.reset(sampleRate, 0.03);
    engineRefinementSmoothed.reset(sampleRate, 0.02);
    engineRefinementSmoothed.setCurrentAndTargetValue(parameterValues.engineQuality->load(std::memory_order_relaxed));
    qualityBlendSmoothed.reset(sampleRate, 0.025);
    qualityBlendSmoothed.setCurrentAndTargetValue(enhancedQuality ? 1.0f : 0.0f);
    inputProfileSmoothed.reset(sampleRate, 0.04);
    inputProfileSmoothed.setCurrentAndTargetValue(parameterValues.inputProfile->load(std::memory_order_relaxed));
    dryWidthSmoothed.reset(sampleRate, 0.05);
    outputGainSmoothed.reset(sampleRate, 0.04);
    dryPanGainLSmoothed.reset(sampleRate, 0.015);
    dryPanGainRSmoothed.reset(sampleRate, 0.015);
    dryPitchSemitonesSmoothed.reset(sampleRate, 0.020);
    midiVelocitySmoothed.reset(sampleRate, 0.015);
    dryPitchBlendSmoothed.reset(sampleRate, 0.025);
    hostBypassMixSmoothed.reset(sampleRate, 0.006);
    dryFormantSmoothed.reset(sampleRate, 0.025);
    ambienceSmoothed.reset(sampleRate, 0.050);
    globalSaturationSmoothed.reset(sampleRate, 0.025);
    for (auto& s : voiceLevelSmoothed) s.reset(sampleRate, 0.03);
    for (auto& s : voicePanSmoothed) s.reset(sampleRate, 0.05);
    for (auto& s : voiceSaturationSmoothed) s.reset(sampleRate, 0.025);
    for (auto& s : voiceMicroDelaySmoothed) s.reset(sampleRate, 0.025);
    for (auto& s : voiceVibratoSmoothed) s.reset(sampleRate, 0.020);
    for (auto& s : voiceVibratoRateSmoothed) s.reset(sampleRate, 0.020);
    for (auto& s : voiceFormantSmoothed)
    {
        s.reset(sampleRate, 0.006);
        s.setCurrentAndTargetValue(0.0f);
    }

    dryLevelSmoothed.setCurrentAndTargetValue(parameterValues.dry->load(std::memory_order_relaxed));
    // Harmony/Mix is a locked unity stage in the current product direction;
    // keep its smoother initialised to the same value used in processBlock so
    // an old saved lower mix cannot create a startup level jump.
    harmonyLevelSmoothed.setCurrentAndTargetValue(parameterValues.harmonyMix->load(std::memory_order_relaxed));
    dryWidthSmoothed.setCurrentAndTargetValue(parameterValues.dryWidth->load(std::memory_order_relaxed));
    outputGainSmoothed.setCurrentAndTargetValue(parameterValues.outputGain->load(std::memory_order_relaxed));
    const float initialDryPan = juce::jlimit(-1.0f, 1.0f,
        parameterValues.dryPan->load(std::memory_order_relaxed));
    const float initialDryPanPosition = (initialDryPan * 0.5f + 0.5f)
        * juce::MathConstants<float>::halfPi;
    dryPanGainLSmoothed.setCurrentAndTargetValue(std::cos(initialDryPanPosition) * 1.4142f);
    dryPanGainRSmoothed.setCurrentAndTargetValue(std::sin(initialDryPanPosition) * 1.4142f);
    const float initialDryPitchSemitones = parameterValues.dryPitch->load(std::memory_order_relaxed);
    dryPitchSemitonesSmoothed.setCurrentAndTargetValue(initialDryPitchSemitones);
    dryPitchBlendSmoothed.setCurrentAndTargetValue(
        std::abs(initialDryPitchSemitones) >= 0.005f ? 1.0f : 0.0f);
    midiVelocitySmoothed.setCurrentAndTargetValue(
        parameterValues.midiVelocity->load(std::memory_order_relaxed));
    hostBypassMixSmoothed.setCurrentAndTargetValue(0.0f);
    dryFormantSmoothed.setCurrentAndTargetValue(parameterValues.dryFormant->load(std::memory_order_relaxed));
    ambienceSmoothed.setCurrentAndTargetValue(parameterValues.ambience->load(std::memory_order_relaxed));
    globalSaturationSmoothed.setCurrentAndTargetValue(parameterValues.globalSaturation->load(std::memory_order_relaxed));
    const float initialCharacter = parameterValues.character->load(std::memory_order_relaxed);
    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        const float initialSaturation = juce::jlimit(0.0f, 1.0f,
            parameterValues.voiceSaturation[(size_t) i]->load(std::memory_order_relaxed)
                + initialCharacter * 0.12f);
        voiceSaturationSmoothed[(size_t) i].setCurrentAndTargetValue(initialSaturation);
        voiceMicroDelaySmoothed[(size_t) i].setCurrentAndTargetValue(
            parameterValues.voiceMicroDelay[(size_t) i]->load(std::memory_order_relaxed));
        voiceVibratoSmoothed[(size_t) i].setCurrentAndTargetValue(
            parameterValues.voiceVibrato[(size_t) i]->load(std::memory_order_relaxed));
        voiceVibratoRateSmoothed[(size_t) i].setCurrentAndTargetValue(
            parameterValues.voiceVibratoRate[(size_t) i]->load(std::memory_order_relaxed));
    }
}

void MirrorAudioProcessor::releaseResources()
{
    resetProcessingState(true);
}

void MirrorAudioProcessor::reset()
{
    resetProcessingState(true);
    hasHostTransportPosition = false;
    hasHostPpqPosition = false;
    lastHostWasPlaying = false;
}

bool MirrorAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    if (input != juce::AudioChannelSet::mono() && input != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MirrorAudioProcessor::removeHeldNote(int note)
{
    for (int i = 0; i < numHeldNotes; ++i)
    {
        if (heldNotes[(size_t) i] == note)
        {
            for (int j = i; j < numHeldNotes - 1; ++j)
            {
                heldNotes[(size_t) j] = heldNotes[(size_t) (j + 1)];
                heldNoteVelocities[(size_t) j] = heldNoteVelocities[(size_t) (j + 1)];
            }
            --numHeldNotes;
            return;
        }
    }
}

void MirrorAudioProcessor::rebuildMidiAssignments(
    int midiVoicing, int midiInversion,
    const std::array<bool, kNumHarmonyVoices>& participatingVoices)
{
    midiAssignmentsDirty = false;
    lastMidiVoicing = midiVoicing;
    lastMidiInversion = midiInversion;

    // Muted voices must not reserve a pitch in the chord.  Keeping this list
    // compact is the key difference from the old four-voice-only allocator:
    // with two audible voices and a C/E MIDI chord, the result is C + E, not
    // C + C while E is silently assigned to a disabled slot.
    std::array<int, kNumHarmonyVoices> activeVoices {};
    int activeCount = 0;
    for (int v = 0; v < kNumHarmonyVoices; ++v)
        if (participatingVoices[(size_t) v])
            activeVoices[(size_t) activeCount++] = v;

    if (numHeldNotes == 0 || activeCount == 0)
        return;

    const int maxAutoInversion = juce::jmax(0, numHeldNotes - 1);
    const int maxExplicitInversion = juce::jmin(3, maxAutoInversion);
    const int firstInversion = midiInversion == 0
        ? 0
        : juce::jlimit(0, maxExplicitInversion, midiInversion - 1);
    const int lastInversion = midiInversion == 0 ? maxAutoInversion : firstInversion;

    std::array<int, kNumHarmonyVoices> bestPaletteIndices {};
    std::array<int, kMaxHeldNotes> bestPaletteNotes {};
    std::array<float, kMaxHeldNotes> bestPaletteVelocities {};
    float bestCost = std::numeric_limits<float>::max();
    bool foundAssignment = false;

    // Auto genuinely evaluates every available inversion and chooses the one
    // with the smallest total movement.  Root/1st/2nd/3rd evaluate only the
    // requested inversion, so those menu choices are deterministic.
    for (int inversion = firstInversion; inversion <= lastInversion; ++inversion)
    {
        std::array<int, kMaxHeldNotes> chordNotes {};
        std::array<float, kMaxHeldNotes> chordVelocities {};
        for (int j = 0; j < numHeldNotes; ++j)
        {
            chordNotes[(size_t) j] = heldNotes[(size_t) j];
            chordVelocities[(size_t) j] = heldNoteVelocities[(size_t) j];
        }

        for (int r = 0; r < inversion; ++r)
        {
            const int movedNote = chordNotes[0] + 12;
            const float movedVelocity = chordVelocities[0];
            for (int j = 0; j < numHeldNotes - 1; ++j)
            {
                chordNotes[(size_t) j] = chordNotes[(size_t) (j + 1)];
                chordVelocities[(size_t) j] = chordVelocities[(size_t) (j + 1)];
            }
            chordNotes[(size_t) (numHeldNotes - 1)] = movedNote;
            chordVelocities[(size_t) (numHeldNotes - 1)] = movedVelocity;
        }

        // Voicing must reshape the chord the player actually supplied, not
        // only extra duplicated tones.  That made Open/Wide sound identical
        // whenever four notes drove four voices.  Open uses a musical drop-2
        // layout; Wide separates the lower and upper halves by an octave.
        if (midiVoicing == 1) // Open
        {
            if (numHeldNotes >= 3)
                chordNotes[(size_t) (numHeldNotes - 2)] -= 12;
            else if (numHeldNotes == 2)
                chordNotes[1] += 12;
        }
        else if (midiVoicing == 2) // Wide
        {
            const int upperHalf = (numHeldNotes + 1) / 2;
            for (int j = 0; j < numHeldNotes; ++j)
                chordNotes[(size_t) j] += j < upperHalf ? -12 : 12;
        }

        for (int j = 0; j < numHeldNotes; ++j)
            chordNotes[(size_t) j] = juce::jlimit(24, 108, chordNotes[(size_t) j]);

        // Restore vertical order after register transformations while keeping
        // every note's velocity attached to it.
        for (int j = 1; j < numHeldNotes; ++j)
        {
            const int note = chordNotes[(size_t) j];
            const float velocity = chordVelocities[(size_t) j];
            int destination = j;
            while (destination > 0 && chordNotes[(size_t) (destination - 1)] > note)
            {
                chordNotes[(size_t) destination] = chordNotes[(size_t) (destination - 1)];
                chordVelocities[(size_t) destination] = chordVelocities[(size_t) (destination - 1)];
                --destination;
            }
            chordNotes[(size_t) destination] = note;
            chordVelocities[(size_t) destination] = velocity;
        }

        // Extra voices repeat chord tones above the chosen Open/Wide layout.
        const int paletteCount = juce::jlimit(activeCount, kMaxHeldNotes,
                                               juce::jmax(numHeldNotes, activeCount));
        std::array<int, kMaxHeldNotes> paletteNotes {};
        std::array<float, kMaxHeldNotes> paletteVelocities {};
        for (int p = 0; p < paletteCount; ++p)
        {
            if (p < numHeldNotes)
            {
                paletteNotes[(size_t) p] = chordNotes[(size_t) p];
                paletteVelocities[(size_t) p] = chordVelocities[(size_t) p];
                continue;
            }

            const int repeated = p - numHeldNotes;
            const int chordIndex = repeated % numHeldNotes;
            int octave = 1 + repeated / numHeldNotes;
            if (midiVoicing == 1) // Open
                octave += chordIndex == numHeldNotes - 1 ? 1 : 0;
            else if (midiVoicing == 2) // Wide
                octave += 1 + (chordIndex > 0 ? 1 : 0);

            paletteNotes[(size_t) p] = juce::jlimit(24, 108,
                chordNotes[(size_t) chordIndex] + 12 * octave);
            paletteVelocities[(size_t) p] = chordVelocities[(size_t) chordIndex];
        }

        std::array<int, kNumHarmonyVoices> chosen {};
        std::array<bool, kMaxHeldNotes> used {};

        const auto search = [&](auto&& self, int depth, float accumulatedCost) -> void
        {
            if (depth == activeCount)
            {
                // Break exact Auto ties toward root position without making
                // "Auto" secretly behave as Root for non-tied chords.
                const float totalCost = accumulatedCost
                    + (midiInversion == 0 ? 0.025f * (float) inversion : 0.0f);
                if (totalCost < bestCost)
                {
                    bestCost = totalCost;
                    foundAssignment = true;
                    bestPaletteIndices = chosen;
                    bestPaletteNotes = paletteNotes;
                    bestPaletteVelocities = paletteVelocities;
                }
                return;
            }

            const int voice = activeVoices[(size_t) depth];
            for (int p = 0; p < paletteCount; ++p)
            {
                if (used[(size_t) p])
                    continue;

                const int note = paletteNotes[(size_t) p];
                const float movementCost = midiVoiceHasTargets[(size_t) voice]
                    ? std::abs((float) note - voiceLastMidi[(size_t) voice])
                    // On a first chord, retain the MIDI player's vertical
                    // order. Auto then breaks the deliberate tie toward Root.
                    : std::abs((float) note - (float) paletteNotes[(size_t) depth]);
                float cost = accumulatedCost + movementCost;

                if (depth > 0)
                {
                    const int previousVoice = activeVoices[(size_t) (depth - 1)];
                    const int previousNote = paletteNotes[(size_t) chosen[(size_t) (depth - 1)]];
                    // Preserve the existing vertical order when the two
                    // voices were already ordered. Crossing remains possible
                    // when it prevents a much larger musical leap.
                    const bool previouslyAscending = !midiVoiceHasTargets[(size_t) previousVoice]
                        || !midiVoiceHasTargets[(size_t) voice]
                        || voiceLastMidi[(size_t) previousVoice]
                            <= voiceLastMidi[(size_t) voice] + 0.25f;
                    if (previouslyAscending && note < previousNote)
                        cost += 7.0f;
                    else if (!previouslyAscending && note > previousNote)
                        cost += 7.0f;
                }

                if (cost >= bestCost)
                    continue;

                used[(size_t) p] = true;
                chosen[(size_t) depth] = p;
                self(self, depth + 1, cost);
                used[(size_t) p] = false;
            }
        };

        search(search, 0, 0.0f);

        if (midiInversion != 0 && foundAssignment)
            break;
    }

    if (!foundAssignment)
        return;

    for (int d = 0; d < activeCount; ++d)
    {
        const int voice = activeVoices[(size_t) d];
        const int paletteIndex = bestPaletteIndices[(size_t) d];
        requestMidiAssignment(voice, bestPaletteNotes[(size_t) paletteIndex],
                              bestPaletteVelocities[(size_t) paletteIndex]);
    }
}

void MirrorAudioProcessor::requestMidiAssignment(int voice, int note, float velocity)
{
    const size_t index = (size_t) juce::jlimit(0, kNumHarmonyVoices - 1, voice);
    note = juce::jlimit(0, 127, note);
    velocity = juce::jlimit(0.0f, 1.0f, velocity);

    if (enhancedQuality)
    {
        // The dual reader owns the audible transition, rather than fading
        // back in underneath a still-travelling whole-ratio glide.
        midiAssignedNotes[index] = note;
        midiAssignedVelocities[index] = velocity;
        midiAssignedFrequencies[index] = PitchCorrector::midiToFreq(note);
        voiceLastMidi[index] = (float) note;
        midiVoiceHasTargets[index] = true;
        midiPendingTargets[index] = false;
        return;
    }

    if (!midiVoiceHasTargets[index])
    {
        midiAssignedNotes[index] = note;
        midiAssignedVelocities[index] = velocity;
        midiAssignedFrequencies[index] = PitchCorrector::midiToFreq(note);
        voiceLastMidi[index] = (float) note;
        midiVoiceHasTargets[index] = true;
        midiPendingTargets[index] = false;
        midiRetargetGains[index] = 1.0f;
        return;
    }

    if (!midiPendingTargets[index] && midiAssignedNotes[index] == note)
    {
        midiAssignedVelocities[index] = velocity;
        return;
    }

    if (midiPendingTargets[index] && midiPendingNotes[index] == note)
    {
        midiPendingVelocities[index] = velocity;
        return;
    }

    // Retarget only after a short fade to zero.  A direct change moves an
    // active granular reader discontinuously and is heard as a synthetic
    // click/zipper when MIDI chords change or individual notes are released.
    midiPendingNotes[index] = note;
    midiPendingVelocities[index] = velocity;
    midiPendingFrequencies[index] = PitchCorrector::midiToFreq(note);
    midiPendingTargets[index] = true;
}

void MirrorAudioProcessor::handleMidiMessage(const juce::MidiMessage& message)
{
    QueuedMidiEvent event;
    if (decodeMidiMessage(message, event)) handleQueuedMidiEvent(event);
}

bool MirrorAudioProcessor::decodeMidiMessage(const juce::MidiMessage& message, QueuedMidiEvent& event)
{
    event.channel = message.getChannel();
    if (event.channel < 1 || event.channel > 16) return false;
    if (message.isNoteOn())
    {
        event.kind = QueuedMidiKind::noteOn;
        event.data = message.getNoteNumber();
        event.value = message.getFloatVelocity();
    }
    else if (message.isNoteOff())
    {
        event.kind = QueuedMidiKind::noteOff;
        event.data = message.getNoteNumber();
    }
    else if (message.isController() && message.getControllerNumber() == 64)
    {
        event.kind = QueuedMidiKind::sustain;
        event.data = message.getControllerValue() >= 64 ? 1 : 0;
    }
    else if (message.isAllSoundOff())
        event.kind = QueuedMidiKind::allSoundOff;
    else if (message.isAllNotesOff())
        event.kind = QueuedMidiKind::allNotesOff;
    else if (message.isController() && message.getControllerNumber() == 121)
        event.kind = QueuedMidiKind::resetControllers;
    else
        return false;
    return true;
}

void MirrorAudioProcessor::enqueueMidiMessage(const juce::MidiMessage& message, int sampleOffset)
{
    QueuedMidiEvent event;
    event.sampleOffset = juce::jmax(0, sampleOffset);

    if (!decodeMidiMessage(message, event)) return;

    // Leave capacity for note releases under a pathological MIDI burst. A
    // dropped Note On is inaudible; a dropped Note Off can leave a harmony
    // stuck indefinitely. Channel-mode releases use the same reserve.
    constexpr int releaseReserve = 32;
    const bool safetyRelease = event.kind == QueuedMidiKind::noteOff
        || event.kind == QueuedMidiKind::allNotesOff
        || event.kind == QueuedMidiKind::allSoundOff
        || event.kind == QueuedMidiKind::resetControllers
        || (event.kind == QueuedMidiKind::sustain && event.data == 0);
    if (!safetyRelease
        && queuedMidiEventCount >= kMaxQueuedMidiEvents - releaseReserve)
        return;

    if (queuedMidiEventCount >= kMaxQueuedMidiEvents)
    {
        // Prefer evicting an event that can only start/extend sound. Keep all
        // existing release events intact. In normal use the reserved slots
        // mean this branch is never reached.
        int victim = -1;
        for (int i = queuedMidiEventCount - 1; i >= 0; --i)
        {
            const auto& queued = queuedMidiEvents[(size_t) i];
            if (queued.kind == QueuedMidiKind::noteOn
                || (queued.kind == QueuedMidiKind::sustain && queued.data != 0))
            {
                victim = i;
                break;
            }
        }
        if (victim < 0)
        {
            // Fail closed on overload. Never lose a release while keeping its
            // voice alive. Normal output envelopes still fade gracefully.
            queuedMidiEventCount = 0;
            midiNoteState.reset();
            numHeldNotes = 0;
            midiPendingTargets.fill(false);
            midiAssignmentsDirty = true;
            return;
        }
        for (int i = victim + 1; i < queuedMidiEventCount; ++i)
            queuedMidiEvents[(size_t) (i - 1)] = queuedMidiEvents[(size_t) i];
        --queuedMidiEventCount;
    }

    int insertion = queuedMidiEventCount;
    while (insertion > 0
           && queuedMidiEvents[(size_t) (insertion - 1)].sampleOffset > event.sampleOffset)
    {
        queuedMidiEvents[(size_t) insertion] = queuedMidiEvents[(size_t) (insertion - 1)];
        --insertion;
    }
    queuedMidiEvents[(size_t) insertion] = event;
    ++queuedMidiEventCount;
}

void MirrorAudioProcessor::handleQueuedMidiEvent(const QueuedMidiEvent& event)
{
    switch (event.kind)
    {
        case QueuedMidiKind::noteOn:
            midiNoteState.noteOn(event.channel, event.data, event.value); break;
        case QueuedMidiKind::noteOff:
            midiNoteState.noteOff(event.channel, event.data); break;
        case QueuedMidiKind::sustain:
            midiNoteState.sustain(event.channel, event.data != 0); break;
        case QueuedMidiKind::allNotesOff:
            midiNoteState.allNotesOff(event.channel); break;
        case QueuedMidiKind::allSoundOff:
            midiNoteState.allSoundOff(event.channel); break;
        case QueuedMidiKind::resetControllers:
            midiNoteState.sustain(event.channel, false); break;
    }
    numHeldNotes = midiNoteState.collect(heldNotes, heldNoteVelocities);
    midiAssignmentsDirty = true;
    if (numHeldNotes == 0) midiPendingTargets.fill(false);
}

void MirrorAudioProcessor::dispatchQueuedMidiEvents(int sampleOffset)
{
    int dueCount = 0;
    while (dueCount < queuedMidiEventCount
           && queuedMidiEvents[(size_t) dueCount].sampleOffset <= sampleOffset)
    {
        handleQueuedMidiEvent(queuedMidiEvents[(size_t) dueCount]);
        ++dueCount;
    }

    if (dueCount == 0)
        return;

    for (int i = dueCount; i < queuedMidiEventCount; ++i)
        queuedMidiEvents[(size_t) (i - dueCount)] = queuedMidiEvents[(size_t) i];
    queuedMidiEventCount -= dueCount;
}

void MirrorAudioProcessor::advanceQueuedMidiEvents(int blockSize)
{
    for (int i = 0; i < queuedMidiEventCount; ++i)
        queuedMidiEvents[(size_t) i].sampleOffset -= blockSize;
}

bool MirrorAudioProcessor::detectTransportDiscontinuity(int blockSize)
{
    auto* playHead = getPlayHead();
    if (playHead == nullptr)
    {
        hasHostTransportPosition = false;
        lastHostBlockSize = blockSize;
        return false;
    }

    const auto position = playHead->getPosition();
    if (!position.hasValue())
    {
        hasHostTransportPosition = false;
        lastHostBlockSize = blockSize;
        return false;
    }

    const auto timeInSamples = position->getTimeInSamples();
    if (!timeInSamples.hasValue())
    {
        hasHostTransportPosition = false;
        lastHostBlockSize = blockSize;
        return false;
    }

    const bool isPlaying = position->getIsPlaying();
    const auto ppqPosition = position->getPpqPosition();
    bool discontinuity = false;
    if (hasHostTransportPosition)
    {
        const std::int64_t expected = lastHostSamplePosition + (std::int64_t) lastHostBlockSize;
        const std::int64_t deviation = *timeInSamples - expected;
        bool seamlessLoopWrap = false;
        if (position->getIsLooping() && deviation < -1 && hasHostPpqPosition
            && ppqPosition.hasValue())
        {
            if (const auto loop = position->getLoopPoints())
            {
                const auto bpmValue = position->getBpm();
                const double bpm = bpmValue.hasValue() ? *bpmValue : 120.0;
                const double blockPpq = (double) juce::jmax(1, lastHostBlockSize)
                    / juce::jmax(1.0, currentSampleRate) * juce::jmax(1.0, bpm) / 60.0;
                const double tolerance = juce::jmax(0.02, blockPpq * 4.0);
                const bool wasNearLoopEnd = lastHostPpqPosition >= loop->ppqEnd - tolerance
                    && lastHostPpqPosition <= loop->ppqEnd + tolerance;
                const bool isNearLoopStart = *ppqPosition >= loop->ppqStart - tolerance
                    && *ppqPosition <= loop->ppqStart + tolerance;
                seamlessLoopWrap = wasNearLoopEnd && isNearLoopStart;
            }
        }
        const bool nonSequential = deviation < -1 || deviation > 1;
        const bool positionUnchanged = *timeInSamples == lastHostSamplePosition;
        const bool jumpedWhilePlaying = isPlaying && lastHostWasPlaying
            && nonSequential && !seamlessLoopWrap;
        // Do not reset merely because Play was pressed: hosts commonly render
        // a PDC pre-roll before that flag changes, and clearing it would erase
        // the opening consonant. A real relocated playhead is still reset,
        // including a seek made while stopped. Repeated stopped callbacks at
        // one stationary sample position are intentionally ignored.
        const bool relocatedAcrossStart = isPlaying && !lastHostWasPlaying
            && nonSequential && !positionUnchanged;
        const bool relocatedWhileStopped = !isPlaying && !lastHostWasPlaying
            && nonSequential && !positionUnchanged;
        discontinuity = jumpedWhilePlaying || relocatedAcrossStart || relocatedWhileStopped;
    }

    hasHostTransportPosition = true;
    lastHostWasPlaying = isPlaying;
    lastHostSamplePosition = *timeInSamples;
    hasHostPpqPosition = ppqPosition.hasValue();
    if (ppqPosition.hasValue())
        lastHostPpqPosition = *ppqPosition;
    lastHostBlockSize = blockSize;
    return discontinuity;
}

void MirrorAudioProcessor::resetProcessingState(bool clearMidiState)
{
    voiceBuffer.reset();
    pitchDetector.reset();
    pitchCorrector.prepare(currentSampleRate);
    autoPitchCorrector.prepare(currentSampleRate);
    autoSourcePitch.reset();
    autoPlanner.reset();
    autoRevisionSamples = 0;
    instrumentBaseMidi = 69;
    instrumentBaseFrequency = 440.0f;
    dryVoice.reset();
    dryAlignmentL.reset();
    dryAlignmentR.reset();
    bypassAlignmentL.reset();
    bypassAlignmentR.reset();
    dryFormantProcL.reset();
    dryFormantProcR.reset();

    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        const size_t voice = (size_t) i;
        harmonyVoices[voice].reset();
        autoVoiceTransitions[voice].reset();
        harmonyFormant[voice].reset();
        harmonyFilters[voice].reset();
        harmonySaturators[voice].reset();
        harmonyHumanize[voice].reset();
        harmonyMicroDelay[voice].reset();
        enhancedMicroDelay[voice].reset();
        voiceRatioSmoothed[voice] = 1.0f;
        voiceVibratoPhase[voice] = (float) i * 0.91f;
        voiceRenderGains[voice] = 0.0f;
        voiceDspWasRunning[voice] = false;
        midiPendingTargets[voice] = false;
        midiRetargetGains[voice] = 1.0f;
    }

    harmonyGlueL.reset();
    harmonyGlueR.reset();
    globalSaturatorL.reset();
    globalSaturatorR.reset();
    ambienceApL1.reset();
    ambienceApL2.reset();
    ambienceApR1.reset();
    ambienceApR2.reset();
    enhancedApL1.reset();
    enhancedApL2.reset();
    enhancedApR1.reset();
    enhancedApR2.reset();
    velocityGains.fill(1.0f);
    outputLimiter.reset();

    frozenLeadRatio = 1.0f;
    harmonyVoicing = 0.0f;
    inputEnvelope = 0.0f;
    lastStableBaseMidi = 69;
    silentInputSamples = 0;
    voiceFilterNotes.fill(std::numeric_limits<int>::min());
    formantControlPhase = 0;
    currentSleepingVoiceCount.store(0, std::memory_order_relaxed);
    currentLimiterReductionDb.store(0.0f, std::memory_order_relaxed);
    lastHandledPitchRevision = pitchDetector.getRevision();
    queuedMidiEventCount = 0;
    currentDetectedFreq.store(0.0f, std::memory_order_relaxed);
    currentConfidence.store(0.0f, std::memory_order_relaxed);
    currentHeldNoteCount.store(0, std::memory_order_relaxed);
    for (auto& level : currentVoiceVisualLevels)
        level.store(0.0f, std::memory_order_relaxed);
    for (auto& note : currentHarmonyNotes)
        note.store(-1, std::memory_order_relaxed);
    currentAutoChordDegree.store(-1, std::memory_order_relaxed);

    if (clearMidiState)
    {
        numHeldNotes = 0;
        midiNoteState.reset();
        midiVoiceHasTargets.fill(false);
        midiAssignmentsDirty = true;
        lastMidiVoicing = lastMidiInversion = -1;
    }
}

void MirrorAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& midiMessages)
{
    processAudioBlock(buffer, midiMessages, false);
}

void MirrorAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer,
                                                juce::MidiBuffer& midiMessages)
{
    processAudioBlock(buffer, midiMessages, true);
}

void MirrorAudioProcessor::processAudioBlock(juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer& midiMessages,
                                             bool hostBypassed)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int inputChannels = getTotalNumInputChannels();
    if (numSamples <= 0 || inputChannels < 1 || buffer.getNumChannels() < 2)
        return;

    hostBypassMixSmoothed.setTargetValue(hostBypassed ? 1.0f : 0.0f);

    if (detectTransportDiscontinuity(numSamples))
        // A genuine seek/restart is also a MIDI panic; otherwise a timeline
        // chord whose note-off was skipped by the host can remain stuck. True
        // loop wraps are identified above and retain continuous state.
        resetProcessingState(true);

    const int rootNote = (int) parameterValues.rootNote->load(std::memory_order_relaxed);
    const bool nextQuality = parameterValues.qualityRevision->load(std::memory_order_relaxed) > 0.5f;
    if (enhancedQuality != nextQuality)
    {
        enhancedQuality = nextQuality;
        midiAssignmentsDirty = true;
        if (enhancedQuality) midiPendingTargets.fill(false);
    }
    qualityBlendSmoothed.setTargetValue(enhancedQuality ? 1.0f : 0.0f);
    voiceBuffer.setEnhancedResampling(enhancedQuality);
    const int scaleType = (int) parameterValues.scaleType->load(std::memory_order_relaxed);
    pitchDetector.setEnhancedTracking(enhancedQuality);
    const int vocalRange = (int) parameterValues.vocalRange->load(std::memory_order_relaxed);
    const int harmonyStyle = (int) parameterValues.harmonyStyle->load(std::memory_order_relaxed);
    const bool instruments = parameterValues.inputProfile->load(std::memory_order_relaxed) > 0.5f;
    if (instruments) pitchDetector.setInstrumentRange();
    else pitchDetector.setVocalRange(vocalRange);
    inputProfileSmoothed.setTargetValue(instruments ? 1.0f : 0.0f);
    // These three macro stages are deliberately locked at unity.  Louis asked
    // for MIX, Tracking and Transition to remain 100% at all times; keeping
    // that policy in the DSP prevents an old preset or automation lane from
    // quietly degrading the tight, high-quality path.  The legacy parameters
    // remain registered for session compatibility, but do not alter audio.
    constexpr float tracking = 1.0f;
    const bool freeze = parameterValues.freeze->load(std::memory_order_relaxed) > 0.5f;
    const int mode = (int) parameterValues.mode->load(std::memory_order_relaxed);
    const bool autoEnabled = mode == 0 && parameterValues.autoHarmony->load(std::memory_order_relaxed) > 0.5f;
    const bool boundedPitch = autoEnabled || (enhancedQuality && mode == 1);
    const int autoVoicing = (int) parameterValues.autoVoicing->load(std::memory_order_relaxed);
    const int autoMotion = (int) parameterValues.autoMotion->load(std::memory_order_relaxed);
    if (autoEnabled != lastAutoEnabled)
    {
        autoPlanner.reset();
        autoPitchCorrector.prepare(currentSampleRate);
        autoRevisionSamples = 0;
        lastAutoEnabled = autoEnabled;
    }
    const float midiVelocitySensitivity = parameterValues.midiVelocity->load(std::memory_order_relaxed);
    const int midiVoicing = (int) parameterValues.midiVoicing->load(std::memory_order_relaxed);
    const int midiInversion = (int) parameterValues.midiInversion->load(std::memory_order_relaxed);
    const int midiTiming = (int) parameterValues.midiTiming->load(std::memory_order_relaxed);

    if (mode != lastProcessingMode)
    {
        queuedMidiEventCount = 0;
        midiNoteState.reset();
        numHeldNotes = 0;
        midiVoiceHasTargets.fill(false);
        midiPendingTargets.fill(false);
        midiRetargetGains.fill(1.0f);
        midiAssignmentsDirty = true;
        lastProcessingMode = mode;
    }
    if (midiTiming != lastMidiTimingMode)
    {
        // A timing-mode switch cannot safely reinterpret events already in
        // flight. Panic only when such a queue exists, preventing a delayed
        // note-on from arriving after the user selected Live.
        if (lastMidiTimingMode >= 0 && queuedMidiEventCount > 0)
        {
            queuedMidiEventCount = 0;
            numHeldNotes = 0;
            midiNoteState.reset();
            midiAssignmentsDirty = true;
            midiPendingTargets.fill(false);
        }
        lastMidiTimingMode = midiTiming;
    }

    float humanizeAmt = parameterValues.humanize->load(std::memory_order_relaxed);
    const float character = parameterValues.character->load(std::memory_order_relaxed);
    float spread = parameterValues.spread->load(std::memory_order_relaxed) * 2.0f;
    float ambienceAmt = parameterValues.ambience->load(std::memory_order_relaxed);
    const float globalSaturation = parameterValues.globalSaturation->load(std::memory_order_relaxed);

    // One musical macro controls the amount of separation while retaining
    // direct access to individual voices in Advanced.
    const int styleIndex = juce::jlimit(0, 3, harmonyStyle);
    // Keep voice-local drift musical without allowing four independent
    // walkers to pull the stack apart.
    humanizeAmt = EnsembleStyle::humanize(humanizeAmt, styleIndex);
    spread = EnsembleStyle::width(spread * 0.5f, styleIndex, character, enhancedQuality);
    ambienceAmt = EnsembleStyle::space(ambienceAmt, styleIndex, enhancedQuality);

    const float dryPanP = parameterValues.dryPan->load(std::memory_order_relaxed);
    const float dryFormantP = parameterValues.dryFormant->load(std::memory_order_relaxed);
    const float dryPitchSemis = parameterValues.dryPitch->load(std::memory_order_relaxed);

    dryLevelSmoothed.setTargetValue(parameterValues.dry->load(std::memory_order_relaxed));
    harmonyLevelSmoothed.setTargetValue(parameterValues.harmonyMix->load(std::memory_order_relaxed));
    engineRefinementSmoothed.setTargetValue(parameterValues.engineQuality->load(std::memory_order_relaxed));
    dryWidthSmoothed.setTargetValue(parameterValues.dryWidth->load(std::memory_order_relaxed));
    outputGainSmoothed.setTargetValue(parameterValues.outputGain->load(std::memory_order_relaxed));
    const float dryPanPos = (juce::jlimit(-1.0f, 1.0f, dryPanP) * 0.5f + 0.5f)
        * juce::MathConstants<float>::halfPi;
    dryPanGainLSmoothed.setTargetValue(std::cos(dryPanPos) * 1.4142f);
    dryPanGainRSmoothed.setTargetValue(std::sin(dryPanPos) * 1.4142f);
    dryPitchSemitonesSmoothed.setTargetValue(dryPitchSemis);
    midiVelocitySmoothed.setTargetValue(midiVelocitySensitivity);
    const float dryPitchMagnitude = std::abs(dryPitchSemis);
    dryPitchBlendSmoothed.setTargetValue(dryPitchMagnitude >= 0.005f ? 1.0f : 0.0f);
    dryFormantSmoothed.setTargetValue(dryFormantP);
    ambienceSmoothed.setTargetValue(ambienceAmt);
    globalSaturationSmoothed.setTargetValue(globalSaturation);

    struct VoiceParams
    {
        bool enable, solo; int intervalIdx; float formant, fineTune, tone, saturation, microDelayMs, vibrato, vibratoRate;
    };
    std::array<VoiceParams, kNumHarmonyVoices> vp;
    bool anySolo = false;
    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        const size_t voice = (size_t) i;
        vp[voice].enable = parameterValues.voiceEnable[voice]->load(std::memory_order_relaxed) > 0.5f;
        vp[voice].solo = parameterValues.voiceSolo[voice]->load(std::memory_order_relaxed) > 0.5f;
        vp[voice].intervalIdx = juce::jlimit(0, kNumMusicalIntervals - 1,
            (int) parameterValues.voiceInterval[voice]->load(std::memory_order_relaxed));
        vp[voice].formant = parameterValues.voiceFormant[voice]->load(std::memory_order_relaxed)
                                  + character * 0.08f * ((i % 2 == 0) ? 1.0f : -1.0f);
        vp[voice].fineTune = parameterValues.voiceFineTune[voice]->load(std::memory_order_relaxed);
        vp[voice].tone = juce::jlimit(0.0f, 1.0f,
                                       parameterValues.voiceTone[voice]->load(std::memory_order_relaxed)
                                           + character * 0.1f);
        vp[voice].saturation = juce::jlimit(0.0f, 1.0f,
                                             parameterValues.voiceSaturation[voice]->load(std::memory_order_relaxed)
                                                 + character * 0.12f);
        vp[voice].microDelayMs = parameterValues.voiceMicroDelay[voice]->load(std::memory_order_relaxed);
        vp[voice].vibrato = parameterValues.voiceVibrato[voice]->load(std::memory_order_relaxed);
        vp[voice].vibratoRate = parameterValues.voiceVibratoRate[voice]->load(std::memory_order_relaxed);

        voiceLevelSmoothed[voice].setTargetValue(parameterValues.voiceLevel[voice]->load(std::memory_order_relaxed));
        voiceSaturationSmoothed[voice].setTargetValue(vp[voice].saturation);
        voiceMicroDelaySmoothed[voice].setTargetValue(vp[voice].microDelayMs);
        voiceVibratoSmoothed[voice].setTargetValue(vp[voice].vibrato);
        voiceVibratoRateSmoothed[voice].setTargetValue(vp[voice].vibratoRate);
        const float panSpreadAmt = spread;
        voicePanSmoothed[voice].setTargetValue(
            parameterValues.voicePan[voice]->load(std::memory_order_relaxed) * panSpreadAmt);
        if (vp[voice].enable && vp[voice].solo) anySolo = true;
    }

    std::array<float, kNumHarmonyVoices> fineTuneRatios {};
    std::array<float, kNumHarmonyVoices> chromaticRatios {};
    std::array<float, kNumHarmonyVoices> manualScaleFrequencies {};
    std::array<int, kNumHarmonyVoices> manualScaleNotes {};
    std::array<bool, kNumHarmonyVoices> participatingMidiVoices {};
    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        const bool participates = vp[(size_t) i].enable && (!anySolo || vp[(size_t) i].solo);
        participatingMidiVoices[(size_t) i] = participates;
        if (midiVoiceParticipates[(size_t) i] != participates)
        {
            midiVoiceParticipates[(size_t) i] = participates;
            midiAssignmentsDirty = true;
        }
    }

    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        const auto& interval = kMusicalIntervals[(size_t) vp[(size_t) i].intervalIdx];
        fineTuneRatios[(size_t) i] = std::exp2(vp[(size_t) i].fineTune / 1200.0f);
        chromaticRatios[(size_t) i] = fineTuneRatios[(size_t) i]
            * std::exp2((float) interval.semitones / 12.0f);
    }

    int manualScaleBaseMidi = std::numeric_limits<int>::min();
    auto refreshManualScaleFrequencies = [&]
    {
        manualScaleBaseMidi = lastStableBaseMidi;
        for (int i = 0; i < kNumHarmonyVoices; ++i)
        {
            const auto& interval = kMusicalIntervals[(size_t) vp[(size_t) i].intervalIdx];
            const int targetMidi = PitchCorrector::shiftByScaleSteps(
                manualScaleBaseMidi, rootNote, scaleType, interval.scaleSteps);
            manualScaleNotes[(size_t) i] = targetMidi;
            manualScaleFrequencies[(size_t) i] = PitchCorrector::midiToFreq(targetMidi);
        }
    };
    if (mode == 0 && scaleType != PitchCorrector::Chromatic)
        refreshManualScaleFrequencies();

    // Voice colour follows the register the voice is actually occupying, not
    // merely its UI slot.  That keeps an octave-down voice from losing its
    // fundamental through an overly high high-pass, while high MIDI notes get
    // a little more filtering and de-essing before they turn brittle.
    const auto voiceTargetMidi = [&](size_t voice)
    {
        if (autoEnabled && autoPlanner.getNotes()[voice] >= 0)
            return autoPlanner.getNotes()[voice];
        if (mode == 1 && midiVoiceHasTargets[voice])
            return midiAssignedNotes[voice];
        // Reuse the note already computed for the pitch ratio. Refreshed at
        // block start and before processing any change of the stable note.
        if (mode == 0 && scaleType != PitchCorrector::Chromatic)
            return manualScaleNotes[voice];
        return lastStableBaseMidi + kMusicalIntervals[(size_t) vp[voice].intervalIdx].semitones;
    };
    const auto updateVoiceCutoffs = [&](size_t voice)
    {
        const int i = (int) voice;
        const int targetMidi = voiceTargetMidi(voice);
        const float lowRegister = juce::jlimit(0.0f, 1.0f,
            (60.0f - (float) targetMidi) / 24.0f);
        const float highRegister = juce::jlimit(0.0f, 1.0f,
            ((float) targetMidi - 70.0f) / 26.0f);
        static constexpr float roleHighPassOffset[kNumHarmonyVoices] = { 0.0f, 10.0f, -18.0f, 22.0f };
        static constexpr float roleLowPassOffset[kNumHarmonyVoices] = { 1800.0f, -800.0f, -1700.0f, -1300.0f };
        const float baseHighPassHz = 92.0f - 44.0f * lowRegister
                                   + 72.0f * highRegister + roleHighPassOffset[i];
        const float baseLowPassHz = 12500.0f + 1800.0f * lowRegister
                                  - 3000.0f * highRegister + roleLowPassOffset[i];
        float highPassHz = juce::jmax(38.0f,
            baseHighPassHz * (1.0f + vp[voice].tone * 0.35f));
        float lowPassHz = baseLowPassHz
            * juce::jmap(vp[voice].tone, 0.0f, 1.0f, 1.0f, 0.64f);
        if (instruments)
        {
            highPassHz = juce::jlimit(35.0f, 220.0f,
                PitchCorrector::midiToFreq(targetMidi) * 0.18f) * (1.0f + vp[voice].tone * 0.35f);
            lowPassHz = (17500.0f - 1500.0f * highRegister)
                * (1.0f - vp[voice].tone * 0.32f);
        }
        harmonyFilters[voice].setCutoffs(highPassHz, lowPassHz);
        voiceFilterNotes[voice] = targetMidi;
    };
    for (size_t voice = 0; voice < kNumHarmonyVoices; ++voice)
        updateVoiceCutoffs(voice);

    if (mode == 1 && (midiAssignmentsDirty || midiVoicing != lastMidiVoicing
                      || midiInversion != lastMidiInversion))
        rebuildMidiAssignments(midiVoicing, midiInversion, participatingMidiVoices);

    // MIDI chords need a shorter internal retarget than a continuously
    // corrected manual vocal. Manual is fixed to a responsive but natural
    // 38 ms; the legacy Transition parameter remains registered at 100% for
    // session compatibility without reintroducing the previous 155 ms lag.
    // Auto no longer glides the complete target/source ratio. Its discrete
    // notes use a bounded dual-reader crossfade and source compensation has
    // its own short ramp. Preserve the original Manual/MIDI paths below.
    const float glideTimeMs = mode == 1 ? 26.0f : 38.0f;
    const float glideCoeff = 1.0f - std::exp(-1.0f / (float) (currentSampleRate * glideTimeMs * 0.001));
    auto* channelL = buffer.getWritePointer(0);
    auto* channelR = buffer.getWritePointer(1);

    // Live applies MIDI at its incoming sample position. Aligned intentionally
    // delays chord changes by the granular look-back so they affect the same
    // source syllable. Both paths are fixed-size and allocation-free.
    auto midiEvent = midiMessages.begin();
    const auto midiEnd = midiMessages.end();
    const bool useAlignedMidi = mode == 1 && midiTiming == 1;
    if (useAlignedMidi)
    {
        for (auto event = midiMessages.begin(); event != midiMessages.end(); ++event)
        {
            const auto metadata = *event;
            // Ignore SysEx before constructing an owning MidiMessage: long
            // messages can otherwise allocate on the real-time audio thread.
            if (metadata.numBytes > 0 && metadata.numBytes <= 3)
                enqueueMidiMessage(metadata.getMessage(), metadata.samplePosition + reportedLatencySamples);
        }
    }

    // UI telemetry is accumulated for the full block and published once.
    std::array<float, kNumHarmonyVoices> visualVoicePeaks {};
    float blockMinimumLimiterGain = 1.0f;

    for (int n = 0; n < numSamples; ++n)
    {
        dispatchQueuedMidiEvents(n);
        while (!useAlignedMidi && midiEvent != midiEnd && (*midiEvent).samplePosition <= n)
        {
            const auto metadata = *midiEvent;
            if (metadata.numBytes > 0 && metadata.numBytes <= 3)
                handleMidiMessage(metadata.getMessage());
            ++midiEvent;
        }
        if (mode == 1 && midiAssignmentsDirty)
            rebuildMidiAssignments(midiVoicing, midiInversion, participatingMidiVoices);

        // Sanitize before *any* recursive state sees the host input.  The
        // VoiceBuffer/PitchDetector already guard themselves, but leaving a
        // NaN here would otherwise poison inputEnvelope and harmonyVoicing
        // indefinitely after one malformed host sample.
        float dryL = channelL[n];
        if (!std::isfinite(dryL))
            dryL = 0.0f;
        float dryR = inputChannels > 1 ? channelR[n] : dryL;
        if (!std::isfinite(dryR))
            dryR = 0.0f;
        const float refinement = engineRefinementSmoothed.getNextValue();
        const float qualityBlend = qualityBlendSmoothed.getNextValue();
        const float instrumentBlend = inputProfileSmoothed.getNextValue();
        float monoIn = 0.5f * (dryL + dryR);
        if (!std::isfinite(monoIn))
            monoIn = 0.0f;

        const float latencyMatchedBypassL = bypassAlignmentL.process(dryL);
        const float latencyMatchedBypassR = bypassAlignmentR.process(dryR);

        voiceBuffer.write(monoIn);
        pitchDetector.pushSample(monoIn);

        if (!std::isfinite(inputEnvelope) || inputEnvelope < 0.0f)
            inputEnvelope = 0.0f;

        // Sleep only after genuine input silence and the complete voicing
        // release. Keep capture/tracking running; a new consonant wakes the
        // readers before the fixed source look-back reaches that consonant.
        const bool quietInput = inputEnvelope < 1.0e-6f && harmonyVoicing < 1.0e-5f
            && std::abs(monoIn) < 1.0e-6f;
        silentInputSamples = quietInput
            ? juce::jmin(silenceSleepSamples, silentInputSamples + 1) : 0;
        const bool silentHarmony = enhancedQuality && silentInputSamples >= silenceSleepSamples;
        const float inputMagnitude = std::abs(monoIn);
        const float inputEnvelopeCoeff = inputMagnitude > inputEnvelope
            ? inputEnvelopeAttackCoeff : inputEnvelopeReleaseCoeff;
        inputEnvelope += (inputMagnitude - inputEnvelope) * inputEnvelopeCoeff;
        if (!std::isfinite(inputEnvelope) || inputEnvelope < 0.0f)
            inputEnvelope = 0.0f;

        float detectedFreq = pitchDetector.getFrequency();
        float confidence = pitchDetector.getConfidence();
        if (!std::isfinite(detectedFreq) || detectedFreq < 0.0f)
            detectedFreq = 0.0f;
        if (!std::isfinite(confidence))
            confidence = 0.0f;
        confidence = juce::jlimit(0.0f, 1.0f, confidence);

        float leadRatio;
        if (freeze)
        {
            leadRatio = frozenLeadRatio;
        }
        else
        {
            leadRatio = pitchCorrector.process(detectedFreq, confidence, rootNote, scaleType, tracking);
            frozenLeadRatio = leadRatio;
        }
        if (!std::isfinite(leadRatio))
            leadRatio = frozenLeadRatio = 1.0f;

        // The aligned stereo path is always live. The granular path may sleep
        // at a stable zero pitch; on departure it detects the skipped history,
        // primes with a short activation fade, and enters underneath this
        // longer crossfade without replaying stale audio.
        const float alignedL = dryAlignmentL.process(dryL);
        const float alignedR = dryAlignmentR.process(dryR);
        const float dryPitchSemisNow = dryPitchSemitonesSmoothed.getNextValue();
        const bool renderDryPitch = dryPitchBlendSmoothed.isSmoothing()
            || dryPitchBlendSmoothed.getTargetValue() > 1.0e-5f;
        const float shifted = renderDryPitch
            ? dryVoice.process(voiceBuffer, std::exp2(dryPitchSemisNow / 12.0f), detectedFreq, refinement)
            : 0.0f;
        const float dryPitchBlend = dryPitchBlendSmoothed.getNextValue();
        // The pitch generator is intentionally mono-centred, but the original
        // input side is preserved around it. This prevents any non-zero Dry
        // Pitch value from collapsing a stereo recording to mono without
        // adding another full granular reader to the real-time CPU budget.
        const float alignedSide = 0.5f * (alignedL - alignedR);
        const float dryPitchDistance = juce::jlimit(0.0f, 1.0f,
            std::abs(dryPitchSemisNow) / 12.0f);
        const float pitchedSide = alignedSide * juce::jmap(dryPitchDistance, 0.90f, 0.55f);
        const float shiftedL = shifted + pitchedSide;
        const float shiftedR = shifted - pitchedSide;
        float dryProcL = alignedL + (shiftedL - alignedL) * dryPitchBlend;
        float dryProcR = alignedR + (shiftedR - alignedR) * dryPitchBlend;
        // A pitch shift moves formants with the source.  Counteracting part
        // of that movement makes upward voices less chipmunk-like and
        // downward voices less muffled; the user control remains additive.
        const float dryFormantAmount = juce::jlimit(-1.0f, 1.0f,
            dryFormantSmoothed.getNextValue()
                - (0.45f - 0.35f * instrumentBlend) * dryPitchSemisNow / 12.0f);
        // Keep the all-pass state warm even at a neutral amount.  Skipping it
        // at exactly zero leaves stale state behind and makes a later formant
        // automation move less predictable.
        dryProcL = dryFormantProcL.process(dryProcL, dryFormantAmount);
        dryProcR = dryFormantProcR.process(dryProcR, dryFormantAmount);

        // A continuous pitch-and-level confidence gate avoids both the
        // metallic breath artefacts of a fully wet granular voice and the
        // obvious on/off edge of a binary voicing threshold.
        const float pitchGate = juce::jlimit(0.0f, 1.0f, (confidence - 0.25f) / 0.33f);
        const float smoothPitchGate = pitchGate * pitchGate * (3.0f - 2.0f * pitchGate);
        const float levelGate = juce::jlimit(0.0f, 1.0f, (inputEnvelope - 0.0008f) / 0.0072f);
        const float instrumentLevelGate = juce::jlimit(0.0f, 1.0f,
            (inputEnvelope - 0.00015f) / 0.0027f);
        const float voicingTarget = smoothPitchGate
            * (levelGate + (instrumentLevelGate - levelGate) * instrumentBlend);
        // Release generated audio more quickly on an energetic unvoiced
        // consonant, but retain the longer release for vowels and breaths.
        // This keeps diction on the dry vocal instead of smearing an
        // artificial pitched tail across S/T/K sounds.
        const bool energeticUnvoiced = confidence < 0.18f && inputEnvelope > 0.012f;
        const float vocalVoicingCoeff = voicingTarget > harmonyVoicing
            ? voicingAttackCoeff
            : (energeticUnvoiced ? voicingUnvoicedReleaseCoeff : voicingReleaseCoeff);
        const float instrumentVoicingCoeff = voicingTarget > harmonyVoicing
            ? instrumentVoicingAttackCoeff : instrumentVoicingReleaseCoeff;
        const float voicingCoeff = vocalVoicingCoeff
            + (instrumentVoicingCoeff - vocalVoicingCoeff) * instrumentBlend;
        if (!std::isfinite(harmonyVoicing))
            harmonyVoicing = 0.0f;
        harmonyVoicing += (voicingTarget - harmonyVoicing) * voicingCoeff;
        if (!std::isfinite(harmonyVoicing))
            harmonyVoicing = 0.0f;
        harmonyVoicing = juce::jlimit(0.0f, 1.0f, harmonyVoicing);

        float dryWidthNow = dryWidthSmoothed.getNextValue() * 2.0f;
        float mid = 0.5f * (dryProcL + dryProcR);
        float side = 0.5f * (dryProcL - dryProcR) * dryWidthNow;
        float widenedL = mid + side;
        float widenedR = mid - side;
        float dryOutL = widenedL * dryPanGainLSmoothed.getNextValue();
        float dryOutR = widenedR * dryPanGainRSmoothed.getNextValue();

        float harmonySumL = 0.0f, harmonySumR = 0.0f;

        const auto pitchRevision = pitchDetector.getRevision();
        if (autoEnabled) ++autoRevisionSamples;
        if (pitchRevision != lastHandledPitchRevision)
        {
            lastHandledPitchRevision = pitchRevision;
            if (detectedFreq > 20.0f)
            {
                // Use PitchCorrector's hysteretic decision, rather than a
                // second raw quantisation.  Lead and manual harmonies now
                // move together at a scale boundary.
                const int stableBaseMidi = pitchCorrector.getLastQuantisedMidi();
                if (confidence > 0.45f
                    && stableBaseMidi != std::numeric_limits<int>::min())
                    lastStableBaseMidi = stableBaseMidi;
                // Keep the instrument's own vibrato/bend around a stable
                // chromatic anchor rather than flattening it to a vocal f0.
                if (confidence > 0.58f)
                {
                    const float sourceHz = boundedPitch ? pitchDetector.getTrackedFrequency() : detectedFreq;
                    const float midi = sourceHz > 20.0f
                        ? 69.0f + 12.0f * std::log2(sourceHz / 440.0f)
                        : (float) instrumentBaseMidi;
                    if (std::abs(midi - (float) instrumentBaseMidi) > 0.70f)
                    {
                        instrumentBaseMidi = (int) std::round(midi);
                        instrumentBaseFrequency = PitchCorrector::midiToFreq(instrumentBaseMidi);
                    }
                }
            }
            // Keep the new source controller warm even in Manual/Classic,
            // so changing mode cannot revive a previous phrase's old f0.
            if (confidence > 0.45f)
                autoSourcePitch.setTarget(pitchDetector.getTrackedFrequency());
            if (autoEnabled)
            {
                const float sourceHz = pitchDetector.getTrackedFrequency();
                // The legacy detector EMA can traverse intermediate notes
                // during a leap. Auto gets a separate hysteretic decision
                // from the guarded pre-EMA estimate; Manual/MIDI are unchanged.
                (void) autoPitchCorrector.process(sourceHz, confidence, rootNote, scaleType, tracking);
                if (!freeze)
                    autoPlanner.update(autoPitchCorrector.getLastQuantisedMidi(), confidence,
                        (double) autoRevisionSamples / currentSampleRate,
                        rootNote, scaleType, autoVoicing, autoMotion, participatingMidiVoices);
                autoRevisionSamples = 0;
                const auto& notes = autoPlanner.getNotes();
                for (int i = 0; i < kNumHarmonyVoices; ++i)
                    if (notes[(size_t) i] >= 0)
                        autoFrequencies[(size_t) i] = PitchCorrector::midiToFreq(notes[(size_t) i]);
            }
        }
        const float autoSourceHz = autoSourcePitch.getNextValue();
        // Preserve the instrument profile's intentional vibrato/bend around
        // its stable chromatic anchor instead of flattening that expression.
        const float autoRatioSourceHz = autoSourceHz
            + (instrumentBaseFrequency - autoSourceHz) * instrumentBlend;
        if (mode == 0 && scaleType != PitchCorrector::Chromatic
            && manualScaleBaseMidi != lastStableBaseMidi)
            refreshManualScaleFrequencies();

        // Normalise from the actual audible voice gains rather than simply
        // counting enabled slots.  This avoids an unnecessary level drop for
        // a quiet texture voice, while still protecting against correlated
        // vocal material summing aggressively in a dense stack.
        float stackGainSum = 0.0f;
        float stackGainSquares = 0.0f;
        float stackVoiceWeight = 0.0f;
        const float midiVelocitySensitivityNow = midiVelocitySmoothed.getNextValue();
        const bool updateFormants = enhancedQuality ? formantControlPhase == 0 : (n & 7) == 0;
        formantControlPhase = (formantControlPhase + 1) & 7;

        for (int i = 0; i < kNumHarmonyVoices; ++i)
        {
            const size_t voice = (size_t) i;
            const float vibratoAmountNow = voiceVibratoSmoothed[voice].getNextValue();
            const float vibratoRateNow = voiceVibratoRateSmoothed[voice].getNextValue();
            const bool controlsActive = vp[voice].enable && (!anySolo || vp[voice].solo);
            const bool autoHasTarget = autoEnabled && autoPlanner.isReady()
                && autoPlanner.getNotes()[voice] >= 0;
            const bool boundedHasTarget = autoHasTarget
                || (enhancedQuality && mode == 1 && midiVoiceHasTargets[voice]);
            const float boundedFrequency = autoEnabled ? autoFrequencies[voice] : midiAssignedFrequencies[voice];
            const bool requestedActive = controlsActive && (mode != 1 || numHeldNotes > 0)
                && (!autoEnabled || autoHasTarget);

            float gate = voiceRenderGains[voice];
            if (!std::isfinite(gate))
                gate = 0.0f;
            const float gateTarget = requestedActive ? 1.0f : 0.0f;
            const float gateCoeff = gateTarget > gate ? voiceGateAttackCoeff : voiceGateReleaseCoeff;
            gate += (gateTarget - gate) * gateCoeff;
            gate = std::isfinite(gate) ? juce::jlimit(0.0f, 1.0f, gate) : 0.0f;
            voiceRenderGains[voice] = gate;

            float retargetGain = midiRetargetGains[voice];
            if (!std::isfinite(retargetGain))
                retargetGain = 1.0f;
            if (mode == 1 && !enhancedQuality && midiPendingTargets[voice])
            {
                retargetGain = juce::jmax(0.0f, retargetGain - midiRetargetFadeOutStep);
                if (retargetGain <= 0.0f)
                {
                    midiAssignedNotes[voice] = midiPendingNotes[voice];
                    midiAssignedVelocities[voice] = midiPendingVelocities[voice];
                    midiAssignedFrequencies[voice] = midiPendingFrequencies[voice];
                    voiceLastMidi[voice] = (float) midiAssignedNotes[voice];
                    midiVoiceHasTargets[voice] = true;
                    midiPendingTargets[voice] = false;
                    retargetGain = 0.0f;
                }
            }
            else
            {
                retargetGain = juce::jmin(1.0f, retargetGain + midiRetargetFadeInStep);
            }
            retargetGain = juce::jlimit(0.0f, 1.0f, retargetGain);
            midiRetargetGains[voice] = retargetGain;

            // Render through the release tail, then let a truly silent voice
            // sleep. This removes the most expensive sustained CPU work while
            // preserving every audible sample; reactivation is safely primed
            // below and remains allocation-free.
            const bool levelAudible = voiceLevelSmoothed[voice].getCurrentValue() > 1.0e-5f
                || voiceLevelSmoothed[voice].getTargetValue() > 1.0e-5f;
            const bool renderVoice = (requestedActive || gate > 1.0e-4f)
                && (!enhancedQuality || qualityBlend < 0.99999f
                    || (levelAudible && !silentHarmony));
            if (!renderVoice)
            {
                voiceRatioSmoothed[voice] += (1.0f - voiceRatioSmoothed[voice]) * glideCoeff;
                if (!std::isfinite(voiceRatioSmoothed[voice]))
                    voiceRatioSmoothed[voice] = 1.0f;
                (void) voiceFormantSmoothed[voice].getNextValue();
                (void) voiceSaturationSmoothed[voice].getNextValue();
                (void) voiceMicroDelaySmoothed[voice].getNextValue();
                (void) voiceLevelSmoothed[voice].getNextValue();
                (void) voicePanSmoothed[voice].getNextValue();
                if (voiceDspWasRunning[voice])
                {
                    autoVoiceTransitions[voice].reset();
                    voiceDspWasRunning[voice] = false;
                }
                continue;
            }

            const bool justActivated = !voiceDspWasRunning[voice];
            if (justActivated)
            {
                autoVoiceTransitions[voice].reset();
                // The PSOLA reader notices the skipped VoiceBuffer positions
                // and primes itself with its own short activation fade. Clear
                // the cheaper recursive colour/delay stages once here so an
                // old disabled voice can never reappear as a click or echo.
                harmonyFormant[voice].reset();
                harmonySaturators[voice].reset();
                harmonyFilters[voice].reset();
                harmonyMicroDelay[voice].reset();
                enhancedMicroDelay[voice].reset();
                voiceDspWasRunning[voice] = true;
            }

            auto hz = harmonyHumanize[voice].tick(humanizeAmt * (1.0f - 0.5f * instrumentBlend));
            // ±15 cents of drift and ±16 cents of vibrato are accurate enough
            // with this linear conversion, avoiding four exp/pow calls per
            // sample while retaining inaudible error at these tiny depths.
            constexpr float centsToRatio = 0.0005777895f;
            const float driftRatio = juce::jmax(0.5f, 1.0f + hz.pitchCents * centsToRatio);

            float targetRatio = 1.0f;
            if (boundedPitch)
            {
                // Hold the last Auto ratio while confidence releases; do not
                // manufacture a falling-to-unison tail when f0 disappears.
                // Colour compensation follows the branch actually fading in,
                // not a third target queued behind that unfinished blend.
                const float renderedTarget = autoVoiceTransitions[voice].hasTarget()
                    && (autoVoiceTransitions[voice].isTransitioning() || !requestedActive)
                    ? autoVoiceTransitions[voice].getTargetFrequency() : boundedFrequency;
                targetRatio = boundedHasTarget && autoRatioSourceHz > 20.0f
                    ? renderedTarget * fineTuneRatios[voice] * driftRatio / autoRatioSourceHz
                    : voiceRatioSmoothed[voice];
            }
            else if (mode == 0)
            {
                if (scaleType == PitchCorrector::Chromatic)
                    targetRatio = leadRatio * chromaticRatios[voice] * driftRatio;
                else if (detectedFreq > 20.0f)
                    targetRatio = manualScaleFrequencies[voice] * fineTuneRatios[voice]
                                * driftRatio / (detectedFreq
                                    + (instrumentBaseFrequency - detectedFreq) * instrumentBlend);
            }
            else if (detectedFreq > 20.0f && midiAssignedFrequencies[voice] > 20.0f)
            {
                // A releasing MIDI voice deliberately keeps its last target
                // until the gate has faded, rather than snapping to unison at
                // note-off.  This removes the old hard, artificial cutoff.
                targetRatio = midiAssignedFrequencies[voice] * fineTuneRatios[voice]
                            * driftRatio / (detectedFreq
                                + (instrumentBaseFrequency - detectedFreq) * instrumentBlend);
            }

            // Keep the control state, formant compensation and granular
            // reader within the same musical range.  The phase-locked reader
            // has an internal safety clamp, but clamping before smoothing
            // prevents an unreachable MIDI target taking a long time to
            // recover.
            targetRatio = juce::jlimit(0.25f, 4.0f, targetRatio);

            // Only Manual/MIDI retain their original ratio glide. In Auto,
            // smoothing the quotient would bend even a HELD harmony whenever
            // the input note changes. Source compensation is already ramped.
            if (boundedHasTarget && !justActivated && !autoVoiceTransitions[voice].hasTarget())
                autoVoiceTransitions[voice].seedFromCurrentRatio(voiceRatioSmoothed[voice],
                    autoRatioSourceHz, fineTuneRatios[voice] * driftRatio);
            if (boundedPitch)
                voiceRatioSmoothed[voice] = targetRatio;
            else if (autoVoiceTransitions[voice].hasTarget() && autoRatioSourceHz > 20.0f)
                // A mode change must not advance an inaudible legacy glide
                // while the Auto fade is still playing. On completion the
                // canonical reader is at this exact incoming Auto ratio.
                voiceRatioSmoothed[voice] = juce::jlimit(0.25f, 4.0f,
                    autoVoiceTransitions[voice].getTargetFrequency()
                        * fineTuneRatios[voice] * driftRatio / autoRatioSourceHz);
            else
                voiceRatioSmoothed[voice] += (targetRatio - voiceRatioSmoothed[voice]) * glideCoeff;
            if (!std::isfinite(voiceRatioSmoothed[voice]))
                voiceRatioSmoothed[voice] = 1.0f;

            // Vibrato is a continuous sine modulation, deliberately separate
            // from Humanize's random drift to avoid zipper/saw artefacts.
            float readRatio = juce::jlimit(0.25f, 4.0f, voiceRatioSmoothed[voice]);
            float vibratoRatio = 1.0f;
            if (vibratoAmountNow > 1.0e-4f)
            {
                const float vibratoRateHz = juce::jmap(vibratoRateNow, 3.0f, 7.2f)
                    + (float) i * 0.12f;
                voiceVibratoPhase[voice] += juce::MathConstants<float>::twoPi
                    * vibratoRateHz / (float) currentSampleRate;
                if (voiceVibratoPhase[voice] >= juce::MathConstants<float>::twoPi)
                    voiceVibratoPhase[voice] -= juce::MathConstants<float>::twoPi;
                const float vibratoCents = std::sin(voiceVibratoPhase[voice])
                    * vibratoAmountNow * 16.0f;
                vibratoRatio = juce::jmax(0.5f, 1.0f + vibratoCents * centsToRatio);
                readRatio *= vibratoRatio;
            }

            // Update the formant target at 1/8th sample rate. That is close
            // enough to follow a glide, avoids a per-sample logarithm, and
            // keeps the spectral compensation perceptually continuous.
            if (updateFormants)
            {
                const float shiftSemitones = 12.0f * std::log2(
                    juce::jmax(0.01f, readRatio));
                const float targetFormant = juce::jlimit(-1.0f, 1.0f,
                    vp[voice].formant - (0.45f - 0.35f * instrumentBlend) * shiftSemitones / 12.0f);
                voiceFormantSmoothed[voice].setTargetValue(targetFormant);
            }

            float raw;
            if ((boundedPitch && (boundedHasTarget || autoVoiceTransitions[voice].hasTarget()))
                || autoVoiceTransitions[voice].isTransitioning())
            {
                // If the user leaves Auto mid-fade, finish that <=8 ms blend
                // before returning to the legacy reader. Never discard an
                // audible old/new mixture at a mode boundary.
                raw = autoVoiceTransitions[voice].process(harmonyVoices[voice], voiceBuffer,
                    boundedHasTarget ? boundedFrequency : autoVoiceTransitions[voice].getTargetFrequency(),
                    autoSourceHz, autoRatioSourceHz,
                    fineTuneRatios[voice] * driftRatio * vibratoRatio, refinement,
                    boundedHasTarget && (requestedActive || !enhancedQuality));
            }
            else
            {
                if (autoVoiceTransitions[voice].hasTarget())
                    autoVoiceTransitions[voice].reset();
                raw = harmonyVoices[voice].process(voiceBuffer, readRatio, detectedFreq, refinement);
            }
            raw = harmonyFormant[voice].process(raw, voiceFormantSmoothed[voice].getNextValue());

            // Colour before the final tone/de-ess stage.  This keeps the
            // harmonic warmth while the voice EQ removes brittle by-products.
            raw = harmonySaturators[voice].process(raw, voiceSaturationSmoothed[voice].getNextValue());
            // MIDI and Auto notes can change inside a callback. Update their
            // spectral targets at that note, rather than one host block later
            // (which otherwise changes timbre with offline render buffer size).
            if (enhancedQuality && voiceTargetMidi(voice) != voiceFilterNotes[voice])
                updateVoiceCutoffs(voice);
            raw = harmonyFilters[voice].process(raw, 1.0f - 0.85f * instrumentBlend);

            raw *= (1.0f + hz.ampMod);
            if (mode == 1)
            {
                const float velocityGain = 0.35f + 0.65f * midiAssignedVelocities[voice];
                const float targetGain = 1.0f + midiVelocitySensitivityNow * (velocityGain - 1.0f);
                velocityGains[voice] += (targetGain - velocityGains[voice]) * velocitySmoothingCoeff;
                raw *= enhancedQuality ? velocityGains[voice] : targetGain;
            }

            // Modulating a short fractional delay is effectively a second
            // pitch shifter.  It was the remaining source of the sharp,
            // saw-like artefact when Humanize was raised.  Keep Micro Delay
            // stable; Humanize still supplies gentle pitch and level drift.
            const float classicDelay = harmonyMicroDelay[voice].process(raw, voiceMicroDelaySmoothed[voice].getNextValue());
            const float revisedDelay = enhancedMicroDelay[voice].process(raw, vp[voice].microDelayMs);
            raw = classicDelay + (revisedDelay - classicDelay) * qualityBlend;
            raw *= harmonyVoicing * gate * retargetGain;

            const float level = voiceLevelSmoothed[voice].getNextValue();
            const float effectiveGain = juce::jmax(0.0f, level * gate * retargetGain);
            stackGainSum += effectiveGain;
            stackGainSquares += effectiveGain * effectiveGain;
            const float audibleParticipation = juce::jlimit(0.0f, 1.0f, level * 10.0f);
            stackVoiceWeight += gate * retargetGain
                * (1.0f + (audibleParticipation - 1.0f) * qualityBlend);
            visualVoicePeaks[voice] = juce::jmax(visualVoicePeaks[voice], std::abs(raw * level));
            const float pan = voicePanSmoothed[voice].getNextValue();
            const float panPos = (juce::jlimit(-1.0f, 1.0f, pan) * 0.5f + 0.5f)
                * juce::MathConstants<float>::halfPi;

            harmonySumL += raw * level * std::cos(panPos);
            harmonySumR += raw * level * std::sin(panPos);
        }

        // Group the voices before ambience: a correlation-aware equal-power
        // normaliser retains a single voice unchanged but gently controls a
        // stack whose related vocal waveforms would otherwise add closer to
        // their peak sum than their RMS sum.
        constexpr float expectedVoiceCorrelation = 0.38f;
        const float correlatedGainSquared = stackGainSquares
            + expectedVoiceCorrelation * juce::jmax(0.0f, stackGainSum * stackGainSum - stackGainSquares);
        const float stackNormaliser = 1.0f / std::sqrt(juce::jmax(1.0f, correlatedGainSquared));
        harmonySumL *= stackNormaliser;
        harmonySumR *= stackNormaliser;

        const float stackMid = 0.5f * (harmonySumL + harmonySumR);
        const float stackSide = 0.5f * (harmonySumL - harmonySumR);
        const float multiVoiceAmount = juce::jlimit(0.0f, 1.0f, (stackVoiceWeight - 1.0f) * 0.5f);
        const float sideRetain = 1.0f - 0.18f * multiVoiceAmount;
        harmonySumL = stackMid + stackSide * sideRetain;
        harmonySumR = stackMid - stackSide * sideRetain;

        const float glueAmount = 0.025f + 0.0175f * juce::jmax(0.0f, stackVoiceWeight - 1.0f);
        harmonySumL = harmonyGlueL.process(harmonySumL, glueAmount);
        harmonySumR = harmonyGlueR.process(harmonySumR, glueAmount);

        const float ambienceNow = ambienceSmoothed.getNextValue();
        // Always clock ambience.  Previously switching Ambience from zero
        // could reveal stale delay content because the allpass state had been
        // frozen. The mix itself can still be exactly dry at zero.
        const float sharedStack = 0.5f * (harmonySumL + harmonySumR);
        const float diffL = ambienceApL2.process(ambienceApL1.process(sharedStack));
        const float diffR = ambienceApR2.process(ambienceApR1.process(sharedStack));
        const float revisedDiffL = enhancedApL2.process(enhancedApL1.process(sharedStack));
        const float revisedDiffR = enhancedApR2.process(enhancedApR1.process(sharedStack));
        const float ambienceMix = juce::jlimit(0.0f, 0.5f, ambienceNow * 0.5f);
        harmonySumL = harmonySumL * (1.0f - ambienceMix)
            + (diffL + (revisedDiffL - diffL) * qualityBlend) * ambienceMix;
        harmonySumR = harmonySumR * (1.0f - ambienceMix)
            + (diffR + (revisedDiffR - diffR) * qualityBlend) * ambienceMix;

        float harmonyLevelNow = harmonyLevelSmoothed.getNextValue();
        float wetL = harmonySumL * harmonyLevelNow;
        float wetR = harmonySumR * harmonyLevelNow;

        float dryNow = dryLevelSmoothed.getNextValue();
        float outL = dryOutL * dryNow + wetL;
        float outR = dryOutR * dryNow + wetR;

        const float globalSaturationNow = globalSaturationSmoothed.getNextValue();
        outL = globalSaturatorL.process(outL, globalSaturationNow);
        outR = globalSaturatorR.process(outR, globalSaturationNow);
        const float outputGain = juce::Decibels::decibelsToGain(outputGainSmoothed.getNextValue());
        outL *= outputGain;
        outR *= outputGain;
        outputLimiter.process(outL, outR);
        blockMinimumLimiterGain = juce::jmin(blockMinimumLimiterGain, outputLimiter.getCurrentGain());
        // A single invalid sample can otherwise persist in recursive filters
        // and present itself as crackle after a long session.
        if (!std::isfinite(outL)) outL = 0.0f;
        if (!std::isfinite(outR)) outR = 0.0f;
        // The stereo-linked limiter above already enforces the final ceiling.
        // Avoiding a second per-channel soft-clip keeps dense harmony peaks
        // wide and clean rather than adding a different distortion to L/R.
        const float bypassMix = hostBypassMixSmoothed.getNextValue();
        channelL[n] = outL + (latencyMatchedBypassL - outL) * bypassMix;
        channelR[n] = outR + (latencyMatchedBypassR - outR) * bypassMix;
    }

    advanceQueuedMidiEvents(numSamples);
    currentSleepingVoiceCount.store((int) std::count(voiceDspWasRunning.begin(),
        voiceDspWasRunning.end(), false), std::memory_order_relaxed);
    currentLimiterReductionDb.store(-20.0f * std::log10(juce::jmax(1.0e-8f,
        blockMinimumLimiterGain)), std::memory_order_relaxed);

    for (int i = 0; i < kNumHarmonyVoices; ++i)
        currentVoiceVisualLevels[(size_t) i].store(juce::jlimit(0.0f, 1.0f, visualVoicePeaks[(size_t) i] * 2.4f));

    const float meterFrequency = pitchDetector.getFrequency();
    const float meterConfidence = pitchDetector.getConfidence();
    currentDetectedFreq.store(std::isfinite(meterFrequency) ? juce::jmax(0.0f, meterFrequency) : 0.0f);
    currentConfidence.store(std::isfinite(meterConfidence)
        ? juce::jlimit(0.0f, 1.0f, meterConfidence) : 0.0f);
    currentHeldNoteCount.store(numHeldNotes);
    currentAutoChordDegree.store(autoEnabled && autoPlanner.isReady()
        ? autoPlanner.getChordDegree() : -1, std::memory_order_relaxed);
    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        const size_t voice = (size_t) i;
        int note = -1;
        if (participatingMidiVoices[voice])
        {
            if (autoEnabled) note = autoPlanner.getNotes()[voice];
            else if (mode == 1 && numHeldNotes > 0) note = midiAssignedNotes[voice];
            else if (mode == 0 && meterConfidence > 0.45f)
            {
                const auto& interval = kMusicalIntervals[(size_t) vp[voice].intervalIdx];
                note = scaleType == PitchCorrector::Chromatic
                    ? lastStableBaseMidi + interval.semitones
                    : PitchCorrector::shiftByScaleSteps(lastStableBaseMidi, rootNote, scaleType, interval.scaleSteps);
            }
        }
        currentHarmonyNotes[voice].store(note, std::memory_order_relaxed);
    }
}

juce::AudioProcessorEditor* MirrorAudioProcessor::createEditor()
{
    return new MirrorAudioProcessorEditor(*this);
}

void MirrorAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void MirrorAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
    {
        auto restored = juce::ValueTree::fromXml(*xmlState);
        // Existing songs keep the old interpolation transfer function.
        if (!restored.getChildWithProperty("id", "engineQuality").isValid())
        {
            juce::ValueTree quality("PARAM");
            quality.setProperty("id", "engineQuality", nullptr);
            quality.setProperty("value", 0.0f, nullptr);
            restored.appendChild(quality, nullptr);
        }
        // Loading an old session into an already-used instance must restore
        // unity, not retain that instance's previous Harmony Mix setting.
        if (!restored.getChildWithProperty("id", "harmonyMix").isValid())
        {
            juce::ValueTree mix("PARAM");
            mix.setProperty("id", "harmonyMix", nullptr);
            mix.setProperty("value", 1.0f, nullptr);
            restored.appendChild(mix, nullptr);
        }
        const char* newIds[] = { "inputProfile", "autoHarmony", "autoVoicing", "autoMotion" };
        const float newDefaults[] = { 0.0f, 0.0f, 1.0f, 1.0f };
        for (int i = 0; i < 4; ++i)
            if (!restored.getChildWithProperty("id", newIds[i]).isValid())
            {
                juce::ValueTree parameter("PARAM");
                parameter.setProperty("id", newIds[i], nullptr);
                parameter.setProperty("value", newDefaults[i], nullptr);
                restored.appendChild(parameter, nullptr);
            }
        if (!restored.getChildWithProperty("id", "qualityRevision").isValid())
        {
            juce::ValueTree quality("PARAM");
            quality.setProperty("id", "qualityRevision", nullptr);
            quality.setProperty("value", 0.0f, nullptr);
            restored.appendChild(quality, nullptr);
        }
        apvts.replaceState(restored);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MirrorAudioProcessor();
}
