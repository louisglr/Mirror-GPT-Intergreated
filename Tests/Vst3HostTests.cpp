#include <juce_audio_utils/juce_audio_utils.h>
#include <cmath>
#include <iostream>
#include <memory>

namespace
{
int failures = 0;
void expect(bool pass, const char* message)
{
    if (!pass) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}

juce::AudioProcessorParameter* namedParameter(juce::AudioProcessor& plugin, const juce::String& name)
{
    for (auto* parameter : plugin.getParameters())
        if (parameter->getName(100) == name) return parameter;
    return nullptr;
}
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc != 2)
    {
        std::cerr << "Usage: MirrorVst3HostTests /absolute/path/MIRROR.vst3\n";
        return 2;
    }
    const juce::File bundle(juce::String::fromUTF8(argv[1]));
    if (!bundle.isDirectory() || bundle.getFileExtension() != ".vst3")
    {
        std::cerr << "VST3 bundle does not exist: " << bundle.getFullPathName() << '\n';
        return 2;
    }
    juce::AudioPluginFormatManager formats;
    formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
    juce::OwnedArray<juce::PluginDescription> descriptions;
    formats.getFormat(0)->findAllTypesForFile(descriptions, bundle.getFullPathName());
    expect(descriptions.size() == 1, "bundle scan did not find exactly one processor");
    if (descriptions.size() != 1) return 1;

    juce::String error;
    auto plugin = formats.createPluginInstance(*descriptions[0], 48000, 64, error);
    if (!plugin)
    {
        std::cerr << "FAIL: VST3 could not be instantiated: " << error << '\n';
        return 1;
    }
    expect(plugin->getName().containsIgnoreCase("MIRROR"), "wrong processor loaded");
    expect(plugin->acceptsMidi(), "VST3 did not expose MIDI input");
    plugin->setPlayConfigDetails(2, 2, 48000, 64);
    expect(plugin->getTotalNumInputChannels() == 2 && plugin->getTotalNumOutputChannels() == 2,
           "VST3 did not accept stereo audio");
    plugin->setNonRealtime(true);
    plugin->prepareToPlay(48000, 64);
    const int latency = plugin->getLatencySamples();
    expect(latency > 0, "VST3 did not report its processing latency");

    auto* mode = namedParameter(*plugin, "Mode");
    auto* leadLevel = namedParameter(*plugin, "Dry Level");
    expect(mode != nullptr && leadLevel != nullptr, "required VST3 parameters missing");
    if (mode) mode->setValueNotifyingHost(1.0f);
    if (leadLevel) leadLevel->setValueNotifyingHost(0.0f);

    juce::AudioBuffer<float> audio(2, 64);
    double harmonyEnergy = 0;
    for (int block = 0; block < 900; ++block)
    {
        for (int n = 0; n < 64; ++n)
        {
            const double phase = juce::MathConstants<double>::twoPi * 220.0
                * (double) (block * 64 + n) / 48000.0;
            const float sample = 0.08f * (float) (std::sin(phase) + 0.2 * std::sin(phase * 2));
            audio.setSample(0, n, sample); audio.setSample(1, n, sample);
        }
        juce::MidiBuffer midi;
        if (block == 0)
        {
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.7f), 17);
            midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.6f), 17);
        }
        if (block == 400)
        {
            midi.addEvent(juce::MidiMessage::noteOff(1, 64), 7);
            midi.addEvent(juce::MidiMessage::noteOn(1, 65, 0.6f), 7);
        }
        if (block == 700) midi.addEvent(juce::MidiMessage::allSoundOff(1), 0);
        plugin->processBlock(audio, midi);
        bool validBlock = true;
        for (int channel = 0; channel < 2; ++channel)
            for (int n = 0; n < 64; ++n)
            {
                const float sample = audio.getSample(channel, n);
                validBlock = validBlock && std::isfinite(sample) && std::abs(sample) <= 1.0f;
                if (block > 200 && block < 650) harmonyEnergy += (double) sample * sample;
            }
        expect(validBlock, "VST3 emitted invalid audio");
        expect(plugin->getLatencySamples() == latency, "VST3 latency changed during MIDI processing");
    }
    expect(harmonyEnergy > 0.001, "VST3 generated no harmonies with lead muted");

    juce::MemoryBlock state;
    plugin->getStateInformation(state);
    expect(state.getSize() > 0, "VST3 saved empty state");
    if (mode) mode->setValueNotifyingHost(0);
    plugin->setStateInformation(state.getData(), (int) state.getSize());
    expect(mode && mode->getValue() > 0.5f, "VST3 state did not restore MIDI mode");
    expect(leadLevel && leadLevel->getValue() < 0.001f, "VST3 state did not restore lead level");

    expect(plugin->hasEditor(), "VST3 did not expose its editor");
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorAndMakeActive());
        expect(editor != nullptr, "VST3 editor creation failed");
        if (editor)
            expect(editor->getWidth() >= 100 && editor->getHeight() >= 100,
                   "VST3 editor has invalid dimensions");
    }
    plugin->releaseResources();
    std::cout << (failures ? "VST3 host smoke FAILED\n" : "VST3 host smoke passed\n");
    return failures ? 1 : 0;
}
