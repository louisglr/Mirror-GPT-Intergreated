#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <iostream>
#include <utility>

namespace
{
int failures = 0;
void check(bool ok, const char* message)
{
    if (!ok) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
void set(MirrorAudioProcessor& p, const juce::String& id, float value)
{
    auto* parameter = p.apvts.getParameter(id);
    check(parameter != nullptr, "missing parameter");
    if (parameter) parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}
float get(MirrorAudioProcessor& p, const juce::String& id)
{ return p.apvts.getRawParameterValue(id)->load(); }

void prepare(MirrorAudioProcessor& p, int block = 128, double rate = 48000)
{
    p.setPlayConfigDetails(2, 2, rate, block);
    p.prepareToPlay(rate, block);
}

void stateTests()
{
    MirrorAudioProcessor p;
    set(p, "harmonyMix", 0.37f);
    set(p, "engineQuality", 1);
    set(p, "rootNote", 8);
    set(p, "inputProfile", 1);
    set(p, "autoHarmony", 1);
    set(p, "autoVoicing", 2);
    set(p, "autoMotion", 0);
    set(p, "qualityRevision", 1);
    juce::MemoryBlock data;
    p.getStateInformation(data);
    MirrorAudioProcessor restored;
    restored.setStateInformation(data.getData(), (int)data.getSize());
    check(std::abs(get(restored, "harmonyMix") - 0.37f) < 0.001f, "mix state round-trip");
    check(get(restored, "engineQuality") == 1, "engine state round-trip");
    check(get(restored, "qualityRevision") == 1, "sound version state round-trip");
    check(get(restored, "rootNote") == 8, "key state round-trip");
    check(get(restored, "inputProfile") == 1 && get(restored, "autoHarmony") == 1
        && get(restored, "autoVoicing") == 2 && get(restored, "autoMotion") == 0, "Auto / Instruments state round-trip");
    check(p.apvts.getParameter("mode")->convertFrom0to1(1.0f) == 1.0f,
          "legacy normalised MIDI automation changed meaning");
    auto old = p.apvts.copyState();
    old.removeChild(old.getChildWithProperty("id", "harmonyMix"), nullptr);
    old.removeChild(old.getChildWithProperty("id", "engineQuality"), nullptr);
    old.removeChild(old.getChildWithProperty("id", "qualityRevision"), nullptr);
    for (const auto* id : { "inputProfile", "autoHarmony", "autoVoicing", "autoMotion" })
        old.removeChild(old.getChildWithProperty("id", id), nullptr);
    auto xml = old.createXml();
    juce::AudioProcessor::copyXmlToBinary(*xml, data);
    restored.setStateInformation(data.getData(), (int)data.getSize());
    check(get(restored, "harmonyMix") == 1, "old session must restore unity mix");
    check(get(restored, "engineQuality") == 0, "old session must restore Original engine");
    check(get(restored, "qualityRevision") == 0, "old session must restore Classic sound version");
    check(get(restored, "inputProfile") == 0 && get(restored, "autoHarmony") == 0,
          "old session inherited Instruments / Auto from a used instance");
    const char junk[] = "not plugin state";
    restored.setStateInformation(junk, (int)sizeof(junk));
    check(get(restored, "harmonyMix") == 1, "malformed state changed mix");
}

void mixTests()
{
    MirrorAudioProcessor full, half, silent;
    for (auto* p : { &full, &half, &silent })
    {
        set(*p, "dry", 0); set(*p, "humanize", 0); set(*p, "globalSaturation", 0);
        set(*p, "ambience", 0); prepare(*p);
    }
    set(half, "harmonyMix", 0.5f); set(silent, "harmonyMix", 0);
    juce::AudioBuffer<float> a(2, 128), b(2, 128), c(2, 128);
    double energy = 0, error = 0, muted = 0;
    for (int block = 0; block < 600; ++block)
    {
        for (int n = 0; n < 128; ++n)
        {
            const float x = 0.08f * std::sin((float)(block*128+n)*juce::MathConstants<float>::twoPi*200/48000);
            for (auto* buffer : { &a, &b, &c })
                for (int ch = 0; ch < 2; ++ch) buffer->setSample(ch, n, x);
        }
        juce::MidiBuffer ma, mb, mc;
        full.processBlock(a, ma); half.processBlock(b, mb); silent.processBlock(c, mc);
        if (block < 300) continue; // Settled smoothing and detector.
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < 128; ++n)
            {
                const float x = a.getSample(ch,n), y = b.getSample(ch,n), z = c.getSample(ch,n);
                check(std::isfinite(x) && std::isfinite(y) && std::isfinite(z), "nonfinite mixed output");
                energy += (double)x*x;
                error += std::abs(y - 0.5f*x);
                muted += std::abs(z);
            }
    }
    check(energy > 0.001, "mix test has no audible harmony");
    check(error < 0.01, "50% harmony mix is not half linear level below limiter");
    check(muted < 1.0e-6, "zero mix leaks harmonies or ambience");

    MirrorAudioProcessor lead;
    set(lead, "harmonyMix", 0); set(lead, "dry", 1); set(lead, "globalSaturation", 0);
    prepare(lead);
    double leadEnergy = 0;
    for (int block = 0; block < 50; ++block)
    {
        a.clear();
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < 128; ++n) a.setSample(ch, n, 0.05f);
        juce::MidiBuffer midi; lead.processBlock(a, midi);
        if (block > 30) leadEnergy += a.getRMSLevel(0,0,128);
    }
    check(leadEnergy > 0.1, "zero harmony mix also muted the lead");
}

