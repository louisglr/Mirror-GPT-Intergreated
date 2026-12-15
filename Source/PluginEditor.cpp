#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BuildInfo.h"
#include <utility>
#include <iterator>

namespace
{
    juce::Colour kBg1 { 0xff101211 };
    juce::Colour kBg2 { 0xff161a16 };
    juce::Colour kAccent { 0xffcfb991 };
    juce::Colour kAccentDim { 0xffbba783 };
    juce::Colour kText { 0xffefece3 };
    juce::Colour kTextDim { 0xffaaa99e };

    constexpr int kPresetCustomId = 1;
    constexpr int kFirstPresetId = 2;
    constexpr int kMidiModeItemId = 2;
    constexpr int kAutoModeItemId = 3;

    struct VoicePreset
    {
        bool enabled;
        int interval;
        float level, pan, formant, cents, tone, saturation, delayMs, vibrato, rate;
    };

    struct FactoryPreset
    {
        const char* name;
        int style;
        float humanize, character, spread, ambience, dry, saturation;
        VoicePreset voices[kNumHarmonyVoices];
    };

    // Preserve the original three positions. Specify even muted voices so
    // enabling one later never inherits settings from an unrelated sound.
    constexpr FactoryPreset factoryPresets[] {
        { "Glass Bloom", 0, 0.10f, 0.00f, 0.50f, 0.16f, 0.18f, 0.04f, {
            { true, 0, 0.70f, -0.22f, -0.08f, -4.0f, 0.14f, 0.02f, 0.0f, 0.00f, 0.42f },
            { true, 3, 0.56f, 0.22f, -0.14f, 5.0f, 0.20f, 0.03f, 1.5f, 0.02f, 0.47f },
            { true, 7, 0.42f, -0.45f, -0.20f, -7.0f, 0.30f, 0.03f, 3.0f, 0.01f, 0.39f },
            { true, 13, 0.30f, 0.45f, 0.10f, 8.0f, 0.38f, 0.02f, 5.0f, 0.01f, 0.53f }
        } },
        { "Fractured Light", 2, 0.32f, 0.08f, 0.86f, 0.25f, 0.32f, 0.04f, {
            { true, 3, 0.64f, -0.62f, -0.12f, -5.0f, 0.16f, 0.03f, 0.0f, 0.03f, 0.38f },
            { true, 7, 0.58f, 0.58f, -0.18f, 6.0f, 0.24f, 0.04f, 2.0f, 0.02f, 0.46f },
            { true, 14, 0.38f, -0.18f, -0.28f, -9.0f, 0.36f, 0.04f, 4.0f, 0.03f, 0.34f },
            { true, 4, 0.28f, 0.30f, 0.05f, 9.0f, 0.42f, 0.02f, 6.0f, 0.02f, 0.51f }
        } },
        { "Night Choir", 3, 0.24f, 0.10f, 0.95f, 0.30f, 0.42f, 0.04f, {
            { true, 3, 0.68f, -0.72f, -0.04f, -3.0f, 0.10f, 0.04f, 0.0f, 0.04f, 0.43f },
            { true, 7, 0.64f, 0.72f, -0.14f, 4.0f, 0.18f, 0.05f, 2.5f, 0.04f, 0.49f },
            { true, 13, 0.42f, -0.25f, -0.22f, -8.0f, 0.30f, 0.05f, 5.0f, 0.03f, 0.37f },
            { true, 14, 0.34f, 0.28f, 0.12f, 8.0f, 0.40f, 0.03f, 7.0f, 0.03f, 0.56f }
        } },
        { "Close Double", 0, 0.09f, 0.02f, 0.54f, 0.05f, 0.84f, 0.02f, {
            { true,   0, 0.26f, -0.38f, -0.04f, -4.0f, 0.14f, 0.02f,  8.0f, 0.00f, 0.39f },
            { true,   0, 0.26f,  0.38f,  0.04f,  4.0f, 0.18f, 0.02f, 14.0f, 0.00f, 0.46f },
            { false,  7, 0.15f, -0.55f, -0.08f, -2.0f, 0.26f, 0.02f,  6.0f, 0.01f, 0.36f },
            { false, 14, 0.12f,  0.14f,  0.08f,  2.0f, 0.35f, 0.03f,  3.0f, 0.00f, 0.41f }
        } },
        { "Low Ember", 1, 0.15f, 0.06f, 0.58f, 0.12f, 0.75f, 0.05f, {
            { true,   4, 0.40f, -0.26f, -0.06f, -2.0f, 0.30f, 0.06f,  2.0f, 0.01f, 0.38f },
            { true,  14, 0.24f,  0.02f,  0.12f,  0.0f, 0.38f, 0.08f,  0.0f, 0.00f, 0.33f },
            { true,   0, 0.18f,  0.46f, -0.11f,  5.0f, 0.42f, 0.04f, 11.0f, 0.02f, 0.43f },
            { false,  7, 0.13f, -0.50f, -0.15f, -4.0f, 0.44f, 0.03f,  7.0f, 0.01f, 0.47f }
        } },
        { "Open Fifth", 0, 0.05f, 0.01f, 0.74f, 0.10f, 0.68f, 0.02f, {
            { true,  7, 0.41f, -0.39f, -0.09f, -1.0f, 0.16f, 0.02f, 0.0f, 0.00f, 0.41f },
            { true, 14, 0.26f,  0.04f,  0.09f,  0.0f, 0.27f, 0.04f, 1.0f, 0.00f, 0.38f },
            { true, 13, 0.20f,  0.53f, -0.16f,  2.0f, 0.34f, 0.02f, 3.0f, 0.00f, 0.48f },
            { true,  8, 0.12f,  0.28f,  0.03f, -2.0f, 0.29f, 0.03f, 6.0f, 0.00f, 0.36f }
        } }
    };

}

