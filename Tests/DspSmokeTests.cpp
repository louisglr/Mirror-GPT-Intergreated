#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#include "PitchDetector.h"
#include "PhaseLockedPsolaGrainVoice.h"
#include "PitchCorrector.h"
#include "VoiceFilter.h"
#include "WarmSaturator.h"
#include "MidiNoteState.h"

namespace
{
int failures = 0;

void expect(bool condition, const std::string& message)
{
    if (!condition)
    {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

double estimateFrequency(const std::vector<float>& signal, double sampleRate,
                         int firstSample)
{
    std::vector<double> risingCrossings;
    risingCrossings.reserve(signal.size() / 80);
    for (int i = juce::jmax(1, firstSample); i < (int) signal.size(); ++i)
    {
        const float before = signal[(size_t) (i - 1)];
        const float after = signal[(size_t) i];
        if (before <= 0.0f && after > 0.0f && after > before)
        {
            const double fraction = (double) -before / (double) (after - before);
            risingCrossings.push_back((double) (i - 1) + fraction);
        }
    }

    if (risingCrossings.size() < 8)
        return 0.0;
    return ((double) risingCrossings.size() - 1.0) * sampleRate
        / (risingCrossings.back() - risingCrossings.front());
}

double renderPitchShift(double sampleRate, float sourceHz, float ratio,
                        float renewalStagger = 0.0f)
{
    VoiceBuffer buffer;
    PhaseLockedPsolaGrainVoice voice;
    buffer.prepare(sampleRate, 1.0f);
    voice.prepare(sampleRate, renewalStagger);

    const int sampleCount = (int) std::lround(sampleRate * 1.5);
    std::vector<float> output((size_t) sampleCount, 0.0f);
    for (int i = 0; i < sampleCount; ++i)
    {
        const float input = 0.25f * std::sin(juce::MathConstants<float>::twoPi
            * sourceHz * (float) i / (float) sampleRate);
        buffer.write(input);
        output[(size_t) i] = voice.process(buffer, ratio, sourceHz);
        expect(std::isfinite(output[(size_t) i]), "pitch shifter emitted a non-finite sample");
    }

    return estimateFrequency(output, sampleRate, (int) std::lround(sampleRate * 0.55));
}

void testPitchDetector(double sampleRate)
{
    PitchDetector detector;
    detector.prepare(sampleRate);
    detector.setVocalRange(0);

    constexpr float sourceHz = 200.0f;
    const int sampleCount = (int) std::lround(sampleRate * 0.85);
    for (int i = 0; i < sampleCount; ++i)
    {
        float input = 0.35f * std::sin(juce::MathConstants<float>::twoPi
            * sourceHz * (float) i / (float) sampleRate);
        if (i == sampleCount / 3)
            input = std::numeric_limits<float>::quiet_NaN();
        detector.pushSample(input);
    }

    const float detected = detector.getFrequency();
    expect(std::isfinite(detected), "pitch detector frequency is non-finite");
    expect(std::abs(detected - sourceHz) < 2.0f,
           "pitch detector measured " + std::to_string(detected)
               + " Hz instead of 200 Hz at "
               + std::to_string((int) sampleRate) + " Hz");
    expect(detector.getConfidence() > 0.75f,
           "pitch detector confidence is unexpectedly low at "
               + std::to_string((int) sampleRate) + " Hz");

    detector.reset();
    expect(detector.getFrequency() == 0.0f && detector.getConfidence() == 0.0f,
           "pitch detector reset retained stale analysis");
}

void testPitchShifter()
{
    constexpr double sampleRate = 48000.0;
    const double unison = renderPitchShift(sampleRate, 200.0f, 1.0f);
    const double fine = renderPitchShift(sampleRate, 200.0f,
        std::exp2(1.0f / 1200.0f));
    const double fifth = renderPitchShift(sampleRate, 200.0f, 1.5f, 0.4f);

    expect(std::abs(unison - 200.0) < 0.8, "transparent unison is off pitch");
    // Zero-crossing estimation of a granular PSOLA signal has sideband bias;
    // the next assertion independently proves that one cent leaves unison.
    expect(std::abs(fine - 200.1156) < 0.8, "one-cent fine tune moved too far off target");
    expect(fine - unison > 0.07, "fine tuning must measurably differ from unison");
    expect(std::abs(fifth - 300.0) < 2.0, "fractional 1.5x shift did not hold 300 Hz");
}

void testInstrumentTracking()
{
    for(float hz : {65.0f,220.0f,880.0f,1700.0f})
    {
        PitchDetector detector;
        detector.prepare(48000);
        detector.setInstrumentRange();
        for(int n=0;n<48000;++n)
        {
            const double phase=juce::MathConstants<double>::twoPi*(double)hz*n/48000.0;
            detector.pushSample(0.15f*(float)(std::sin(phase)+0.4*std::sin(2*phase)+0.2*std::sin(3*phase)));
        }
        expect(std::abs(detector.getFrequency()-hz)/hz<0.015f,
            "instrument tracker missed harmonic-rich " + std::to_string(hz) + " Hz");
        expect(detector.getConfidence()>0.7f,"instrument tracker confidence too low");
        if(hz>1500)
        {
            const double shifted=renderPitchShift(48000,hz,1.5f);
            expect(std::abs(shifted-hz*1.5f)/(hz*1.5f)<0.015,
                "extended instrument PSOLA register failed");
        }
    }
}

void testMidiOwnership()
{
    MidiNoteState state;
    std::array<int, 8> notes {};
    std::array<float, 8> velocities {};
    const auto count = [&] { return state.collect(notes, velocities); };
    state.noteOn(1, 60, 0.5f); state.noteOn(2, 60, 0.8f);
    expect(count() == 1 && velocities[0] == 0.8f, "channel unison/velocity merge");
    state.noteOff(1, 60);
    expect(count() == 1, "channel 1 note-off released channel 2");
    state.sustain(2, true); state.noteOff(2, 60);
    state.sustain(1, false);
    expect(count() == 1, "channel 1 pedal released channel 2");
    state.sustain(2, false);
    expect(count() == 0, "sustain release left a stuck note");
    state.noteOn(1, 60, 1); state.noteOn(2, 64, 1);
    state.allSoundOff(1);
    expect(count() == 1 && notes[0] == 64, "channel panic leaked to other channels");
    state.sustain(2, true); state.allNotesOff(2);
    expect(count() == 1, "all-notes-off must respect sustain");
    state.allSoundOff(2);
    expect(count() == 0, "all-sound-off must ignore sustain");
    state.reset();
    for (int n = 60; n < 72; ++n) state.noteOn(1, n, 0.5f);
    expect(count() == 8, "voice palette must stay bounded");
    state.noteOff(1, 60);
    expect(count() == 8 && notes[0] == 61 && notes[7] == 68, "held overflow notes were lost");
    state.reset(); state.noteOn(1, 60, 1); state.noteOn(1, 60, 1); state.noteOff(1, 60);
    expect(count() == 0, "same-channel retrigger left a stuck note");
}

void testInterpolationBoundary()
{
    VoiceBuffer buffer;
    buffer.prepare(48000.0, 0.1f);
    for (int i = 0; i < 2048; ++i)
        buffer.write(0.5f * std::sin((float)i * 1.7f) + 0.2f * std::cos((float)i * 2.4f));
    float legacyJump = 0, refinedJump = 0;
    for (int i = 100; i < 300; ++i)
    {
        const double pos = (double)i + 0.37;
        legacyJump = juce::jmax(legacyJump, std::abs(buffer.readBandLimited(pos, 1.074999f, 0)
                                                    - buffer.readBandLimited(pos, 1.075001f, 0)));
        refinedJump = juce::jmax(refinedJump, std::abs(buffer.readBandLimited(pos, 1.074999f, 1)
                                                      - buffer.readBandLimited(pos, 1.075001f, 1)));
        expect(buffer.readBandLimited(pos, 1.0f, 1) == buffer.readInterpolated(pos), "refined unison changed");
        expect(buffer.readBandLimited(pos, 1.5f, 1) == buffer.readBandLimited(pos, 1.5f, 0), "refinement altered far shifts");
    }
    expect(legacyJump > 1.0e-3f, "boundary stimulus failed to expose the original discontinuity");
    expect(refinedJump < 1.0e-4f, "refined interpolation is discontinuous at 1.075");
}

void testSaturatorAndReset()
{
    WarmSaturator saturator;
    saturator.prepare(96000.0);
    float largest = 0.0f;
    for (int i = 0; i < 96000 * 3; ++i)
    {
        const float drive = (float) (i % 96000) / 95999.0f;
        const float input = 1.8f * std::sin(juce::MathConstants<float>::twoPi
            * 997.0f * (float) i / 96000.0f);
        const float output = saturator.process(input, drive);
        expect(std::isfinite(output), "ADAA saturator emitted a non-finite sample");
        largest = juce::jmax(largest, std::abs(output));
    }
    expect(largest < 4.0f, "ADAA saturator produced an unsafe level");
    expect(saturator.process(std::numeric_limits<float>::quiet_NaN(), 1.0f) == 0.0f,
           "ADAA saturator did not contain an invalid sample");
    expect(std::isfinite(saturator.process(0.1f, 0.5f)),
           "ADAA saturator failed to recover after reset");

    // The real-time path uses a precomputed Hermite antiderivative instead of
    // transcendental functions. Compare it with the exact ADAA equation so a
    // future CPU optimisation cannot silently change the saturation colour.
    saturator.prepare(48000.0);
    constexpr float amount = 0.73f;
    const double drive = 1.0 + 2.4 * (double) amount;
    const double bias = 0.070 * (double) amount;
    const double biasValue = std::tanh(drive * bias);
    const double normaliser = juce::jmax(0.1, std::tanh(drive));
    const double compensation = 1.0 / (1.0 + 0.10 * (double) amount);
    const float dcCoefficient = 1.0f - std::exp(
        -juce::MathConstants<float>::twoPi * 18.0f / 48000.0f);
    float dcState = 0.0f, shapedDcState = 0.0f, previousAc = 0.0f;
    float maximumCurveError = 0.0f;
    const auto exactLogCosh = [] (double x)
    {
        const double magnitude = std::abs(x);
        return magnitude + std::log1p(std::exp(-2.0 * magnitude))
            - 0.6931471805599453094;
    };
    const auto exactShape = [=] (double x)
    {
        return (std::tanh((x + bias) * drive) - biasValue) / normaliser;
    };
    const auto exactAntiDerivative = [=] (double x)
    {
        return (exactLogCosh((x + bias) * drive) / drive - x * biasValue)
            / normaliser;
    };
    for (int i = 0; i < 48000; ++i)
    {
        const float input = 0.72f * std::sin(juce::MathConstants<float>::twoPi
            * 997.0f * (float) i / 48000.0f);
        dcState += dcCoefficient * (input - dcState);
        const float ac = input - dcState;
        const float delta = ac - previousAc;
        const float shaped = std::abs(delta) < 1.0e-4f
            ? (float) exactShape(0.5 * (double) (previousAc + ac))
            : (float) ((exactAntiDerivative((double) ac)
                - exactAntiDerivative((double) previousAc)) / (double) delta);
        previousAc = ac;
        shapedDcState += dcCoefficient * (shaped - shapedDcState);
        const float exactOutput = input + (float) ((((double) shaped
            - (double) shapedDcState) * compensation - (double) input)
                * (double) amount);
        const float tableOutput = saturator.process(input, amount);
        maximumCurveError = juce::jmax(maximumCurveError,
            std::abs(tableOutput - exactOutput));
    }
    expect(maximumCurveError < 5.0e-4f,
           "fast ADAA curve drifted from its exact reference by "
               + std::to_string(maximumCurveError));

    VoiceBuffer buffer;
    buffer.prepare(48000.0, 0.1f);
    for (int i = 0; i < 512; ++i)
        buffer.write(1.0f);
    buffer.reset();
    expect(buffer.getWriteHead() == 0, "voice history reset retained its write head");
    expect(std::abs(buffer.readInterpolated(-1.0)) < 1.0e-8f,
           "voice history reset retained stale audio");
    for (int i = 0; i < 32; ++i)
        buffer.write(0.25f);
    expect(std::abs(buffer.readInterpolated(15.0) - 0.25f) < 1.0e-5f,
           "voice history did not recover after its O(1) reset");
    expect(std::abs(buffer.readInterpolated(-1.0)) < 1.0e-8f,
           "voice history exposed pre-reset circular-buffer contents");
}

void testVoiceFilterResponse()
{
    for (const double sr : { 44100.0, 48000.0, 96000.0, 176400.0, 192000.0 })
    {
        // Start from the default 100 Hz cutoff so each case exercises the
        // coefficient ramp. 100 -> 110 Hz could become unstable at 192 kHz.
        for (const double hp : { 35.0, 110.0 })
        {
            VoiceFilter filter;
            filter.prepare(sr);
            filter.setCutoffs((float) hp, 12000.0f);
            const double tone = hp == 35.0 ? hp : 440.0;
            const auto context = " at " + std::to_string((int) sr) + " Hz, HP "
                + std::to_string((int) hp) + " Hz";
            // Both tones complete an integer number of cycles in 200 ms.
            const int window = (int) std::lround(0.2 * sr);
            double inputPower = 0.0, outputPower = 0.0;
            bool bounded = true;
            for (int i = 0; i < 2 * window; ++i)
            {
                const double x = 0.1 * std::sin(juce::MathConstants<double>::twoPi
                    * tone * (double) i / sr);
                const double y = filter.process((float) x, 0.0f);
                bounded = bounded && std::isfinite(y) && std::abs(y) < 0.25;
                if (i >= window)
                {
                    inputPower += x * x;
                    outputPower += y * y;
                }
            }
            expect(bounded, "voice filter produced an unsafe transient" + context);

            // Independent, bilinear-warped Butterworth magnitude prediction.
            // At 35 Hz this checks the -3.01 dB corner, at 440 Hz the passband.
            const auto warped = [sr] (double hz)
            {
                return std::tan(juce::MathConstants<double>::pi * hz / sr);
            };
            const double expected = 1.0 / std::sqrt(
                (1.0 + std::pow(warped(hp) / warped(tone), 4))
                * (1.0 + std::pow(warped(tone) / warped(12000.0), 4)));
            const double measured = std::sqrt(outputPower / inputPower);
            expect(std::abs(measured - expected) < 1.0e-4,
                   "voice filter settled gain " + std::to_string(measured)
                       + " differs from " + std::to_string(expected) + context);

            bool decayed = true;
            for (int i = 0; i < window; ++i)
            {
                const float y = filter.process(0.0f, 0.0f);
                if (i >= 3 * window / 4)
                    decayed = decayed && std::abs(y) < 1.0e-6f;
            }
            expect(decayed, "voice filter continued ringing after silence" + context);
            filter.reset();
            expect(filter.process(0.0f) == 0.0f, "voice filter reset retained audio" + context);
        }
    }
}

void testDefensiveRecovery()
{
    const float nan = std::numeric_limits<float>::quiet_NaN();

    VoiceFilter filter;
    filter.prepare(48000.0);
    filter.setCutoffs(nan, nan);
    for (int i = 0; i < 4096; ++i)
    {
        const float input = 0.3f * std::sin(juce::MathConstants<float>::twoPi
            * 440.0f * (float) i / 48000.0f);
        expect(std::isfinite(filter.process(input)),
               "voice filter was poisoned by an invalid cutoff");
    }
    filter.setCutoffs(120.0f, 9000.0f);
    expect(std::isfinite(filter.process(0.1f)),
           "voice filter did not accept a valid target after invalid automation");

    expect(PitchCorrector::nearestScaleMidi(nan, 0, PitchCorrector::Major) == 69,
           "scale quantiser did not contain invalid pitch input");
    expect(std::isfinite(PitchCorrector::midiToFreq(std::numeric_limits<int>::max())),
           "MIDI-to-frequency conversion did not clamp an invalid note range");

    // Lifecycle guards are intentionally cheap, but they prevent malformed
    // hosts or validation tools from indexing unprepared buffers.
    VoiceBuffer unpreparedBuffer;
    unpreparedBuffer.write(1.0f);
    expect(unpreparedBuffer.readInterpolated(0.0) == 0.0f,
           "unprepared voice history did not fail closed");
    PitchDetector unpreparedDetector;
    unpreparedDetector.pushSample(1.0f);
    expect(unpreparedDetector.getFrequency() == 0.0f,
           "unprepared pitch detector did not fail closed");
    PhaseLockedPsolaGrainVoice unpreparedVoice;
    expect(unpreparedVoice.process(unpreparedBuffer, 1.5f, 200.0f) == 0.0f,
           "unprepared PSOLA voice did not fail closed");
    WarmSaturator unpreparedSaturator;
    expect(unpreparedSaturator.process(0.1f, 0.5f) == 0.0f,
           "unprepared saturator did not fail closed");
}
}

int main()
{
    testPitchDetector(22050.0);
    testPitchDetector(24000.0);
    testPitchDetector(29400.0);
    testPitchDetector(44100.0);
    testPitchDetector(48000.0);
    testPitchDetector(96000.0);
    testPitchDetector(192000.0);
    testPitchShifter();
    testInstrumentTracking();
    testMidiOwnership();
    testInterpolationBoundary();
    testSaturatorAndReset();
    testVoiceFilterResponse();
    testDefensiveRecovery();

    if (failures != 0)
    {
        std::cerr << failures << " MIRROR DSP smoke test(s) failed.\n";
        return 1;
    }

    std::cout << "MIRROR DSP smoke tests passed.\n";
    return 0;
}