void midiTests(int timing)
{
    MirrorAudioProcessor p;
    set(p, "mode", 1); set(p, "midiTiming", (float)timing);
    prepare(p, 64);
    juce::AudioBuffer<float> audio(2,64);
    auto send = [&](const juce::MidiMessage& message)
    {
        juce::MidiBuffer midi; midi.addEvent(message, 17);
        audio.clear(); p.processBlock(audio, midi);
        for (int i = 0; i < 40; ++i)
        { juce::MidiBuffer empty; audio.clear(); p.processBlock(audio, empty); }
    };
    send(juce::MidiMessage::noteOn(1, 60, 0.5f));
    send(juce::MidiMessage::noteOn(2, 60, 0.8f));
    send(juce::MidiMessage::noteOff(1, 60));
    check(p.currentHeldNoteCount.load() == 1, "Live/Aligned channel ownership regression");
    send(juce::MidiMessage::controllerEvent(2, 64, 127));
    send(juce::MidiMessage::noteOff(2, 60));
    check(p.currentHeldNoteCount.load() == 1, "sustain did not hold note");
    send(juce::MidiMessage::controllerEvent(2, 121, 0));
    check(p.currentHeldNoteCount.load() == 0, "reset controllers left sustained note");
}

void bypassLatencyTest()
{
    MirrorAudioProcessor p;
    prepare(p, 64);
    juce::AudioBuffer<float> block(2,64);
    for (int i = 0; i < 100; ++i)
    { block.clear(); juce::MidiBuffer midi; p.processBlockBypassed(block, midi); }
    int peakIndex = -1;
    float peak = 0;
    for (int offset = 0; offset < p.getLatencySamples()+128; offset += 64)
    {
        block.clear();
        if (offset == 0) { block.setSample(0,0,0.25f); block.setSample(1,0,0.25f); }
        juce::MidiBuffer midi; p.processBlockBypassed(block, midi);
        for (int n = 0; n < 64; ++n)
            if (std::abs(block.getSample(0,n)) > peak)
            { peak = std::abs(block.getSample(0,n)); peakIndex = offset+n; }
    }
    check(peakIndex == p.getLatencySamples(), "host bypass delay does not equal reported PDC");
    check(std::abs(peak-0.25f) < 1.0e-5f, "host bypass changed impulse level");
}