MirrorAudioProcessorEditor::MirrorAudioProcessorEditor(MirrorAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&theme);
    engineQualityBox.addItemList({ "Original", "Refined" }, 1);
    engineQualityBox.setTooltip("Original preserves the v1.5 pitch interpolation. Refined smooths the transition between interpolation filters. Old sessions load Original automatically.");
    addAndMakeVisible(engineQualityBox);
    engineQualityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(audioProcessor.apvts, "engineQuality", engineQualityBox);
    engineQualityLabel.setText("PITCH ENGINE", juce::dontSendNotification);
    engineQualityLabel.setTooltip(engineQualityBox.getTooltip());
    engineQualityLabel.setColour(juce::Label::textColourId, kTextDim);
    engineQualityLabel.setFont(juce::Font(juce::FontOptions(10.0f)));
    addAndMakeVisible(engineQualityLabel);
    qualityRevisionBox.addItemList({ "Classic", "Enhanced" }, 1);
    qualityRevisionBox.setComponentID("qualityRevision");
    qualityRevisionBox.setTooltip("Classic keeps the previous MIDI glide and ensemble effects. Enhanced enables the latest harmony transitions, corrected space and full-travel style controls. Both receive shared pitch-mark and alignment fixes. New instances use Enhanced; presets keep your choice.");
    addAndMakeVisible(qualityRevisionBox);
    qualityRevisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(audioProcessor.apvts, "qualityRevision", qualityRevisionBox);
    qualityRevisionLabel.setText("SOUND VERSION", juce::dontSendNotification);
    qualityRevisionLabel.setComponentID("qualityRevisionLabel");
    qualityRevisionLabel.setTooltip(qualityRevisionBox.getTooltip());
    qualityRevisionLabel.setFont(juce::Font(juce::FontOptions(10.0f)));
    qualityRevisionLabel.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(qualityRevisionLabel);
    // U+042F is the Cyrillic capital Ya: the actual mirrored-R glyph used in
    // the wordmark, not a fragile font trick. Times New Roman has the glyph on
    // macOS; the fallbacks keep the logo legible if a host substitutes fonts.
    titleLabel.setText(juce::String::fromUTF8(u8"MIЯЯOЯ"), juce::dontSendNotification);
    titleLabel.setJustificationType(juce::Justification::centredLeft);
    titleLabel.setColour(juce::Label::textColourId, kText);
    auto wordmarkFont = juce::Font(juce::FontOptions("Times New Roman", 32.0f, juce::Font::plain));
    juce::StringArray wordmarkFallbacks;
    wordmarkFallbacks.add("Georgia");
    wordmarkFallbacks.add("Arial Unicode MS");
    wordmarkFallbacks.add(juce::Font::getDefaultSerifFontName());
    wordmarkFont.setPreferredFallbackFamilies(wordmarkFallbacks);
    wordmarkFont.setFallbackEnabled(true);
    titleLabel.setFont(wordmarkFont.withExtraKerningFactor(0.13f));
    addAndMakeVisible(titleLabel);

    creditLabel.setText("by Louis Gabriel  /  " + juce::String(MirrorBuildInfo::version)
        + " · " + MirrorBuildInfo::build, juce::dontSendNotification);
    creditLabel.setTooltip("Source: " + juce::String(MirrorBuildInfo::revision));
    creditLabel.setJustificationType(juce::Justification::centredLeft);
    creditLabel.setColour(juce::Label::textColourId, kTextDim);
    creditLabel.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::italic)));
    addAndMakeVisible(creditLabel);

    mainPageButton.setButtonText("MAIN");
    mainPageButton.setTooltip("Shape the lead and the overall sound of the harmonies.");
    mainPageButton.setClickingTogglesState(true);
    mainPageButton.setRadioGroupId(1001);
    mainPageButton.setColour(juce::TextButton::buttonOnColourId, kAccent);
    mainPageButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff382d25));
    mainPageButton.onClick = [this] { showPage(0); };
    addAndMakeVisible(mainPageButton);

    harmonyPageButton.setButtonText("HARMONY");
    harmonyPageButton.setTooltip("Choose, balance and shape the four individual harmony voices.");
    harmonyPageButton.setClickingTogglesState(true);
    harmonyPageButton.setRadioGroupId(1001);
    harmonyPageButton.setColour(juce::TextButton::buttonOnColourId, kAccent);
    harmonyPageButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff382d25));
    harmonyPageButton.onClick = [this] { showPage(1); };
    addAndMakeVisible(harmonyPageButton);

    modeBox.addItemList({ "Manual", "MIDI", "Auto" }, 1);
    modeBox.setComponentID("mode");
    modeBox.setTooltip("Manual uses your intervals; MIDI follows played notes; Auto arranges harmonies within Key / Scale.");
    addAndMakeVisible(modeBox);
    modeBox.onChange = [this]
    {
        const int selection = modeBox.getSelectedId();
        for (const auto* id : { "autoHarmony", "mode" })
            if (auto* parameter = audioProcessor.apvts.getParameter(id))
            {
                const float value = juce::String(id) == "mode"
                    ? (selection == kMidiModeItemId ? 1.0f : 0.0f)
                    : (selection == kAutoModeItemId ? 1.0f : 0.0f);
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost(value);
                parameter->endChangeGesture();
            }
        syncModeSelection();
    };
    modeLabel.setText("MODE", juce::dontSendNotification);
    modeLabel.setTooltip(modeBox.getTooltip());
    modeLabel.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(modeLabel);

    inputProfileBox.addItemList({ "Vocal", "Instruments" }, 1);
    inputProfileBox.setComponentID("inputProfile");
    inputProfileBox.setTooltip("Instruments is for a single melodic source: sax, trumpet, flute or similar. Preserves more overtones, quiet dynamics and expressive pitch movement. Not a polyphonic chord tracker.");
    addAndMakeVisible(inputProfileBox);
    inputProfileAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(audioProcessor.apvts, "inputProfile", inputProfileBox);
    inputProfileBox.onChange = [this] { updateModeDependentControls(); };
    inputProfileLabel.setText("SOURCE", juce::dontSendNotification);
    inputProfileLabel.setTooltip(inputProfileBox.getTooltip());
    inputProfileLabel.setColour(juce::Label::textColourId, kTextDim);
    inputProfileLabel.setFont(juce::Font(juce::FontOptions(10.0f)));
    addAndMakeVisible(inputProfileLabel);

    autoVoicingBox.addItemList({ "Close", "Open", "Air" }, 1);
    autoVoicingBox.setComponentID("autoVoicing");
    autoVoicingBox.setTooltip("Close keeps a compact chord; Open makes space around the melody; Air favours octave space. Only enabled voices participate.");
    addAndMakeVisible(autoVoicingBox);
    autoVoicingAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(audioProcessor.apvts, "autoVoicing", autoVoicingBox);
    autoVoicingLabel.setText("VOICING", juce::dontSendNotification);
    autoVoicingLabel.setTooltip(autoVoicingBox.getTooltip());
    autoVoicingLabel.setColour(juce::Label::textColourId, kTextDim);
    autoVoicingLabel.setFont(juce::Font(juce::FontOptions(10.0f)));
    addAndMakeVisible(autoVoicingLabel);
    // UI wording only: keep the three existing IDs / parameter values so
    // saved sessions and host automation retain exactly the same response.
    autoMotionBox.addItemList({ "Slow", "Balanced", "Fast" }, 1);
    autoMotionBox.setComponentID("autoMotion");
    autoMotionBox.setTitle("Response");
    autoMotionBox.setTooltip("How quickly Auto changes harmony when your melody moves. Slow holds through brief passing notes; Balanced is the middle ground; Fast follows shorter notes. This does not change audio latency or vibrato.");
    addAndMakeVisible(autoMotionBox);
    autoMotionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(audioProcessor.apvts, "autoMotion", autoMotionBox);
    autoMotionLabel.setText("RESPONSE", juce::dontSendNotification);
    autoMotionLabel.setComponentID("autoMotionLabel");
    autoMotionLabel.setTooltip(autoMotionBox.getTooltip());
    autoMotionLabel.setColour(juce::Label::textColourId, kTextDim);
    autoMotionLabel.setFont(juce::Font(juce::FontOptions(10.0f)));
    addAndMakeVisible(autoMotionLabel);
    autoHintLabel.setFont(juce::Font(juce::FontOptions(11.0f)));
    autoHintLabel.setColour(juce::Label::textColourId, kAccent);
    autoHintLabel.setComponentID("autoHarmonyStatus");
    autoHintLabel.setText("AUTO HARMONY\nSing or play to start.", juce::dontSendNotification);
    autoHintLabel.setTooltip("Auto chooses harmony notes around your melody in the selected Key and Scale. This display shows its current chord; it does not analyse a backing track.");
    addAndMakeVisible(autoHintLabel);

    vocalRangeBox.addItemList({ "Full", "Bass", "Baritone", "Tenor", "Alto", "Soprano" }, 1);
    vocalRangeBox.setComponentID("vocalRange");
    vocalRangeBox.setTooltip("Helps Mirror find the input note, without changing your vocal tone. Full searches 55-1100 Hz; narrower ranges can help avoid octave errors but may miss notes outside that range. Instruments uses its own 55-2000 Hz range instead.");
    addAndMakeVisible(vocalRangeBox);
    vocalRangeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "vocalRange", vocalRangeBox);
    vocalRangeLabel.setText("TRACKING RANGE", juce::dontSendNotification);
    vocalRangeLabel.setTooltip(vocalRangeBox.getTooltip());
    vocalRangeLabel.setFont(juce::Font(juce::FontOptions(10.0f)));
    vocalRangeLabel.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(vocalRangeLabel);
    instrumentRangeValue.setText("55 Hz - 2 kHz", juce::dontSendNotification);
    instrumentRangeValue.setComponentID("instrumentRangeValue");
    instrumentRangeValue.setColour(juce::Label::textColourId, kTextDim);
    instrumentRangeValue.setFont(juce::Font(juce::FontOptions(12.0f)));
    instrumentRangeValue.setJustificationType(juce::Justification::centred);
    instrumentRangeValue.setTooltip("Instruments searches 55 Hz to 2 kHz for one melodic input. Your saved vocal range is kept for when you switch back to Vocal.");
    addAndMakeVisible(instrumentRangeValue);

    harmonyStyleBox.addItemList({ "Tight", "Natural", "Wide", "Choir" }, 1);
    harmonyStyleBox.setComponentID("harmonyStyle");
    harmonyStyleBox.setTooltip("Changes harmony drift, stereo width and space together. Tight is compact; Natural is the reference balance; Wide adds separation; Choir adds the most width and space with slightly less drift than Natural. It does not choose notes or add singers.");
    addAndMakeVisible(harmonyStyleBox);
    harmonyStyleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "harmonyStyle", harmonyStyleBox);
    harmonyStyleBox.onChange = [this] { markPresetAsCustom(); };
    harmonyStyleLabel.setText("ENSEMBLE STYLE", juce::dontSendNotification);
    harmonyStyleLabel.setTooltip(harmonyStyleBox.getTooltip());
    harmonyStyleLabel.setFont(juce::Font(juce::FontOptions(10.0f)));
    harmonyStyleLabel.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(harmonyStyleLabel);

    // This selector is deliberately not an APVTS parameter. It applies a
    // collection of parameters, while a restored DAW session should never
    // pretend to know which name the user last chose.
    presetBox.addItem("SELECT / CUSTOM", kPresetCustomId);
    presetBox.setComponentID("preset");
    presetBox.setTooltip("Loads a ready-made harmony texture, including its Advanced settings. Key, Scale, Mode, Tracking Range, MIDI response, Sound Version, Harmony Mix and Output are preserved; lead and individual voice levels can change.");
    presetBox.addSeparator();
    int presetId = kFirstPresetId;
    for (const auto& preset : factoryPresets)
        presetBox.addItem(preset.name, presetId++);
    presetBox.setSelectedId(kPresetCustomId, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        const int selected = presetBox.getSelectedId();
        if (selected >= kFirstPresetId)
            applyPreset(selected - kFirstPresetId + 1);
    };
    addAndMakeVisible(presetBox);
    presetLabel.setText("PRESET", juce::dontSendNotification);
    presetLabel.setTooltip(presetBox.getTooltip());
    presetLabel.setJustificationType(juce::Justification::centredRight);
    presetLabel.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(presetLabel);

    // --- INPUT ---
    inputSectionLabel.setText("INPUT", juce::dontSendNotification);
    inputSectionLabel.setColour(juce::Label::textColourId, kAccentDim);
    inputSectionLabel.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    addAndMakeVisible(inputSectionLabel);

    rootBox.addItemList({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);
    rootBox.setComponentID("rootNote");
    rootBox.setTooltip("The song's key for Manual and Auto harmonies. MIDI mode follows the notes you play instead.");
    addAndMakeVisible(rootBox);
    rootAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "rootNote", rootBox);
    rootLabel.setText("KEY", juce::dontSendNotification);
    rootLabel.setTooltip(rootBox.getTooltip());
    rootLabel.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(rootLabel);

    scaleBox.addItemList({ "Chromatic", "Major", "Minor" }, 1);
    scaleBox.setComponentID("scaleType");
    scaleBox.setTooltip("The note family used by Manual and Auto. Major and Minor keep harmonies in key; Chromatic uses fixed intervals, or fifths and octaves in Auto.");
    addAndMakeVisible(scaleBox);
    scaleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "scaleType", scaleBox);
    scaleLabel.setText("SCALE", juce::dontSendNotification);
    scaleLabel.setTooltip(scaleBox.getTooltip());
    scaleLabel.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(scaleLabel);

    setupKnob(trackingKnob, "tracking", "TRACKING");
    setupKnob(glideKnob, "glide", "TRANSITION");
    lockKnob(trackingKnob, "TRACKING · 100%", "Tracking is fixed at 100% for MIRROR's stable quality path.");
    lockKnob(glideKnob, "TRANSITION · 100%", "Transition is fixed at 100% for MIRROR's stable quality path.");

    freezeButton.setButtonText("FREEZE");
    freezeButton.setTooltip("Holds the current harmony while the audio continues. In Auto, the chosen chord stops updating; in Manual, the pitch-correction decision is held. It does not freeze the audio itself.");
    freezeButton.setColour(juce::ToggleButton::tickColourId, kAccent);
    freezeButton.setColour(juce::ToggleButton::textColourId, kTextDim);
    addAndMakeVisible(freezeButton);
    freezeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.apvts, "freeze", freezeButton);

    // --- MIDI HARMONY (shown only in MIDI mode) ---
    setupKnob(midiVelocityKnob, "midiVelocity", "VELOCITY");
    midiVelocityKnob.slider.textFromValueFunction = [] (double value)
    {
        return juce::String(juce::roundToInt(juce::jlimit(0.0, 1.0, value) * 100.0)) + "%";
    };
    midiVelocityKnob.slider.setTooltip("How much MIDI note velocity changes the harmony level.");
    midiVelocityKnob.label.setTooltip(midiVelocityKnob.slider.getTooltip());

    midiVoicingBox.addItemList({ "Close", "Open", "Wide" }, 1);
    addAndMakeVisible(midiVoicingBox);
    midiVoicingAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "midiVoicing", midiVoicingBox);
    midiVoicingBox.setTooltip("Close keeps the played register; Open spreads the chord using a drop-2 layout; Wide separates the lower and upper notes by octaves. Extra voices repeat chord tones.");
    midiVoicingLabel.setText("VOICING", juce::dontSendNotification);
    midiVoicingLabel.setTooltip(midiVoicingBox.getTooltip());
    midiVoicingLabel.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(midiVoicingLabel);

    midiInversionBox.addItemList({ "Auto", "Root", "1st", "2nd", "3rd" }, 1);
    addAndMakeVisible(midiInversionBox);
    midiInversionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "midiInversion", midiInversionBox);
    midiInversionBox.setTooltip("Choose the MIDI chord inversion, or let Auto minimise voice movement.");
    midiInversionLabel.setText("INVERSION", juce::dontSendNotification);
    midiInversionLabel.setTooltip(midiInversionBox.getTooltip());
    midiInversionLabel.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(midiInversionLabel);

    midiTimingBox.addItemList({ "Live", "Aligned" }, 1);
    addAndMakeVisible(midiTimingBox);
    midiTimingAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "midiTiming", midiTimingBox);
    midiTimingBox.setTooltip("Live responds at the incoming MIDI sample. Aligned delays chord changes to the processed vocal.");
    midiTimingLabel.setText("MIDI TIMING", juce::dontSendNotification);
    midiTimingLabel.setTooltip(midiTimingBox.getTooltip());
    midiTimingLabel.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(midiTimingLabel);

    // --- DRY VOICE ---
    drySectionLabel.setText("DRY VOICE", juce::dontSendNotification);
    drySectionLabel.setColour(juce::Label::textColourId, kAccentDim);
    drySectionLabel.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    addAndMakeVisible(drySectionLabel);

    setupKnob(dryLevelKnob, "dry", "LEVEL");
    setupKnob(dryPanKnob, "dryPan", "PAN");
    setupKnob(dryFormantKnob, "dryFormant", "FORMANT");
    setupKnob(dryPitchKnob, "dryPitch", "PITCH");
    setupKnob(dryWidthKnob, "dryWidth", "WIDTH");

    // --- HARMONY (fane 2) ---
    harmonySectionLabel.setText("HARMONY", juce::dontSendNotification);
    harmonySectionLabel.setColour(juce::Label::textColourId, kAccentDim);
    harmonySectionLabel.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    addAndMakeVisible(harmonySectionLabel);

    advancedButton.setButtonText("ADVANCED");
    advancedButton.setTooltip("Shows each harmony's fine tuning, filtering, warmth, delay and vibrato controls.");
    advancedButton.setClickingTogglesState(true);
    advancedButton.setColour(juce::TextButton::buttonOnColourId, kAccent);
    advancedButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff382d25));
    advancedButton.onClick = [this]
    {
        showAdvanced = advancedButton.getToggleState();
        showPage(currentPage);
    };
    addAndMakeVisible(advancedButton);

    for (int i = 0; i < kNumHarmonyVoices; ++i)
        setupVoiceColumn(voiceColumns[(size_t) i], i);

    // --- CHARACTER ---
    characterSectionLabel.setText("CHARACTER", juce::dontSendNotification);
    characterSectionLabel.setColour(juce::Label::textColourId, kAccentDim);
    characterSectionLabel.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    addAndMakeVisible(characterSectionLabel);

    setupKnob(humanizeKnob, "humanize", "HUMANIZE");
    setupKnob(characterKnob, "character", "VOICE COLOUR");
    setupKnob(spreadKnob, "spread", "WIDTH");

    // --- AMBIENCE + MIX ---
    ambienceSectionLabel.setText("AMBIENCE", juce::dontSendNotification);
    ambienceSectionLabel.setColour(juce::Label::textColourId, kAccentDim);
    ambienceSectionLabel.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    addAndMakeVisible(ambienceSectionLabel);
    setupKnob(ambienceKnob, "ambience", "SPACE");

    mixSectionLabel.setText("MIX", juce::dontSendNotification);
    mixSectionLabel.setColour(juce::Label::textColourId, kAccentDim);
    mixSectionLabel.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    addAndMakeVisible(mixSectionLabel);
    setupKnob(harmonyMixKnob, "harmonyMix", "HARMONY MIX");
    harmonyMixKnob.slider.setSliderStyle(juce::Slider::LinearHorizontal);
    harmonyMixKnob.slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 26);
    harmonyMixKnob.slider.setTooltip("One level for all four harmonies, including their ambience. Lead level stays unchanged. 100% preserves the original balance.");
    harmonyMixKnob.label.setTooltip(harmonyMixKnob.slider.getTooltip());
    setupKnob(globalSaturationKnob, "globalSaturation", "WARMTH");
    setupKnob(outputGainKnob, "outputGain", "OUTPUT");
    outputGainKnob.slider.setTooltip("Final output trim after colour, before the safety limiter.");
    outputGainKnob.label.setTooltip(outputGainKnob.slider.getTooltip());

    statusLabel.setColour(juce::Label::textColourId, kTextDim);
    statusLabel.setFont(juce::Font(juce::FontOptions(11.0f)));
    addAndMakeVisible(statusLabel);
    pageHintLabel.setColour(juce::Label::textColourId, kTextDim);
    pageHintLabel.setFont(juce::Font(juce::FontOptions(11.0f)));
    addAndMakeVisible(pageHintLabel);
    mixHintLabel.setText("All four voices. Your lead stays unchanged.", juce::dontSendNotification);
    mixHintLabel.setColour(juce::Label::textColourId, kTextDim);
    mixHintLabel.setFont(juce::Font(juce::FontOptions(11.0f)));
    addAndMakeVisible(mixHintLabel);
    controlHelpLabel.setText("Hover a control or its name to see what it does.", juce::dontSendNotification);
    controlHelpLabel.setComponentID("controlHelp");
    controlHelpLabel.setColour(juce::Label::textColourId, kTextDim);
    controlHelpLabel.setFont(juce::Font(juce::FontOptions(10.5f)));
    controlHelpLabel.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(controlHelpLabel);
    diagnosticsButton.setComponentID("copyDiagnostics");
    diagnosticsButton.setTooltip("Copies the build, sound version, audio setup and current controls to your clipboard for a useful test report.");
    diagnosticsButton.onClick = [this]
    {
        juce::SystemClipboard::copyTextToClipboard(getDiagnosticSummary());
        diagnosticsCopiedUntilMs = juce::Time::getMillisecondCounterHiRes() + 2500.0;
        controlHelpLabel.setText("Plugin info copied. Paste it with your test notes.", juce::dontSendNotification);
    };
    addAndMakeVisible(diagnosticsButton);
    helpButton.setTooltip("Quick start and keyboard controls");
    helpButton.onClick = [this]
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "MIRROR · Quick start",
            "MANUAL: choose Key / Scale, then Harmony intervals. MIDI: route notes from your DAW; played notes set the harmony.\n\n"
            "AUTO: choose Key / Scale and sing or play. Response controls how quickly the harmony follows, without changing audio latency.\n\n"
            "HARMONY MIX balances all harmonies together. Lead Level stays independent. ADVANCED opens individual tone, delay and modulation controls.\n\n"
            "WARMTH colours the whole mix. VOICE COLOUR, HUMANIZE, WIDTH and SPACE shape the harmonies. Hover any control or its name for a plain-language explanation.\n\n"
            "SOUND VERSION: Classic keeps previous MIDI and ensemble behavior; Enhanced enables the latest quality updates. Both receive shared pitch-mark and alignment fixes. Presets keep your choice.\n\n"
            "Double-click to reset. Click a value to type. Tab selects controls; arrow keys adjust sliders. COPY INFO copies the build and settings for test notes.\n\n"
            "Development candidate · " + juce::String(MirrorBuildInfo::version) + " / " + MirrorBuildInfo::build,
            "Got it", this);
    };
    addAndMakeVisible(helpButton);
    setSize(840, 640);
    startTimerHz(20);

    mainPageButton.setToggleState(true, juce::dontSendNotification);
    modeAttachment = std::make_unique<juce::ParameterAttachment>(
        *audioProcessor.apvts.getParameter("mode"), [this](float) { syncModeSelection(); }, nullptr);
    autoHarmonyAttachment = std::make_unique<juce::ParameterAttachment>(
        *audioProcessor.apvts.getParameter("autoHarmony"), [this](float) { syncModeSelection(); }, nullptr);
    modeAttachment->sendInitialUpdate();
    autoHarmonyAttachment->sendInitialUpdate();
    syncModeSelection();
    showPage(0);
}

