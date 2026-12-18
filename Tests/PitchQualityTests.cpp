#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

#include "PhaseLockedPsolaGrainVoice.h"
#include "VoiceBuffer.h"

namespace
{
constexpr double pi = 3.1415926535897932384626433832795;
int failures = 0;

void expect(bool condition, const char* message)
{
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}

double amplitudeAt(const std::vector<float>& audio, double cyclesPerSample,
                   int first = 0)
{
    double real = 0.0, imaginary = 0.0;
    const int count = (int) audio.size() - first;
    for (int n = first; n < (int) audio.size(); ++n)
    {
        const double phase = 2.0 * pi * cyclesPerSample * (double) n;
        real += (double) audio[(size_t) n] * std::cos(phase);
        imaginary -= (double) audio[(size_t) n] * std::sin(phase);
    }
    return 2.0 * std::hypot(real, imaginary) / (double) std::max(1, count);
}

double decibels(double amplitude) { return 20.0 * std::log10(std::max(1.0e-12, amplitude)); }

void markerEndpoints()
{
    VoiceBuffer buffer;
    buffer.prepare(48000.0);
    // Exactly representable triangle: its filtered rising zero is exactly at
    // each multiple of 32. Testing only sampled sinusoids missed this case.
    for (int n = 0; n < 512; ++n)
    {
        const int phase = n % 32;
        const int sample = phase < 8 ? phase : (phase < 24 ? 16 - phase : phase - 32);
        buffer.write((float) sample * 0.0625f);
    }
    for (int crossing : {64, 96, 128, 256, 384})
    {
        const double marker = buffer.findRisingPitchMarkAtOrBefore((double) crossing + 3.5, 40);
        expect(marker == (double) crossing, "integer-zero marker coordinate changed");
        expect(buffer.isValidRisingPitchMark(marker), "integer-zero rising mark rejects itself");
        expect(!buffer.isValidRisingPitchMark(marker + 0.5), "positive fractional interval fabricated a rising mark");
    }

    buffer.reset();
    // A negative plateau, a long zero plateau, then a positive plateau. The
    // centred smoother starts rising two samples before the raw positive step.
    for (int n = 0; n < 96; ++n)
        buffer.write(n < 32 ? -0.5f : (n < 48 ? 0.0f : 0.5f));
    const double plateau = buffer.findRisingPitchMarkAtOrBefore(55.0, 40);
    expect(plateau == 45.0, "zero-plateau end has the wrong marker coordinate");
    expect(buffer.isValidRisingPitchMark(plateau), "zero-plateau rising mark rejects itself");
    expect(!buffer.isValidRisingPitchMark(40.0), "interior of a zero plateau validates as a rising mark");
    expect(!buffer.isValidRisingPitchMark(-1.0), "unavailable negative history validates as a mark");
    buffer.reset();
    expect(!buffer.isValidRisingPitchMark(plateau), "reset exposes a stale pitch mark");
    for (int n = 0; n < 96; ++n) buffer.write(0.0f);
    expect(!buffer.isValidRisingPitchMark(45.0), "silence fabricated a pitch mark");
}

struct ReadPair
{
    VoiceBuffer classic, enhanced;
    void prepare(double rate)
    {
        classic.prepare(rate);
        enhanced.prepare(rate);
        enhanced.setEnhancedResampling(true);
    }
    void write(float value) { classic.write(value); enhanced.write(value); }
};

std::array<double, 2> resampledAmplitude(double rate, float ratio, double inputCycles,
                                       double initialPhase)
{
    ReadPair pair;
    pair.prepare(rate);
    constexpr int outputSamples = 4096;
    const int historySamples = 20000;
    for (int n = 0; n < historySamples; ++n)
        pair.write(0.5f * (float) std::sin(2.0 * pi * inputCycles * (double) n));
    std::vector<float> classic((size_t) outputSamples), enhanced((size_t) outputSamples);
    for (int n = 0; n < outputSamples; ++n)
    {
        const double position = 1000.0 + initialPhase + (double) n * (double) ratio;
        classic[(size_t) n] = pair.classic.readBandLimited(position, ratio, 1.0f);
        enhanced[(size_t) n] = pair.enhanced.readBandLimited(position, ratio, 1.0f);
        expect(pair.classic.readBandLimited(position, ratio, 0.0f)
            == pair.enhanced.readBandLimited(position, ratio, 0.0f),
            "enhanced revision changed Original interpolation");
    }
    const double outputCycles = inputCycles * (double) ratio;
    return {amplitudeAt(classic, outputCycles) / 0.5,
            amplitudeAt(enhanced, outputCycles) / 0.5};
}

void antialiasSpectra()
{
    struct Probe { float ratio; double inputCycles; double minimumReductionDb; double maximumAliasDb; };
    // Frequencies are fractions of the source sample rate; every probe folds
    // to an audible output frequency. These exercise actual prepared tables,
    // phase/cutoff interpolation and sample reads, not a copied filter model.
    const std::array<Probe, 5> probes {{{1.5f, 20.0 / 48.0, 25.0, -42.0},
        {2.0f, 18.0 / 48.0, 25.0, -48.0},
        {4.0f, 6.6 / 48.0, 20.0, -30.0},
        {4.0f, 7.5 / 48.0, 35.0, -48.0},
        {4.0f, 10.0 / 48.0, 35.0, -55.0}}};
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (const auto& probe : probes)
            for (double phase : {0.0, 0.37})
            {
                const auto amplitudes = resampledAmplitude(rate, probe.ratio, probe.inputCycles, phase);
                const double classicDb = decibels(amplitudes[0]);
                const double enhancedDb = decibels(amplitudes[1]);
                expect(classicDb - enhancedDb > probe.minimumReductionDb,
                    "enhanced upward shift did not reduce the measured alias sufficiently");
                expect(enhancedDb < probe.maximumAliasDb,
                    "enhanced upward shift exceeds its absolute alias bound");
                std::cout << "Alias " << rate << " Hz, ratio " << probe.ratio
                    << ", source " << probe.inputCycles * rate << " Hz, phase " << phase
                    << ": classic " << classicDb << " dB, enhanced " << enhancedDb << " dB\n";
            }
    for (float ratio : {1.1f, 1.5f, 2.0f, 4.0f})
    {
        const auto amplitudes = resampledAmplitude(48000.0, ratio, 0.25 / (double) ratio, 0.37);
        expect(decibels(amplitudes[1]) > -0.3 && decibels(amplitudes[1]) < 0.15,
            "enhanced resampler damaged the useful output passband");
    }
}

void transitionsAndSupport()
{
    ReadPair pair;
    pair.prepare(48000.0);
    for (int n = 0; n < 16000; ++n)
        pair.write(0.5f * std::sin((float) n * 1.7f) + 0.2f * std::cos((float) n * 2.4f));
    for (int n = 1000; n < 1020; ++n)
    {
        const double position = (double) n + 0.37;
        expect(pair.enhanced.readBandLimited(position, 1.0f, 1.0f)
            == pair.enhanced.readInterpolated(position), "enhanced unison is not transparent");
        for (float ratio : {1.05f, 1.075f, 1.1f})
            expect(std::abs(pair.enhanced.readBandLimited(position, ratio - 0.000001f, 1.0f)
                - pair.enhanced.readBandLimited(position, ratio + 0.000001f, 1.0f)) < 0.0001f,
                "enhanced interpolation has an audible boundary step");
        for (int band = 1; band < 47; ++band)
        {
            const double cutoff = 0.20 + 0.80 * (double) band / 47.0;
            const float ratio = (float) ((0.76 + std::sqrt(0.76 * 0.76 + 0.96 * cutoff)) / (2.0 * cutoff));
            if (ratio > 1.1f && ratio < 4.0f)
                expect(std::abs(pair.enhanced.readBandLimited(position, ratio - 0.000001f, 1.0f)
                    - pair.enhanced.readBandLimited(position, ratio + 0.000001f, 1.0f)) < 0.0001f,
                    "adaptive kernel support causes a cutoff-bank discontinuity");
        }
    }

    // Setting the block-level option itself cannot jump an already audible
    // reader. The common writer supplies a bounded 20 ms interpolation.
    const double position = 1000.37;
    float previous = pair.classic.readBandLimited(position, 4.0f, 1.0f);
    const float initial = previous;
    pair.classic.setEnhancedResampling(true);
    expect(pair.classic.readBandLimited(position, 4.0f, 1.0f) == previous,
        "revision setter jumps the interpolation output");
    float maximumStep = 0.0f;
    for (int n = 0; n < 1100; ++n)
    {
        pair.classic.write(0.0f);
        const float output = pair.classic.readBandLimited(position, 4.0f, 1.0f);
        maximumStep = std::max(maximumStep, std::abs(output - previous));
        previous = output;
    }
    expect(std::abs(previous - pair.enhanced.readBandLimited(position, 4.0f, 1.0f)) < 1.0e-6f,
        "revision crossfade does not finish at the enhanced reader");
    expect(maximumStep <= std::abs(previous - initial) / 950.0f + 1.0e-6f,
        "revision crossfade has an unbounded output step");

    // A 64-tap centred reader needs at most 32 future source samples. Compare
    // a fully populated reference against a streaming buffer whose latest
    // available sample is exactly the safety margin's final positive tap.
    VoiceBuffer streaming, reference;
    streaming.prepare(48000.0); reference.prepare(48000.0);
    streaming.setEnhancedResampling(true); reference.setEnhancedResampling(true);
    for (int n = 0; n < 2400; ++n)
    {
        const float value = 0.5f * std::sin((float) n * 0.97f);
        reference.write(value);
        if (n < 2200) streaming.write(value);
    }
    const double safePosition = 2200.0 - 33.0 + 0.75;
    expect(streaming.readBandLimited(safePosition, 4.0f, 1.0f)
        == reference.readBandLimited(safePosition, 4.0f, 1.0f),
        "maximum enhanced kernel reads unwritten input despite the 32-sample safety margin");
    streaming.reset();
    expect(streaming.readBandLimited(safePosition, 4.0f, 1.0f) == 0.0f,
        "enhanced resampling reveals stale samples after reset");
}

void harmonicSource()
{
    constexpr double rate = 48000.0;
    constexpr float sourceHz = 200.0f, ratio = 1.5f;
    VoiceBuffer buffer;
    PhaseLockedPsolaGrainVoice voice;
    buffer.prepare(rate); buffer.setEnhancedResampling(true);
    voice.prepare(rate, 0.37f);
    std::vector<float> output(48000);
    float peak = 0.0f;
    for (int n = 0; n < (int) output.size(); ++n)
    {
        const double phase = 2.0 * pi * sourceHz * (double) n / rate;
        // A weak fundamental and dominant third harmonic deliberately expose
        // the multiple-zero-crossing case that a sine-only test cannot cover.
        const float input = (float) (0.10 * std::sin(phase) + 0.28 * std::sin(3.0 * phase)
            + 0.08 * std::sin(5.0 * phase));
        buffer.write(input);
        const float value = voice.process(buffer, ratio, sourceHz, 1.0f);
        output[(size_t) n] = value;
        peak = std::max(peak, std::abs(value));
        expect(std::isfinite(value), "harmonic-rich input produced non-finite audio");
    }
    const double fundamental = amplitudeAt(output, (double) sourceHz * ratio / rate, 24000);
    const double third = amplitudeAt(output, (double) sourceHz * ratio * 3.0 / rate, 24000);
    expect(peak < 0.65f, "harmonic-rich input produced excessive peaks");
    expect(fundamental > 0.09 && fundamental < 0.11 && third > 0.25 && third < 0.31,
        "harmonic-rich source lost the intended fundamental/third harmonic");
    std::cout << "Harmonic-rich 200 -> 300 Hz: fundamental " << fundamental
        << ", third harmonic " << third << ", peak " << peak << '\n';
}
}

int main()
{
    markerEndpoints();
    antialiasSpectra();
    transitionsAndSupport();
    harmonicSource();
    if (failures != 0) std::cerr << failures << " pitch quality checks failed\n";
    else std::cout << "All pitch quality checks passed\n";
    return failures == 0 ? 0 : 1;
}