void automationStressTest(double rate)
{
    MirrorAudioProcessor p;
    prepare(p, 512, rate);
    const int sizes[] { 1, 32, 64, 127, 256, 512 };
    juce::AudioBuffer<float> storage(2,512);
    int sample = 0, blockIndex = 0;
    while (sample < (int)(rate*3))
    {
        const int size = sizes[blockIndex%6];
        juce::AudioBuffer<float> audio(storage.getArrayOfWritePointers(), 2, size);
        for (int n = 0; n < size; ++n)
        {
            const float x = 0.15f*std::sin((float)(sample+n)*juce::MathConstants<float>::twoPi*180/(float)rate);
            audio.setSample(0,n,x); audio.setSample(1,n,x*0.9f);
        }
        if (blockIndex%31 == 0)
        {
            set(p,"harmonyMix", (float)(blockIndex%5)/4);
            set(p,"engineQuality", (float)(blockIndex%2));
            set(p,"voiceSaturation1", (float)(blockIndex%7)/6);
            set(p,"voiceFormant2", (float)(blockIndex%3)-1);
        }
        if (blockIndex == 99) audio.setSample(0,0,std::numeric_limits<float>::quiet_NaN());
        juce::MidiBuffer midi;
        p.processBlock(audio,midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < size; ++n)
                check(std::isfinite(audio.getSample(ch,n)) && std::abs(audio.getSample(ch,n)) <= 1.0f,
                      "automation/sample-rate stress emitted invalid output");
        sample += size; ++blockIndex;
    }
}