void MirrorAudioProcessorEditor::syncModeSelection()
{
    // ParameterAttachment can notify before APVTS's raw-value cache listener.
    // Read the parameter itself so host automation never displays an old mode.
    const bool midi = audioProcessor.apvts.getParameter("mode")->getValue() > 0.5f;
    const bool automatic = !midi && audioProcessor.apvts.getParameter("autoHarmony")->getValue() > 0.5f;
    modeBox.setSelectedId(midi ? kMidiModeItemId : (automatic ? kAutoModeItemId : 1), juce::dontSendNotification);
    updateModeDependentControls();
    resized();
    repaint();
}

MirrorAudioProcessorEditor::~MirrorAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

juce::String MirrorAudioProcessorEditor::getDiagnosticSummary() const
{
    const auto value = [this](const juce::String& id)
    {
        if (const auto* parameter = audioProcessor.apvts.getParameter(id))
            return parameter->getCurrentValueAsText();
        return juce::String("unavailable");
    };
    const bool midi = audioProcessor.apvts.getParameter("mode")->getValue() > 0.5f;
    const bool automatic = !midi
        && audioProcessor.apvts.getParameter("autoHarmony")->getValue() > 0.5f;
    juce::String info = "MIRROR " + juce::String(MirrorBuildInfo::version)
        + "\nBuild: " + MirrorBuildInfo::build + "\nSource revision: " + MirrorBuildInfo::revision
        + "\nSound version: " + value("qualityRevision")
        + "\nPitch engine: " + value("engineQuality")
        + "\nMode: " + (midi ? "MIDI" : (automatic ? "Auto" : "Manual"))
        + "\nSource: " + value("inputProfile")
        + "\nSample rate: " + juce::String(audioProcessor.getSampleRate(), 0) + " Hz"
        + "\nConfigured block size: " + juce::String(audioProcessor.getBlockSize()) + " samples"
        + "\nReported latency: " + juce::String(audioProcessor.getLatencySamples()) + " samples"
        + "\nLimiter reduction (last block): "
            + juce::String(audioProcessor.currentLimiterReductionDb.load(std::memory_order_relaxed), 1) + " dB"
        + "\nSleeping harmony readers: "
            + juce::String(audioProcessor.currentSleepingVoiceCount.load(std::memory_order_relaxed))
        + "\nOS: " + juce::SystemStats::getOperatingSystemName();
    for (const auto* id : { "rootNote", "scaleType", "vocalRange", "harmonyStyle",
                           "autoVoicing", "autoMotion", "midiVoicing", "midiInversion", "midiTiming",
                           "midiVelocity", "freeze", "dry", "dryPitch", "dryPan", "dryWidth", "dryFormant",
                           "humanize", "character",
                           "spread", "ambience", "globalSaturation", "harmonyMix", "outputGain" })
        info += "\n" + juce::String(id) + ": " + value(id);
    for (int voice = 1; voice <= kNumHarmonyVoices; ++voice)
    {
        const auto suffix = juce::String(voice);
        info += "\nVoice " + suffix + ": ";
        for (const auto* id : { "voiceEnable", "voiceSolo", "voiceInterval", "voiceLevel", "voicePan",
                               "voiceFormant", "voiceFineTune", "voiceTone", "voiceSaturation",
                               "voiceMicroDelay", "voiceVibrato", "voiceVibratoRate" })
            info += juce::String(id) + "=" + value(juce::String(id) + suffix) + "; ";
    }
    return info;
}

