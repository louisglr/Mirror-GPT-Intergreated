#pragma once

#include <array>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "MirrorLookAndFeel.h"

class MirrorAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MirrorAudioProcessorEditor(MirrorAudioProcessor&);
    ~MirrorAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    // Read-only, user-invoked support summary. It never writes a file or sends
    // data; the Copy Info button places this text on the local clipboard.
    juce::String getDiagnosticSummary() const;

private:
    void timerCallback() override;
    void configureValueDisplay(juce::Slider&, const juce::String& parameterId);
    void syncModeSelection();
    void updateContextHelp();
    void updatePageHint();
    MirrorLookAndFeel theme;
    juce::TooltipWindow tooltips { this, 650 };
    juce::Label statusLabel, pageHintLabel, mixHintLabel, controlHelpLabel;
    juce::TextButton helpButton { "?" };
    juce::TextButton diagnosticsButton { "COPY INFO" };
    double diagnosticsCopiedUntilMs = 0;
    juce::ComboBox engineQualityBox;
    juce::Label engineQualityLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> engineQualityAttachment;
    juce::ComboBox qualityRevisionBox;
    juce::Label qualityRevisionLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> qualityRevisionAttachment;
    std::array<float, kNumHarmonyVoices> displayLevels {};
    struct KnobWithLabel
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    struct VoiceColumn
    {
        juce::Label title;
        juce::Label targetNoteLabel;
        juce::ToggleButton enableButton, soloButton;
        juce::ComboBox intervalBox;
        juce::Slider levelSlider, panSlider, formantSlider;
        juce::Slider fineTuneSlider, toneSlider, saturationSlider, microDelaySlider, vibratoSlider, vibratoRateSlider;
        juce::Label levelLabel, panLabel, formantLabel;
        juce::Label fineTuneLabel, toneLabel, saturationLabel, microDelayLabel, vibratoLabel, vibratoRateLabel;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enableAttachment, soloAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> intervalAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> levelAttachment, panAttachment, formantAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> fineTuneAttachment, toneAttachment, saturationAttachment, microDelayAttachment, vibratoAttachment, vibratoRateAttachment;
    };

    void setupKnob(KnobWithLabel& k, const juce::String& paramId, const juce::String& labelText);
    void lockKnob(KnobWithLabel& k, const juce::String& lockedLabel, const juce::String& helpText);
    void setupVoiceColumn(VoiceColumn& c, int voiceIndex);
    void applyPreset(int presetIndex);
    void showPage(int pageIndex);
    void updateModeDependentControls();
    void markPresetAsCustom();
    void markKeysAsCustom();

    MirrorAudioProcessor& audioProcessor;

    juce::Label titleLabel, creditLabel;

    juce::TextButton mainPageButton, harmonyPageButton;
    int currentPage = 0;
    juce::TextButton advancedButton;
    bool showAdvanced = false;

    juce::ComboBox modeBox;
    // Observe both real parameters directly on the message thread. The old
    // two-choice Mode still retains its saved normalised automation mapping.
    std::unique_ptr<juce::ParameterAttachment> modeAttachment, autoHarmonyAttachment;
    juce::ComboBox inputProfileBox, autoVoicingBox, autoMotionBox;
    juce::Label inputProfileLabel, autoVoicingLabel, autoMotionLabel, autoHintLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> inputProfileAttachment, autoVoicingAttachment, autoMotionAttachment;
    juce::ComboBox vocalRangeBox, harmonyStyleBox;
    juce::Label modeLabel, vocalRangeLabel, instrumentRangeValue, harmonyStyleLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> vocalRangeAttachment, harmonyStyleAttachment;

    // INPUT
    juce::ComboBox rootBox, scaleBox;
    juce::Label rootLabel, scaleLabel, inputSectionLabel;
    KnobWithLabel trackingKnob, glideKnob;
    juce::ToggleButton freezeButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> rootAttachment, scaleAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> freezeAttachment;

    // MIDI-only controls replace the Manual-only input controls while MIDI mode
    // is selected.  Their parameters are intentionally kept in the processor
    // so they remain host-automatable and session-safe.
    KnobWithLabel midiVelocityKnob;
    juce::ComboBox midiVoicingBox, midiInversionBox, midiTimingBox;
    juce::Label midiVoicingLabel, midiInversionLabel, midiTimingLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> midiVoicingAttachment, midiInversionAttachment, midiTimingAttachment;

    juce::ComboBox presetBox;
    juce::Label presetLabel;

    // DRY VOICE
    juce::Label drySectionLabel;
    KnobWithLabel dryLevelKnob, dryPanKnob, dryFormantKnob, dryPitchKnob, dryWidthKnob;

    // HARMONY
    juce::Label harmonySectionLabel;
    std::array<VoiceColumn, kNumHarmonyVoices> voiceColumns;

    // CHARACTER
    juce::Label characterSectionLabel;
    KnobWithLabel humanizeKnob, characterKnob, spreadKnob;

    // AMBIENCE + MIX
    juce::Label ambienceSectionLabel, mixSectionLabel;
    KnobWithLabel ambienceKnob, harmonyMixKnob, globalSaturationKnob, outputGainKnob;

    // Preset names are an editor convenience rather than an audio parameter.
    // A restored session therefore starts in the honest Custom/Select state.
    bool isApplyingPreset = false;
    // Only borrow MIDI during a Keys audition started from Manual or Auto.
    int modeBeforeKeys = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MirrorAudioProcessorEditor)
};