juce::Component* component(juce::Component& parent, const juce::String& id)
{
    for (auto* c : parent.getChildren())
        if (c->getComponentID() == id) return c;
    return nullptr;
}
void click(juce::Component& editor, const juce::String& text, bool toggle = false)
{
    for (auto* c : editor.getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*>(c); b && b->getButtonText() == text)
        {
            if (toggle) b->setToggleState(!b->getToggleState(), juce::dontSendNotification);
            if (b->onClick) b->onClick();
            return;
        }
    check(false, "missing navigation button");
}
void uiTests(const juce::File& snapshots)
{
    MirrorAudioProcessor p;
    prepare(p);
    const auto beforeEditor = p.apvts.copyState();
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    check(beforeEditor.isEquivalentTo(p.apvts.copyState()), "opening the renamed UI changed audio parameters");
    auto* soundVersion = dynamic_cast<juce::ComboBox*>(component(*editor, "qualityRevision"));
    check(soundVersion && soundVersion->getNumItems() == 2 && soundVersion->getSelectedId() == 2,
          "new instance does not expose Enhanced sound version");
    auto* actualEditor = dynamic_cast<MirrorAudioProcessorEditor*>(editor.get());
    const auto beforeDiagnostic = p.apvts.copyState();
    const juce::String diagnostic = actualEditor ? actualEditor->getDiagnosticSummary() : juce::String {};
    check(diagnostic.contains("MIRROR") && diagnostic.containsIgnoreCase("latency")
        && diagnostic.containsIgnoreCase("mode") && diagnostic.containsIgnoreCase("source"),
          "support diagnostic omits essential build/audio context");
    check(beforeDiagnostic.isEquivalentTo(p.apvts.copyState()), "reading diagnostic changed sound state");
    auto* help = dynamic_cast<juce::Label*>(component(*editor, "controlHelp"));
    check(help && help->isVisible(), "plain-language help footer missing");
    for (auto pair : { std::make_pair("globalSaturation", "WARMTH"),
                       std::make_pair("character", "VOICE COLOUR"),
                       std::make_pair("spread", "WIDTH"),
                       std::make_pair("ambience", "SPACE") })
    {
        auto* slider = dynamic_cast<juce::Slider*>(component(*editor, pair.first));
        auto* label = dynamic_cast<juce::Label*>(component(*editor, juce::String(pair.first) + "Label"));
        check(slider && slider->getTitle() == pair.second, "control kept its unclear accessible title");
        check(label && label->getText() == pair.second, "control kept its unclear label");
        check(slider && label && label->getTooltip() == slider->getTooltip(), "label help differs from control help");
    }
    auto capture = [&](const char* name)
    {
        for (auto* c : editor->getChildren())
            if (c->isVisible() && (dynamic_cast<juce::Slider*>(c) || dynamic_cast<juce::ComboBox*>(c) || dynamic_cast<juce::Button*>(c)))
            {
                check(editor->getLocalBounds().contains(c->getBounds()), "control outside editor");
                check(c->getWidth() >= 30 && c->getHeight() >= 20, "control has unusable bounds");
                auto* tooltip = dynamic_cast<juce::TooltipClient*>(c);
                check(tooltip && tooltip->getTooltip().isNotEmpty(), "visible control has no explanation");
            }
        check(help && help->isVisible() && editor->getLocalBounds().contains(help->getBounds()),
              "plain-language help footer hidden or outside editor");
        if (snapshots.getFullPathName().isEmpty()) return;
        check(snapshots.createDirectory().wasOk(), "snapshot directory failed");
        auto stream = snapshots.getChildFile(name).createOutputStream();
        check(stream != nullptr, "snapshot file failed");
        if (stream) { juce::PNGImageFormat png; check(png.writeImageToStream(editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f), *stream), "PNG snapshot failed"); }
    };
    capture("main.png");
    auto* mix = dynamic_cast<juce::Slider*>(component(*editor, "harmonyMix"));
    check(mix && mix->isEnabled() && mix->isVisible(), "mix unavailable on Main");
    if (mix) mix->setValue(0.42, juce::sendNotificationSync);
    check(std::abs(get(p,"harmonyMix")-0.42f) < 0.001f, "mix attachment disconnected");
    click(*editor, "HARMONY");
    check(mix && mix->isVisible(), "mix disappeared on Voices");
    auto* fine = component(*editor, "voiceFineTune1");
    check(fine && !fine->isVisible(), "Advanced leaked into basic page");
    capture("voices.png");
    click(*editor, "ADVANCED", true);
    check(fine && fine->isVisible() && fine->getHeight() >= 50, "Advanced does not reveal usable controls");
    capture("advanced.png");
    set(p, "mode", 1);
    auto* hostMode = dynamic_cast<juce::ComboBox*>(component(*editor, "mode"));
    check(hostMode && hostMode->getSelectedId() == 2, "host MIDI automation left the mode menu stale");
    auto* interval = component(*editor, "voiceInterval1");
    check(interval && !interval->isEnabled(), "Manual interval still enabled in MIDI");
    click(*editor, "MAIN"); capture("midi.png");
    auto* mode = dynamic_cast<juce::ComboBox*>(component(*editor, "mode"));
    check(mode != nullptr, "mode selector missing");
    if (mode) mode->setSelectedId(3, juce::sendNotificationSync);
    check(get(p,"autoHarmony") == 1 && get(p,"mode") == 0, "Auto selection not connected");
    auto* autoVoicing = component(*editor, "autoVoicing");
    check(autoVoicing && autoVoicing->isVisible(), "Auto controls hidden on Main");
    auto* response = dynamic_cast<juce::ComboBox*>(component(*editor, "autoMotion"));
    auto* responseLabel = dynamic_cast<juce::Label*>(component(*editor, "autoMotionLabel"));
    check(responseLabel && responseLabel->getText() == "RESPONSE", "Auto response label unclear");
    check(response && response->getNumItems() == 3, "response choices changed count");
    if (response)
    {
        check(response->getItemText(0) == "Slow" && response->getItemText(1) == "Balanced"
            && response->getItemText(2) == "Fast", "response choices kept unclear wording");
        for (int i = 0; i < 3; ++i)
        {
            response->setSelectedId(i + 1, juce::sendNotificationSync);
            check(get(p, "autoMotion") == (float) i, "renamed response changed saved parameter mapping");
        }
        response->setSelectedId(2, juce::sendNotificationSync);
    }
    auto* range = dynamic_cast<juce::ComboBox*>(component(*editor, "vocalRange"));
    check(range && range->getNumItems() == 6 && range->getItemText(0) == "Full",
          "broad tracking range still claims adaptive Auto learning");
    auto* autoStatus = dynamic_cast<juce::Label*>(component(*editor, "autoHarmonyStatus"));
    check(autoStatus && autoStatus->getText().startsWith("AUTO HARMONY"), "Auto Harmony display missing simple name");
    auto* source = dynamic_cast<juce::ComboBox*>(component(*editor, "inputProfile"));
    set(p, "vocalRange", 2);
    if (source) source->setSelectedId(2, juce::sendNotificationSync);
    check(get(p,"inputProfile") == 1, "Instruments selector disconnected");
    auto* instrumentRange = dynamic_cast<juce::Label*>(component(*editor, "instrumentRangeValue"));
    check(instrumentRange && instrumentRange->isVisible() && instrumentRange->getText() == "55 Hz - 2 kHz",
          "Instruments displays an inactive vocal range instead of its actual range");
    check(range && !range->isVisible(), "inactive vocal range still shown for Instruments");
    if (source) source->setSelectedId(1, juce::sendNotificationSync);
    check(range && range->isVisible() && get(p,"vocalRange") == 2,
          "switching source lost the saved vocal range");
    if (source) source->setSelectedId(2, juce::sendNotificationSync);
    capture("auto-instruments.png");
    click(*editor,"HARMONY");
    check(interval && !interval->isEnabled() && !interval->isVisible(), "Auto exposed a disconnected interval");
    auto* target = component(*editor,"voiceTarget1");
    check(target && target->isVisible(), "Auto note target missing");
    capture("auto-voices.png");
    click(*editor,"MAIN");
    set(p, "rootNote", 9); set(p, "scaleType", 2);
    set(p, "vocalRange", 3); set(p, "midiVelocity", 0.73f);
    auto* preset = dynamic_cast<juce::ComboBox*>(component(*editor, "preset"));
    check(preset != nullptr, "preset selector missing");
    if (preset) preset->setSelectedId(2, juce::sendNotificationSync);
    check(get(p,"rootNote") == 9 && get(p,"scaleType") == 2, "preset overwrote musical context");
    check(std::abs(get(p,"harmonyMix")-0.42f) < 0.001f, "preset overwrote master mix");
    check(get(p,"inputProfile") == 1 && get(p,"autoHarmony") == 1, "preset overwrote Source / Auto context");
    check(get(p,"vocalRange") == 3 && std::abs(get(p,"midiVelocity") - 0.73f) < 0.001f,
          "preset overwrote Tracking Range or MIDI Velocity performance context");
}