void MirrorAudioProcessorEditor::setupKnob(KnobWithLabel& k, const juce::String& paramId, const juce::String& labelText)
{
    k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 50, 14);
    k.slider.setColour(juce::Slider::rotarySliderFillColourId, kAccent);
    k.slider.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff262b36));
    k.slider.setColour(juce::Slider::thumbColourId, kText);
    addAndMakeVisible(k.slider);

    k.label.setText(labelText, juce::dontSendNotification);
    k.label.setJustificationType(juce::Justification::centred);
    k.label.setColour(juce::Label::textColourId, kTextDim);
    k.label.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::plain)));
    addAndMakeVisible(k.label);

    // Master balance and performance controls are independent of the patch.
    if (paramId != "harmonyMix" && paramId != "outputGain" && paramId != "midiVelocity")
        k.slider.onValueChange = [this] { markPresetAsCustom(); };

    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, paramId, k.slider);
    configureValueDisplay(k.slider, paramId);
    k.slider.setTitle(labelText);
    k.label.setComponentID(paramId + "Label");
    k.label.setTooltip(k.slider.getTooltip());
}

void MirrorAudioProcessorEditor::lockKnob(KnobWithLabel& k, const juce::String& lockedLabel,
                                          const juce::String& helpText)
{
    // The processor deliberately ignores these legacy values and runs each
    // stage at unity. Detaching avoids displaying an old automation value as
    // if it were still actionable, while preserving the APVTS parameter for
    // compatibility with existing sessions.
    k.attachment.reset();
    k.slider.setValue(1.0, juce::dontSendNotification);
    k.slider.textFromValueFunction = [] (double) { return "100%"; };
    k.slider.valueFromTextFunction = [] (const juce::String&) { return 1.0; };
    k.slider.setTextBoxIsEditable(false);
    k.slider.setEnabled(false);
    k.slider.setAlpha(0.72f);
    k.slider.setTooltip(helpText);

    k.label.setText(lockedLabel, juce::dontSendNotification);
    k.label.setAlpha(0.82f);
    k.label.setTooltip(helpText);
}

void MirrorAudioProcessorEditor::markPresetAsCustom()
{
    if (isApplyingPreset || presetBox.getSelectedId() == kPresetCustomId)
        return;

    presetBox.setSelectedId(kPresetCustomId, juce::dontSendNotification);
}