void mutedVoiceIsolationTest()
{
    MirrorAudioProcessor one, four;
    for (auto* p : { &one, &four })
    {
        set(*p, "qualityRevision", 1); set(*p, "dry", 0); set(*p, "humanize", 0);
        set(*p, "ambience", 0); set(*p, "character", 0); set(*p, "globalSaturation", 0);
        set(*p, "voiceLevel1", 0.65f); set(*p, "voicePan1", -0.75f);
        for (int voice = 1; voice <= 4; ++voice) set(*p, "voiceEnable" + juce::String(voice), 1);
        for (int voice = 2; voice <= 4; ++voice) set(*p, "voiceLevel" + juce::String(voice), 0);
        prepare(*p, 64);
    }
    for (int voice = 2; voice <= 4; ++voice) set(one, "voiceEnable" + juce::String(voice), 0);
    juce::AudioBuffer<float> a(2,64), b(2,64);
    double difference = 0.0, energy = 0.0;
    for (int block = 0; block < 700; ++block)
    {
        for (int n = 0; n < 64; ++n)
        {
            const float x = 0.12f * std::sin((float) (block * 64 + n)
                * juce::MathConstants<float>::twoPi * 220.0f / 48000.0f);
            for (int ch = 0; ch < 2; ++ch) { a.setSample(ch,n,x); b.setSample(ch,n,x); }
        }
        juce::MidiBuffer ma, mb;
        one.processBlock(a,ma); four.processBlock(b,mb);
        if (block < 300) continue;
        for (int ch = 0; ch < 2; ++ch) for (int n = 0; n < 64; ++n)
        {
            difference += std::abs(a.getSample(ch,n) - b.getSample(ch,n));
            energy += std::abs(a.getSample(ch,n));
        }
    }
    check(energy > 1.0, "muted voice comparison contains no audible signal");
    check(difference < 0.001, "zero-level voices still change audible bus width or saturation");
}