void MirrorAudioProcessorEditor::updateModeDependentControls()
{
    const bool showMain = currentPage == 0;
    const bool isMidi = modeBox.getSelectedId() == kMidiModeItemId;
    const bool isAuto = modeBox.getSelectedId() == kAutoModeItemId;
    const bool instruments = inputProfileBox.getSelectedId() == 2;
    const bool showManualInput = !isMidi;
    const bool showMidiInput = showMain && isMidi;

    // Key/Scale are deliberately preserved when a preset changes, but MIDI
    // voices are driven by played notes rather than that Manual-only context.
    rootBox.setVisible(showManualInput);
    rootLabel.setVisible(showManualInput);
    scaleBox.setVisible(showManualInput);
    scaleLabel.setVisible(showManualInput);
    trackingKnob.slider.setVisible(false);
    trackingKnob.label.setVisible(false);
    glideKnob.slider.setVisible(false);
    glideKnob.label.setVisible(false);
    freezeButton.setVisible(showMain && !isMidi);
    freezeButton.setEnabled(showManualInput);

    midiVelocityKnob.slider.setVisible(showMidiInput);
    midiVelocityKnob.label.setVisible(showMidiInput);
    midiVoicingBox.setVisible(showMidiInput);
    midiVoicingLabel.setVisible(showMidiInput);
    midiInversionBox.setVisible(showMidiInput);
    midiInversionLabel.setVisible(showMidiInput);
    midiTimingBox.setVisible(showMidiInput);
    midiTimingLabel.setVisible(showMidiInput);
    autoVoicingBox.setVisible(showMain && isAuto);
    autoVoicingLabel.setVisible(showMain && isAuto);
    autoMotionBox.setVisible(showMain && isAuto);
    autoMotionLabel.setVisible(showMain && isAuto);
    autoHintLabel.setVisible(showMain && isAuto);
    vocalRangeBox.setEnabled(!instruments);
    vocalRangeBox.setVisible(showMain && !instruments);
    instrumentRangeValue.setVisible(showMain && instruments);
    vocalRangeLabel.setText(instruments ? "INSTRUMENT RANGE" : "TRACKING RANGE", juce::dontSendNotification);


    inputSectionLabel.setVisible(false);
    for (auto& voice : voiceColumns)
    {
        voice.intervalBox.setEnabled(!isMidi && !isAuto);
        voice.intervalBox.setVisible(currentPage == 1 && !isMidi && !isAuto);
        voice.targetNoteLabel.setVisible(currentPage == 1);
        voice.intervalBox.setTooltip("Harmony interval relative to the lead and selected scale.");
    }
    pageHintLabel.setText(currentPage == 0
        ? (isAuto ? "Choose your key. Let the harmony move around you."
                  : (instruments ? "One instrument. Four new colours. Keep the expression." : "Shape the lead, build the ensemble, then blend."))
        : (isAuto ? "Auto chooses the notes. You shape their character." : (isMidi ? "MIDI notes set the harmony. Shape each voice below." : "Choose intervals, balance the voices, then explore Advanced.")),
        juce::dontSendNotification);
}

void MirrorAudioProcessorEditor::setupVoiceColumn(VoiceColumn& c, int voiceIndex)
{
    juce::String idx(voiceIndex + 1);

    c.title.setText("VOICE " + idx, juce::dontSendNotification);
    c.title.setJustificationType(juce::Justification::centred);
    c.title.setColour(juce::Label::textColourId, kText);
    c.title.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    addAndMakeVisible(c.title);
    c.targetNoteLabel.setColour(juce::Label::textColourId, kAccent);
    c.targetNoteLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    c.targetNoteLabel.setJustificationType(juce::Justification::centred);
    c.targetNoteLabel.setComponentID("voiceTarget" + idx);
    addAndMakeVisible(c.targetNoteLabel);

    c.enableButton.setButtonText("ON");
    c.enableButton.setTooltip("Turns this harmony voice on or off. The other voices and your lead keep their own settings.");
    c.enableButton.setColour(juce::ToggleButton::tickColourId, kAccent);
    c.enableButton.setColour(juce::ToggleButton::textColourId, kTextDim);
    addAndMakeVisible(c.enableButton);
    c.enableAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.apvts, "voiceEnable" + idx, c.enableButton);
    c.enableButton.onClick = [this] { markPresetAsCustom(); };

    c.soloButton.setButtonText("SOLO");
    c.soloButton.setTooltip("Hear only the soloed harmony voices, together with your lead. The voice must also be switched on.");
    c.soloButton.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xffffd479));
    c.soloButton.setColour(juce::ToggleButton::textColourId, kTextDim);
    addAndMakeVisible(c.soloButton);
    c.soloAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.apvts, "voiceSolo" + idx, c.soloButton);
    c.soloButton.onClick = [this] { markPresetAsCustom(); };

    c.intervalBox.addItemList(getIntervalNames(), 1);
    c.intervalBox.setComponentID("voiceInterval" + idx);
    addAndMakeVisible(c.intervalBox);
    c.intervalAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "voiceInterval" + idx, c.intervalBox);
    c.intervalBox.onChange = [this] { markPresetAsCustom(); };

    auto setupSmallKnob = [this](juce::Slider& s, juce::Label& lbl, const juce::String& text, juce::Colour colour)
    {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 40, 12);
        s.setColour(juce::Slider::rotarySliderFillColourId, colour);
        s.setColour(juce::Slider::thumbColourId, kText);
        addAndMakeVisible(s);

        lbl.setText(text, juce::dontSendNotification);
        lbl.setJustificationType(juce::Justification::centred);
        lbl.setColour(juce::Label::textColourId, kTextDim);
        lbl.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::plain)));
        addAndMakeVisible(lbl);

        s.onValueChange = [this] { markPresetAsCustom(); };

    };

    setupSmallKnob(c.levelSlider, c.levelLabel, "LEVEL", kAccent);
    setupSmallKnob(c.panSlider, c.panLabel, "PAN", kAccent);
    setupSmallKnob(c.formantSlider, c.formantLabel, "FORMANT", kAccent);
    setupSmallKnob(c.fineTuneSlider, c.fineTuneLabel, "FINE", kAccentDim);
    setupSmallKnob(c.toneSlider, c.toneLabel, "TONE", kAccentDim);
    setupSmallKnob(c.saturationSlider, c.saturationLabel, "SAT", kAccentDim);
    setupSmallKnob(c.microDelaySlider, c.microDelayLabel, "DELAY", kAccentDim);
    setupSmallKnob(c.vibratoSlider, c.vibratoLabel, "VIBRATO", kAccentDim);
    setupSmallKnob(c.vibratoRateSlider, c.vibratoRateLabel, "VIB RATE", kAccentDim);

    c.levelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "voiceLevel" + idx, c.levelSlider);
    c.panAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "voicePan" + idx, c.panSlider);
    c.formantAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "voiceFormant" + idx, c.formantSlider);
    c.fineTuneAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "voiceFineTune" + idx, c.fineTuneSlider);
    c.toneAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "voiceTone" + idx, c.toneSlider);
    c.saturationAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "voiceSaturation" + idx, c.saturationSlider);
    c.microDelayAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "voiceMicroDelay" + idx, c.microDelaySlider);
    c.vibratoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "voiceVibrato" + idx, c.vibratoSlider);
    c.vibratoRateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "voiceVibratoRate" + idx, c.vibratoRateSlider);
    configureValueDisplay(c.levelSlider, "voiceLevel" + idx);
    configureValueDisplay(c.panSlider, "voicePan" + idx);
    configureValueDisplay(c.formantSlider, "voiceFormant" + idx);
    configureValueDisplay(c.fineTuneSlider, "voiceFineTune" + idx);
    configureValueDisplay(c.toneSlider, "voiceTone" + idx);
    configureValueDisplay(c.saturationSlider, "voiceSaturation" + idx);
    configureValueDisplay(c.microDelaySlider, "voiceMicroDelay" + idx);
    configureValueDisplay(c.vibratoSlider, "voiceVibrato" + idx);
    configureValueDisplay(c.vibratoRateSlider, "voiceVibratoRate" + idx);
    for (auto pair : { std::make_pair(&c.levelSlider, &c.levelLabel),
                       std::make_pair(&c.panSlider, &c.panLabel),
                       std::make_pair(&c.formantSlider, &c.formantLabel),
                       std::make_pair(&c.fineTuneSlider, &c.fineTuneLabel),
                       std::make_pair(&c.toneSlider, &c.toneLabel),
                       std::make_pair(&c.saturationSlider, &c.saturationLabel),
                       std::make_pair(&c.microDelaySlider, &c.microDelayLabel),
                       std::make_pair(&c.vibratoSlider, &c.vibratoLabel),
                       std::make_pair(&c.vibratoRateSlider, &c.vibratoRateLabel) })
        pair.second->setTooltip(pair.first->getTooltip());
}