void silenceWakeTest()
{
    MirrorAudioProcessor p;
    set(p, "qualityRevision", 1); set(p, "dry", 0); set(p, "humanize", 0);
    for (int voice = 1; voice <= 4; ++voice) set(p, "voiceEnable" + juce::String(voice), 1);
    prepare(p,64);
    juce::AudioBuffer<float> audio(2,64);
    for (int block = 0; block < 700; ++block)
    { audio.clear(); juce::MidiBuffer midi; p.processBlock(audio,midi); }
    check(p.currentSleepingVoiceCount.load() == 4, "harmony readers did not sleep after released input silence");
    double energy = 0.0;
    for (int block = 0; block < 500; ++block)
    {
        for (int n = 0; n < 64; ++n)
        {
            const float x = 0.10f * std::sin((float) (block * 64 + n)
                * juce::MathConstants<float>::twoPi * 220.0f / 48000.0f);
            audio.setSample(0,n,x); audio.setSample(1,n,x);
        }
        juce::MidiBuffer midi; p.processBlock(audio,midi);
        for (int ch = 0; ch < 2; ++ch) for (int n = 0; n < 64; ++n)
        {
            const float x = audio.getSample(ch,n);
            check(std::isfinite(x) && std::abs(x) < 0.986f, "waking harmony readers emitted invalid audio");
            energy += (double)x*x;
        }
    }
    std::cout << "Silence wake: sleeping=" << p.currentSleepingVoiceCount.load()
              << ", energy=" << energy << '\n';
    check(p.currentSleepingVoiceCount.load() == 0 && energy > 0.01,
          "harmony readers did not wake with an audible new phrase");
}

void midiAudioPitchTest(double rate, int timing)
{
    MirrorAudioProcessor p;
    set(p,"qualityRevision",1); set(p,"mode",1); set(p,"midiTiming",(float)timing);
    set(p,"dry",0); set(p,"humanize",0); set(p,"ambience",0); set(p,"globalSaturation",0);
    set(p,"voiceFineTune1",0); set(p,"voiceMicroDelay1",0); set(p,"voiceVibrato1",0);
    for(int voice=2;voice<=4;++voice) set(p,"voiceEnable"+juce::String(voice),0);
    prepare(p,64,rate);
    const int changeBlock=(int)std::ceil(rate*.5/64.0);
    const int totalBlocks=changeBlock+(int)std::ceil(rate*.2/64.0);
    std::vector<float> output((size_t)totalBlocks*64);
    juce::AudioBuffer<float> audio(2,64);
    double phase=0;
    for(int block=0;block<totalBlocks;++block)
    {
        for(int n=0;n<64;++n)
        {
            const float x=.12f*(float)std::sin(phase);
            phase=std::fmod(phase+juce::MathConstants<double>::twoPi*220.0/rate,
                            juce::MathConstants<double>::twoPi);
            audio.setSample(0,n,x); audio.setSample(1,n,x);
        }
        juce::MidiBuffer midi;
        if(block==0) midi.addEvent(juce::MidiMessage::noteOn(1,57,0.8f),0);
        if(block==changeBlock)
        {
            midi.addEvent(juce::MidiMessage::noteOff(1,57),0);
            midi.addEvent(juce::MidiMessage::noteOn(1,69,0.8f),0);
        }
        p.processBlock(audio,midi);
        for(int n=0;n<64;++n) output[(size_t)block*64+(size_t)n]=audio.getSample(0,n);
    }
    const int event=changeBlock*64+(timing==1?p.getLatencySamples():0);
    const int first=event+(int)std::lround(rate*.030),last=event+(int)std::lround(rate*.120);
    int count=0;
    double firstCross=0,lastCross=0,energy=0;
    for(int n=first;n<last && n<(int)output.size();++n)
    {
        const float a=output[(size_t)n-1],b=output[(size_t)n];
        check(std::isfinite(b),"MIDI audio retarget produced invalid samples");
        energy+=(double)b*b;
        if(a<=0 && b>0)
        {
            lastCross=(double)n-1-(double)a/(double)(b-a);
            if(count++==0) firstCross=lastCross;
        }
    }
    const double measured=count>3?(count-1)*rate/(lastCross-firstCross):0;
    const double error=measured>0?std::abs(1200.0*std::log2(measured/440.0)):9999.0;
    std::cout<<"Full processor MIDI "<<rate<<" / "<<timing<<": "<<error<<" ct\n";
    check(energy>0.001 && error<35.0,"Enhanced MIDI renders an audible old glide after its bounded transition");
}