void MirrorAudioProcessorEditor::showPage(int pageIndex)
{
    currentPage = pageIndex;
    bool showMain = (pageIndex == 0);
    bool showHarmony = (pageIndex == 1);

    for (juce::Component* c : { (juce::Component*) &modeBox, (juce::Component*) &vocalRangeBox,
                     (juce::Component*) &harmonyStyleBox, (juce::Component*) &rootBox,
                     (juce::Component*) &scaleBox, (juce::Component*) &trackingKnob.slider,
                     (juce::Component*) &glideKnob.slider, (juce::Component*) &dryLevelKnob.slider,
                     (juce::Component*) &dryPanKnob.slider, (juce::Component*) &dryFormantKnob.slider,
                     (juce::Component*) &dryPitchKnob.slider, (juce::Component*) &dryWidthKnob.slider,
                     (juce::Component*) &humanizeKnob.slider, (juce::Component*) &characterKnob.slider,
                     (juce::Component*) &spreadKnob.slider, (juce::Component*) &ambienceKnob.slider,
                     (juce::Component*) &harmonyMixKnob.slider, (juce::Component*) &globalSaturationKnob.slider,
                     (juce::Component*) &outputGainKnob.slider, (juce::Component*) &midiVelocityKnob.slider,
                     (juce::Component*) &midiVoicingBox, (juce::Component*) &midiInversionBox,
                     (juce::Component*) &midiTimingBox })
        c->setVisible(showMain);

    for (auto* l : { &modeLabel, &vocalRangeLabel, &harmonyStyleLabel, &inputSectionLabel, &rootLabel, &scaleLabel,
                     &trackingKnob.label, &glideKnob.label, &drySectionLabel, &dryLevelKnob.label,
                     &dryPanKnob.label, &dryFormantKnob.label, &dryPitchKnob.label, &dryWidthKnob.label,
                     &characterSectionLabel, &humanizeKnob.label, &characterKnob.label, &spreadKnob.label,
                     &ambienceSectionLabel, &ambienceKnob.label,
                     &mixSectionLabel, &harmonyMixKnob.label, &globalSaturationKnob.label, &outputGainKnob.label,
                     &midiVelocityKnob.label, &midiVoicingLabel, &midiInversionLabel, &midiTimingLabel })
        l->setVisible(showMain);
    freezeButton.setVisible(showMain);

    harmonySectionLabel.setVisible(showHarmony);
    advancedButton.setVisible(showHarmony);
    for (auto& c : voiceColumns)
    {
        c.title.setVisible(showHarmony);
        c.enableButton.setVisible(showHarmony);
        c.soloButton.setVisible(showHarmony);
        c.intervalBox.setVisible(showHarmony);
        c.levelSlider.setVisible(showHarmony); c.levelLabel.setVisible(showHarmony);
        c.panSlider.setVisible(showHarmony); c.panLabel.setVisible(showHarmony);
        c.formantSlider.setVisible(showHarmony); c.formantLabel.setVisible(showHarmony);
        c.fineTuneSlider.setVisible(showHarmony && showAdvanced); c.fineTuneLabel.setVisible(showHarmony && showAdvanced);
        c.toneSlider.setVisible(showHarmony && showAdvanced); c.toneLabel.setVisible(showHarmony && showAdvanced);
        c.saturationSlider.setVisible(showHarmony && showAdvanced); c.saturationLabel.setVisible(showHarmony && showAdvanced);
        c.microDelaySlider.setVisible(showHarmony && showAdvanced); c.microDelayLabel.setVisible(showHarmony && showAdvanced);
        c.vibratoSlider.setVisible(showHarmony && showAdvanced); c.vibratoLabel.setVisible(showHarmony && showAdvanced);
        c.vibratoRateSlider.setVisible(showHarmony && showAdvanced); c.vibratoRateLabel.setVisible(showHarmony && showAdvanced);
    }


    // Navigation, musical context and master balance never disappear.
    modeBox.setVisible(true); modeLabel.setVisible(true);
    harmonyMixKnob.slider.setVisible(true); harmonyMixKnob.label.setVisible(true);
    outputGainKnob.slider.setVisible(true); outputGainKnob.label.setVisible(true);
    mixSectionLabel.setVisible(false);
    engineQualityBox.setVisible(showMain);
    engineQualityLabel.setVisible(showMain);
    qualityRevisionBox.setVisible(showMain);
    qualityRevisionLabel.setVisible(showMain);
    mainPageButton.setToggleState(showMain, juce::dontSendNotification);
    harmonyPageButton.setToggleState(showHarmony, juce::dontSendNotification);
    updateModeDependentControls();
    resized();
    repaint();
}

void MirrorAudioProcessorEditor::applyPreset(int presetIndex)
{
    if (presetIndex < 1 || presetIndex > static_cast<int>(std::size(factoryPresets)))
    {
        presetBox.setSelectedId(kPresetCustomId, juce::dontSendNotification);
        return;
    }
    const auto& preset = factoryPresets[presetIndex - 1];
    const juce::ScopedValueSetter<bool> applyingPreset(isApplyingPreset, true);
    auto set = [&](const juce::String& id, float value)
    {
        if (auto* p = audioProcessor.apvts.getParameter(id))
        {
            const float normalised = p->convertTo0to1(value);
            if (p->getValue() == normalised)
                return;
            p->beginChangeGesture();
            p->setValueNotifyingHost(normalised);
            p->endChangeGesture();
        }
    };

    // Only recall texture. Preserve the song, performance and master controls.
    set("dryPan", 0.0f); set("dryFormant", 0.0f); set("dryPitch", 0.0f); set("dryWidth", 0.5f);
    set("harmony", 1.0f); set("tracking", 1.0f); set("glide", 1.0f);
    set("globalSaturation", preset.saturation);
    set("harmonyStyle", static_cast<float>(preset.style));
    set("humanize", preset.humanize);
    set("character", preset.character);
    set("spread", preset.spread);
    set("ambience", preset.ambience);
    set("dry", preset.dry);
    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        const auto& v = preset.voices[i];
        const juce::String idx(i + 1);
        set("voiceEnable" + idx, v.enabled ? 1.0f : 0.0f);
        set("voiceSolo" + idx, 0.0f);
        set("voiceInterval" + idx, static_cast<float>(v.interval));
        set("voiceLevel" + idx, v.level);
        set("voicePan" + idx, v.pan);
        set("voiceFormant" + idx, v.formant);
        set("voiceFineTune" + idx, v.cents);
        set("voiceTone" + idx, v.tone);
        set("voiceSaturation" + idx, v.saturation);
        set("voiceMicroDelay" + idx, v.delayMs);
        set("voiceVibrato" + idx, v.vibrato);
        set("voiceVibratoRate" + idx, v.rate);
    }
}