void midiBlockSizeTest()
{
    const auto render = [](int blockSize)
    {
        MirrorAudioProcessor p;
        set(p,"qualityRevision",1); set(p,"mode",1); set(p,"midiTiming",0);
        set(p,"dry",0); set(p,"humanize",0); set(p,"ambience",0.3f);
        set(p,"midiVoicing",0); set(p,"midiInversion",1);
        for(int voice=2;voice<=4;++voice) set(p,"voiceEnable"+juce::String(voice),0);
        prepare(p,blockSize);
        constexpr int total=49152,change=18017;
        std::vector<float> output((size_t)total);
        juce::AudioBuffer<float> audio(2,blockSize);
        for(int start=0;start<total;start+=blockSize)
        {
            for(int n=0;n<blockSize;++n)
            {
                const double phase=juce::MathConstants<double>::twoPi*220.0*(start+n)/48000.0;
                const float x=.10f*(float)(std::sin(phase)+.22*std::sin(phase*3));
                audio.setSample(0,n,x); audio.setSample(1,n,x);
            }
            juce::MidiBuffer midi;
            if(start==0) midi.addEvent(juce::MidiMessage::noteOn(1,57,0.8f),0);
            if(change>=start && change<start+blockSize)
            {
                midi.addEvent(juce::MidiMessage::noteOff(1,57),change-start);
                midi.addEvent(juce::MidiMessage::noteOn(1,69,0.8f),change-start);
            }
            p.processBlock(audio,midi);
            for(int n=0;n<blockSize;++n) output[(size_t)start+(size_t)n]=audio.getSample(0,n);
        }
        return output;
    };
    const auto small=render(64),large=render(512);
    double error=0,energy=0;
    for(size_t n=0;n<small.size();++n)
    {
        error=std::max(error,(double)std::abs(small[n]-large[n]));
        energy+=(double)small[n]*small[n];
    }
    std::cout<<"MIDI buffer-size maximum difference: "<<error<<'\n';
    check(energy>.01 && error<1.0e-5,"Enhanced MIDI timbre/timing depends on host callback size");
}

void autoInstrumentTests(double rate)
{
    MirrorAudioProcessor p;
    set(p,"inputProfile",1); set(p,"autoHarmony",1); set(p,"dry",0);
    set(p,"humanize",0); set(p,"globalSaturation",0);
    prepare(p,128,rate);
    juce::AudioBuffer<float> buffer(2,128);
    juce::MidiBuffer midi;
    double energy=0;
    for(int block=0;block<700;++block)
    {
        for(int n=0;n<128;++n)
        {
            const double t=(double)(block*128+n)/rate;
            const float x=0.1f*(float)(std::sin(juce::MathConstants<double>::twoPi*220*t)
                +0.35*std::sin(juce::MathConstants<double>::twoPi*440*t));
            buffer.setSample(0,n,x); buffer.setSample(1,n,x);
        }
        p.processBlock(buffer,midi);
        for(int ch=0;ch<2;++ch) for(int n=0;n<128;++n)
        {
            const float x=buffer.getSample(ch,n);
            check(std::isfinite(x) && std::abs(x)<=0.986f, "Auto Instruments generated invalid/unbounded audio");
            if(block>300) energy+=(double)x*x;
        }
    }
    check(energy>0.01, "Auto Instruments produced no harmony audio");
    check(p.currentAutoChordDegree.load()>=0, "Auto failed to choose a chord");
    check(p.currentHarmonyNotes[0].load()>=0 && p.currentHarmonyNotes[1].load()>=0,
          "enabled Auto voices have no targets");
    check(p.currentHarmonyNotes[2].load()==-1 && p.currentHarmonyNotes[3].load()==-1,
          "disabled Auto voices consumed targets");
    p.reset();
    check(p.currentAutoChordDegree.load()==-1 && p.currentHarmonyNotes[0].load()==-1,
          "processor reset retained Auto chord telemetry");
}