void MirrorAudioProcessorEditor::configureValueDisplay(juce::Slider& slider, const juce::String& id)
{
    slider.setComponentID(id);
    slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                               juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 17);
    slider.setWantsKeyboardFocus(true);
    slider.setScrollWheelEnabled(false); // Trackpad navigation must not change a mix.
    if (auto* parameter = audioProcessor.apvts.getParameter(id))
    {
        slider.setTitle(parameter->getName(100));
        slider.setDoubleClickReturnValue(true, parameter->convertFrom0to1(parameter->getDefaultValue()));
    }
    const bool level = id == "dry" || id.startsWith("voiceLevel");
    const bool pan = id == "dryPan" || id.startsWith("voicePan");
    const bool cents = id.startsWith("voiceFineTune");
    const bool pitch = id == "dryPitch";
    const bool delay = id.startsWith("voiceMicroDelay");
    const bool rate = id.startsWith("voiceVibratoRate");
    const bool width = id == "dryWidth";
    const bool db = id == "outputGain";
    const bool bipolar = slider.getMinimum() < 0 && !pan && !pitch && !cents && !db;
    const int voiceIndex = rate ? juce::jmax(0, id.getTrailingIntValue()-1) : 0;
    if (width) slider.getProperties().set("centre", 0.5f);
    slider.textFromValueFunction = [=](double value) -> juce::String
    {
        if (level) return value <= 0 ? "Off" : juce::String(juce::Decibels::gainToDecibels(value), 1) + " dB";
        if (db) return juce::String(value, 1) + " dB";
        if (pan) return std::abs(value) < 0.005 ? "Centre" : juce::String(value < 0 ? "L " : "R ") + juce::String(juce::roundToInt(std::abs(value)*100));
        if (cents) return juce::String(value > 0 ? "+" : "") + juce::String(value, 1) + " ct";
        if (pitch) return juce::String(value > 0 ? "+" : "") + juce::String(value, 1) + " st";
        if (delay) return juce::String(value, 1) + " ms";
        if (rate) return juce::String(3.0 + 4.2*value + voiceIndex*0.12, 1) + " Hz";
        return juce::String(bipolar && value > 0 ? "+" : "") + juce::String(juce::roundToInt(value*(width ? 200 : 100))) + "%";
    };
    const juce::String unit = level || db ? "dB" : cents ? "ct" : pitch ? "st"
                            : delay ? "ms" : rate ? "Hz" : "%";
    slider.valueFromTextFunction = [=, &slider](const juce::String& text) -> double
    {
        auto cleaned = text.trim().replaceCharacter(',', '.').replaceCharacter(0x2212, '-');
        if (level && cleaned.equalsIgnoreCase("Off")) return 0.0;
        if (pan && (cleaned.equalsIgnoreCase("Centre") || cleaned.equalsIgnoreCase("Center"))) return 0.0;
        const bool left = pan && cleaned.startsWithIgnoreCase("L");
        const bool right = pan && cleaned.startsWithIgnoreCase("R");
        if (left || right) cleaned = cleaned.substring(1).trimStart();
        if (cleaned.endsWithIgnoreCase(unit)) cleaned = cleaned.dropLastCharacters(unit.length()).trimEnd();

        // Validate the entire number. Stripping non-digits turned "2,5" into
        // 25 and converted an empty Level field into an unexpected 0 dB.
        const bool negative = cleaned.startsWithChar('-');
        if (negative || cleaned.startsWithChar('+')) cleaned = cleaned.substring(1);
        if (!cleaned.containsAnyOf("0123456789") || !cleaned.containsOnly("0123456789.")
            || cleaned.indexOfChar('.') != cleaned.lastIndexOfChar('.') || (right && negative))
            return slider.getValue();
        const double number = (negative || left ? -1.0 : 1.0) * cleaned.getDoubleValue();
        if (!std::isfinite(number)) return slider.getValue();
        if (level) return juce::Decibels::decibelsToGain(juce::jmin(number, 0.0));
        if (pan) return number * 0.01;
        if (rate) return (number - 3.0 - voiceIndex*0.12) / 4.2;
        if (db || cents || pitch || delay) return number;
        return number / (width ? 200.0 : 100.0);
    };
    juce::String help = "Drag to adjust. Double-click to restore the default. Click the value to type.";
    if (id.containsIgnoreCase("formant")) help = "Gentle vocal body / brightness shaping. Not independent formant resynthesis. " + help;
    if (id.containsIgnoreCase("tone")) help = "Higher values darken and filter the harmony so the lead stays clear. " + help;
    if (delay) help = "Fixed micro-delay for this voice, in milliseconds. " + help;
    if (id == "globalSaturation") help = "Adds gentle warmth to the whole mix, including your lead. This is saturation, not a compressor; higher values add more colour. " + help;
    if (id == "character") help = "Gives the harmony voices small differences in tone, warmth and stereo position. Higher values add tonal contrast; the lead is unchanged. " + help;
    if (id == "humanize") help = "Adds gentle pitch and level drift to the harmonies. Higher values sound less uniform; this is not vibrato or a timing delay. " + help;
    if (id == "spread") help = "Moves harmony voices closer together or further apart in stereo. Voices panned to the centre stay centred; no extra voices are added. " + help;
    if (id == "ambience") help = "Adds short stereo reflections around the harmonies. This is a small sense of space, not a long reverb; the lead is unchanged. " + help;
    if (id == "dry") help = "Sets the level of your lead voice. Off leaves only the generated harmonies. " + help;
    if (id == "dryPan") help = "Moves your lead voice left or right. " + help;
    if (id == "dryPitch") help = "Shifts the lead voice in semitones. Zero leaves its pitch unchanged. " + help;
    if (id == "dryWidth") help = "Changes the stereo width of your lead voice. Mono input stays mono; this does not create extra voices. " + help;
    if (id.startsWith("voiceLevel")) help = "Sets the level of this harmony voice before Harmony Mix. " + help;
    if (id.startsWith("voicePan")) help = "Places this harmony voice left or right. The main Width control scales that position. " + help;
    if (cents) help = "Offsets this harmony by a few cents for gentle detuning. Zero keeps its assigned pitch. " + help;
    if (id.startsWith("voiceSaturation")) help = "Adds warm saturation to this harmony voice only. Zero leaves this stage clean. " + help;
    if (id.startsWith("voiceVibrato") && !rate) help = "Adds regular pitch wobble to this harmony voice. This is separate from Humanize's irregular drift. " + help;
    if (rate) help = "Sets how quickly this voice's vibrato wobbles. It is audible only when Vibrato is above zero. " + help;
    slider.setTooltip(help);
    slider.updateText();
}

void MirrorAudioProcessorEditor::updateContextHelp()
{
    if (juce::Time::getMillisecondCounterHiRes() < diagnosticsCopiedUntilMs)
    {
        controlHelpLabel.setText("Plugin info copied. Paste it with your test notes.", juce::dontSendNotification);
        return;
    }
    // Message-thread UI only. Walking up covers a slider's editable value
    // field as well as the control itself; labels carry the same explanation.
    const auto summaryFor = [this](juce::Component* c) -> juce::String
    {
        if (c == nullptr || !isParentOf(c)) return {};
        for (; c != nullptr && c != this; c = c->getParentComponent())
            if (auto* client = dynamic_cast<juce::TooltipClient*>(c))
            {
                const auto help = client->getTooltip();
                if (help.isNotEmpty()) return help.upToFirstOccurrenceOf(". ", false, false);
            }
        return {};
    };
    auto text = summaryFor(juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse());
    if (text.isEmpty()) text = summaryFor(juce::Component::getCurrentlyFocusedComponent());
    if (text.isEmpty()) text = "Hover a control or its name to see what it does.";
    controlHelpLabel.setText(text, juce::dontSendNotification);
}

void MirrorAudioProcessorEditor::timerCallback()
{
    updateContextHelp();
    const bool midi = modeBox.getSelectedId() == kMidiModeItemId;
    const bool automatic = modeBox.getSelectedId() == kAutoModeItemId;
    const float confidence = audioProcessor.currentConfidence.load(std::memory_order_relaxed);
    const int notes = audioProcessor.currentHeldNoteCount.load(std::memory_order_relaxed);
    const float frequency = audioProcessor.currentDetectedFreq.load(std::memory_order_relaxed);
    const auto noteName = [](int note) -> juce::String
    { return note >= 0 && note <= 127 ? juce::MidiMessage::getMidiNoteName(note, true, true, 4) : juce::String::fromUTF8(u8"—"); };
    const int lead = frequency > 20.0f && confidence > 0.45f
        ? (int) std::lround(69.0f + 12.0f * std::log2(frequency / 440.0f)) : -1;
    statusLabel.setText(midi ? juce::String(notes) + " MIDI notes" : (lead >= 0 ? noteName(lead) + " · clear" : "Listening"), juce::dontSendNotification);
    if (automatic)
    {
        const int scale = scaleBox.getSelectedId() - 1;
        const int degree = audioProcessor.currentAutoChordDegree.load(std::memory_order_relaxed);
        juce::String text = "AUTO HARMONY\nSing or play to start.";
        if (scale == 0) text = "AUTO HARMONY\nFifths & octaves\nMajor / Minor enables chords.";
        else if (degree >= 0 && degree < 7)
        {
            const int* steps = scale == 2 ? PitchCorrector::minorSteps : PitchCorrector::majorSteps;
            const int chordRoot = (rootBox.getSelectedId() - 1 + steps[degree] + 12) % 12;
            const int third = (steps[(degree+2)%7] - steps[degree] + 12) % 12;
            const int fifth = (steps[(degree+4)%7] - steps[degree] + 12) % 12;
            text = "AUTO HARMONY\n" + juce::MidiMessage::getMidiNoteName(60+chordRoot, true, false, 4)
                + (fifth == 6 ? " dim" : (third == 3 ? " minor" : " major"))
                + "\nFollowing your melody.";
        }
        autoHintLabel.setText(text, juce::dontSendNotification);
    }
    for (size_t i = 0; i < displayLevels.size(); ++i)
    {
        displayLevels[i] = juce::jmax(displayLevels[i] * 0.78f,
            audioProcessor.currentVoiceVisualLevels[i].load(std::memory_order_relaxed));
        const int note = audioProcessor.currentHarmonyNotes[i].load(std::memory_order_relaxed);
        voiceColumns[i].targetNoteLabel.setText((automatic ? "AUTO  /  " : (midi ? "MIDI  /  " : "")) + noteName(note), juce::dontSendNotification);
    }
    repaint();
}

void MirrorAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.setGradientFill(juce::ColourGradient(kBg1, 0, 0, kBg2, 840, 640, false));
    g.fillAll();
    g.setColour(kAccent.withAlpha(0.16f));
    g.drawHorizontalLine(80, 24, 816);
    auto card = [&](juce::Rectangle<float> r)
    {
        g.setColour(juce::Colours::black.withAlpha(0.25f));
        g.fillRoundedRectangle(r.translated(0, 3), 12);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff23261f), r.getX(), r.getY(),
                                              theme.panel, r.getRight(), r.getBottom(), false));
        g.fillRoundedRectangle(r, 12);
        g.setColour(kAccent.withAlpha(0.28f));
        g.drawRoundedRectangle(r.reduced(0.5f), 12, 1);
        g.setColour(kAccent.withAlpha(0.06f));
        g.drawRoundedRectangle(r.reduced(4.0f), 9, 0.7f);
        g.setColour(kAccent.withAlpha(0.32f));
        g.drawHorizontalLine((int)r.getY()+1, r.getX()+18, r.getX()+64);
    };
    if (currentPage == 0)
    {
        card({24, 174, 244, 340});
        card({280, 174, 292, 340});
        card({584, 174, 232, 340});
        // Four restrained level strips, never a decorative circle obscuring controls.
        for (int i = 0; i < kNumHarmonyVoices; ++i)
        {
            const float x = 301.0f + (float)i*64;
            g.setColour(kAccent.withAlpha(0.10f));
            g.fillRoundedRectangle(x, 488, 52, 5, 2);
            g.setColour(kAccent.withAlpha(0.85f));
            g.fillRoundedRectangle(x, 488, 52*juce::jlimit(0.0f, 1.0f, displayLevels[(size_t)i]), 5, 2);
            g.setFont(juce::Font(juce::FontOptions(10.0f)));
            g.setColour(kTextDim);
            g.drawText("VOICE " + juce::String(i+1), (int)x, 497, 54, 12, juce::Justification::centred);
        }
    }
    else
    {
        for (int i = 0; i < kNumHarmonyVoices; ++i)
        {
            card({24.0f + (float)i*201, 174, 189, 340});
            g.setColour(kAccent.withAlpha(0.14f));
            g.fillRoundedRectangle(40.0f + (float)i*201, 502, 157, 3, 1);
            g.setColour(kAccent);
            g.fillRoundedRectangle(40.0f + (float)i*201, 502, 157*displayLevels[(size_t)i], 3, 1);
        }
    }
    card({24, 528, 792, 88});
}

void MirrorAudioProcessorEditor::resized()
{
    titleLabel.setBounds(24, 15, 230, 42);
    creditLabel.setBounds(27, 55, 210, 16);
    presetLabel.setBounds(297, 17, 60, 15);
    presetBox.setBounds(300, 37, 238, 30);
    modeLabel.setBounds(562, 17, 90, 15);
    modeBox.setBounds(564, 37, 192, 30);
    helpButton.setBounds(784, 37, 32, 30);
    mainPageButton.setBounds(24, 99, 112, 32);
    harmonyPageButton.setBounds(142, 99, 126, 32);
    rootLabel.setBounds(301, 86, 60, 14);
    rootBox.setBounds(300, 104, 90, 28);
    scaleLabel.setBounds(405, 86, 80, 14);
    scaleBox.setBounds(404, 104, 134, 28);
    inputProfileLabel.setBounds(564, 86, 130, 14);
    inputProfileBox.setBounds(564, 104, 132, 28);
    statusLabel.setBounds(702, 103, 114, 28);
    pageHintLabel.setBounds(25, 142, currentPage == 0 ? 760 : 594, 20);
    advancedButton.setBounds(674, 140, 142, 26);
    harmonySectionLabel.setBounds(0, 0, 0, 0);
    harmonyMixKnob.label.setBounds(42, 541, 158, 16);
    harmonyMixKnob.label.setJustificationType(juce::Justification::centredLeft);
    mixHintLabel.setBounds(42, 590, 534, 16);
    controlHelpLabel.setBounds(25, 619, 672, 17);
    diagnosticsButton.setBounds(712, 616, 104, 22);
    harmonyMixKnob.slider.setBounds(40, 558, 624, 30);
    outputGainKnob.label.setBounds(712, 540, 82, 16);
    outputGainKnob.slider.setBounds(710, 555, 86, 57);
    auto knob = [](KnobWithLabel& k, juce::Rectangle<int> r)
    {
        k.label.setBounds(r.removeFromTop(16));
        k.slider.setBounds(r);
    };
    auto small = [](juce::Slider& slider, juce::Label& label, juce::Rectangle<int> r)
    {
        label.setBounds(r.removeFromTop(14));
        slider.setBounds(r);
    };
    if (currentPage == 0)
    {
        drySectionLabel.setText("01  /  LEAD", juce::dontSendNotification);
        drySectionLabel.setBounds(40, 190, 210, 22);
        knob(dryLevelKnob, {43, 228, 92, 103});
        knob(dryPanKnob, {155, 228, 92, 103});
        knob(dryPitchKnob, {36, 358, 70, 91});
        knob(dryFormantKnob, {110, 358, 78, 91});
        knob(dryWidthKnob, {192, 358, 66, 91});
        freezeButton.setBounds(44, 470, 182, 24);
        characterSectionLabel.setText("02  /  ENSEMBLE", juce::dontSendNotification);
        characterSectionLabel.setBounds(298, 190, 250, 22);
        knob(humanizeKnob, {296, 228, 83, 103});
        knob(characterKnob, {383, 228, 83, 103});
        knob(spreadKnob, {470, 228, 83, 103});
        vocalRangeLabel.setBounds(300, 356, 112, 16);
        vocalRangeBox.setBounds(300, 378, 112, 28);
        instrumentRangeValue.setBounds(vocalRangeBox.getBounds());
        harmonyStyleLabel.setBounds(430, 356, 120, 16);
        harmonyStyleBox.setBounds(430, 378, 120, 28);
        engineQualityLabel.setBounds(300, 417, 110, 24);
        engineQualityBox.setBounds(430, 416, 120, 28);
        qualityRevisionLabel.setBounds(300, 456, 124, 24);
        qualityRevisionBox.setBounds(430, 455, 120, 28);
        ambienceSectionLabel.setText("03  /  SPACE & COLOUR", juce::dontSendNotification);
        ambienceSectionLabel.setBounds(602, 190, 198, 22);
        knob(ambienceKnob, {606, 228, 90, 103});
        knob(globalSaturationKnob, {707, 228, 90, 103});
        const bool midi = modeBox.getSelectedId() == kMidiModeItemId;
        if (midi)
        {
            midiVoicingLabel.setBounds(602, 346, 90, 16);
            midiVoicingBox.setBounds(602, 366, 92, 28);
            midiInversionLabel.setBounds(705, 346, 94, 16);
            midiInversionBox.setBounds(705, 366, 94, 28);
            midiTimingLabel.setBounds(602, 418, 98, 16);
            midiTimingBox.setBounds(602, 440, 98, 28);
            knob(midiVelocityKnob, {716, 411, 78, 88});
        }
        autoVoicingLabel.setBounds(602, 346, 88, 16);
        autoVoicingBox.setBounds(602, 366, 88, 28);
        autoMotionLabel.setBounds(700, 346, 100, 16);
        autoMotionBox.setBounds(700, 366, 100, 28);
        autoHintLabel.setBounds(600, 415, 202, 76);
    }
    else
    {
        for (int i = 0; i < kNumHarmonyVoices; ++i)
        {
            const int x = 24 + i*201;
            auto& c = voiceColumns[(size_t)i];
            c.title.setBounds(x+12, 184, 165, 20);
            c.enableButton.setBounds(x+16, 208, 73, 22);
            c.soloButton.setBounds(x+102, 208, 75, 22);
            c.intervalBox.setBounds(x+16, 238, 157, 28);
            const bool manual = modeBox.getSelectedId() == 1;
            c.targetNoteLabel.setBounds(x+16, manual ? 268 : 238, 157, manual ? 14 : 28);
            small(c.levelSlider, c.levelLabel, {x+7, 280, 58, 76});
            small(c.panSlider, c.panLabel, {x+65, 280, 58, 76});
            small(c.formantSlider, c.formantLabel, {x+123, 280, 60, 76});
            // All three Advanced rows have fixed non-zero bounds, regardless
            // of page visibility; toggling cannot consume a layout rectangle.
            small(c.fineTuneSlider, c.fineTuneLabel, {x+7, 358, 58, 70});
            small(c.toneSlider, c.toneLabel, {x+65, 358, 58, 70});
            small(c.saturationSlider, c.saturationLabel, {x+123, 358, 60, 70});
            small(c.microDelaySlider, c.microDelayLabel, {x+7, 430, 58, 70});
            small(c.vibratoSlider, c.vibratoLabel, {x+65, 430, 58, 70});
            small(c.vibratoRateSlider, c.vibratoRateLabel, {x+123, 430, 60, 70});
        }
    }
}