void autoFastNoteTests(double rate)
{
    // Exercise actual detector/planner/reader interaction, not merely a
    // static note. Fine-grained audio metrics live in AutoTransitionTests.
    MirrorAudioProcessor p;
    set(p,"autoHarmony",1); set(p,"autoMotion",2); set(p,"dry",0);
    set(p,"humanize",0); set(p,"ambience",0); set(p,"globalSaturation",0);
    for (int voice=1; voice<=4; ++voice)
    {
        set(p,"voiceEnable"+juce::String(voice),1);
        set(p,"voiceLevel"+juce::String(voice),0.2f);
        set(p,"voiceVibrato"+juce::String(voice),0);
    }
    prepare(p,64,rate);
    const int latency=p.getLatencySamples();
    juce::AudioBuffer<float> buffer(2,64);
    juce::MidiBuffer midi;
    constexpr float phrase[] {220.0f,293.6648f,329.6276f,196.0f,440.0f,164.8138f};
    double phase=0.0, energy=0.0;
    std::array<int,4> frozenNotes {};
    bool capturedFreeze=false;
    const int blocks=(int)std::ceil(rate*2.4/64.0);
    for(int block=0;block<blocks;++block)
    {
        const double seconds=(double)(block*64)/rate;
        if(seconds>0.65 && !capturedFreeze)
        {
            set(p,"freeze",1);
            for(int voice=0;voice<4;++voice) frozenNotes[(size_t)voice]=p.currentHarmonyNotes[(size_t)voice].load();
            capturedFreeze=true;
        }
        if(seconds>0.95) set(p,"freeze",0);
        if(seconds>1.35 && seconds<1.50) set(p,"autoHarmony",0);
        else if(seconds>=1.50) set(p,"autoHarmony",1);
        const int note=(int)(seconds/0.085)%6;
        for(int n=0;n<64;++n)
        {
            phase+=juce::MathConstants<double>::twoPi*(double)phrase[note]/rate;
            if(phase>=juce::MathConstants<double>::twoPi) phase-=juce::MathConstants<double>::twoPi;
            const float x=0.09f*(float)(std::sin(phase)+0.2*std::sin(2.0*phase));
            buffer.setSample(0,n,x); buffer.setSample(1,n,x);
        }
        p.processBlock(buffer,midi);
        if(capturedFreeze && seconds>0.70 && seconds<0.94)
            for(int voice=0;voice<4;++voice)
                check(p.currentHarmonyNotes[(size_t)voice].load()==frozenNotes[(size_t)voice],
                      "Auto source compensation changed a frozen harmony target");
        for(int ch=0;ch<2;++ch) for(int n=0;n<64;++n)
        {
            const float x=buffer.getSample(ch,n);
            check(std::isfinite(x) && std::abs(x)<=0.986f,"rapid Auto notes generated invalid/unbounded audio");
            energy+=(double)x*x;
        }
    }
    check(energy>0.01,"rapid Auto phrase produced no harmony audio");
    check(p.getLatencySamples()==latency,"Auto transitions changed reported latency");
    p.reset();
    check(p.currentAutoChordDegree.load()==-1,"rapid Auto reset retained a chord");
}
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    stateTests(); mixTests(); midiTests(0); midiTests(1); bypassLatencyTest();
    mutedVoiceIsolationTest(); silenceWakeTest();
    midiBlockSizeTest();
    for(double rate : {44100.0,48000.0,96000.0})
        for(int timing : {0,1}) midiAudioPitchTest(rate,timing);
    automationStressTest(44100); automationStressTest(48000); automationStressTest(96000);
    autoInstrumentTests(44100); autoInstrumentTests(48000); autoInstrumentTests(96000);
    autoFastNoteTests(44100); autoFastNoteTests(48000); autoFastNoteTests(96000);
    uiTests(argc > 1 ? juce::File(juce::String::fromUTF8(argv[1])) : juce::File {});
    std::cout << (failures ? "Integration tests FAILED\n" : "Integration tests passed\n");
    return failures ? 1 : 0;
}
