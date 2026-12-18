#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <vector>

#include "AutoHarmonyVoice.h"
#include "PitchDetector.h"

namespace
{
constexpr double pi = 3.1415926535897932384626433832795;
int failures = 0;

void expect(bool condition, const char* message)
{
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}

float tone(double& phase, double hz, double rate, bool harmonics = false)
{
    const float sample = (float) (0.18 * (std::sin(phase) + (harmonics
        ? 0.4 * std::sin(2.0 * phase) + 0.2 * std::sin(3.0 * phase) : 0.0)));
    phase = std::fmod(phase + 2.0 * pi * hz / rate, 2.0 * pi);
    return sample;
}

void staticRanges(double rate)
{
    const std::array<std::array<float, 3>, 7> notes {{{65, 220, 880}, {65, 110, 220},
        {85, 180, 300}, {110, 220, 480}, {165, 330, 660}, {230, 440, 880}, {65, 880, 1700}}};
    for (int range = 0; range < (int) notes.size(); ++range)
        for (float hz : notes[(size_t) range])
        {
            PitchDetector detector;
            detector.prepare(rate);
            detector.setEnhancedTracking(true);
            if (range == 6) detector.setInstrumentRange();
            else detector.setVocalRange(range);
            double phase = 0.0;
            const int count = (int) std::lround(rate * 0.40);
            for (int n = 0; n < count; ++n)
                detector.pushSample(tone(phase, hz, rate, true));
            expect(std::abs(detector.getTrackedFrequency() - hz) / hz < 0.015f,
                "recent-aligned detector missed a static range/harmonic source");
            expect(detector.getConfidence() > 0.70f,
                "recent-aligned static range confidence too low");
            const double age = (double) (count - 1) - detector.getEstimateSourcePosition();
            expect(std::isfinite(age) && age > 0.0 && age < rate * 0.12,
                "detector timestamp is outside the completed source frame");
        }
}

void tuningAndRangeEdges(double rate)
{
    // Test every completed frame after warm-up. A single final reading could
    // conceal intermittent rejections at an exact boundary, or the detector's
    // two-frame unvoiced hold could conceal a missed pitch.
    constexpr std::array<std::array<float, 2>, 7> ranges {{{55, 1100}, {55, 250},
        {75, 350}, {95, 550}, {145, 750}, {210, 1100}, {55, 2000}}};
    double worstCents = 0.0;
    const auto check = [&](int range, float hz, bool harmonics, bool inRange)
    {
        PitchDetector detector;
        detector.prepare(rate);
        detector.setEnhancedTracking(true);
        if (range == 6) detector.setInstrumentRange();
        else detector.setVocalRange(range);
        double phase = 0.37;
        int frames = 0;
        bool valid = true;
        const int warm = (int) std::lround(0.14 * rate);
        const int count = (int) std::lround(0.23 * rate);
        for (int n = 0; n < count; ++n)
        {
            const auto revision = detector.getRevision();
            detector.pushSample(tone(phase, hz, rate, harmonics));
            if (n < warm || revision == detector.getRevision()) continue;
            ++frames;
            const float tracked = detector.getTrackedFrequency();
            if (inRange)
            {
                const double cents = tracked > 0.0f
                    ? std::abs(1200.0 * std::log2((double) tracked / hz))
                    : std::numeric_limits<double>::infinity();
                worstCents = std::max(worstCents, cents);
                valid = valid && cents < 1.0 && detector.getConfidence() > 0.70f
                    && tracked >= ranges[(size_t) range][0] && tracked <= ranges[(size_t) range][1];
            }
            else
                valid = valid && tracked == 0.0f && detector.getConfidence() == 0.0f;
        }
        if (!valid || frames < 5)
            std::cerr << "Range " << range << ", " << hz << " Hz at " << rate
                      << " Hz, harmonics " << harmonics << ", frames " << frames << '\n';
        expect(valid && frames >= 5, "enhanced tuning or range rejection regressed");
    };

    for (int range = 0; range < (int) ranges.size(); ++range)
    {
        const auto bounds = ranges[(size_t) range];
        check(range, bounds[0], true, true);
        check(range, bounds[1], true, true);
        check(range, bounds[0] * 0.995f, true, false);
        check(range, bounds[1] * 1.005f, true, false);
    }
    for (bool harmonics : {false, true})
    {
        check(5, 880.0f, harmonics, true);
        check(6, 1700.0f, harmonics, true);
        check(6, 1990.0f, harmonics, true);
        if (rate == 22050.0)
        {
            check(6, 1997.0f, harmonics, true); // near the 5.5-sample half bin
            check(6, 1000.0f, harmonics, true); // genuine lower octave
        }
    }
    std::cout << "Enhanced sustained tuning " << rate << " Hz, worst " << worstCents << " ct\n";
}

void octavesAndSilence(double rate)
{
    PitchDetector detector;
    detector.prepare(rate);
    detector.setEnhancedTracking(true);
    double phase = 0.0;
    for (float hz : {110.0f, 220.0f, 440.0f, 220.0f, 110.0f})
    {
        bool settled = true;
        for (int n = 0; n < (int) std::lround(rate * 0.20); ++n)
        {
            detector.pushSample(tone(phase, hz, rate, true));
            if (n > (int) std::lround(rate * 0.13))
                settled = settled && std::abs(detector.getTrackedFrequency() - hz) / hz < 0.02f;
        }
        expect(settled, "recent detector did not settle on an octave leap");
    }
    std::uint32_t random = 0x12345678;
    for (int n = 0; n < (int) std::lround(rate * 0.25); ++n)
    {
        random ^= random << 13; random ^= random >> 17; random ^= random << 5;
        detector.pushSample((float) ((double) random / 4294967296.0 - 0.5) * 0.2f);
    }
    expect(detector.getConfidence() < 0.35f,
        "uncorrelated noise is reported as a reliable note");
    for (int n = 0; n < (int) std::lround(rate * 0.25); ++n)
        detector.pushSample(n == 32 ? std::numeric_limits<float>::quiet_NaN() : 0.0f);
    expect(detector.getFrequency() == 0.0f && detector.getTrackedFrequency() == 0.0f,
        "silence retains a stale enhanced pitch");
    expect(detector.getEstimateSourcePosition() < 0.0,
        "silence retains a stale valid-estimate timestamp");
    detector.reset();
    expect(detector.getEstimateSourcePosition() < 0.0,
        "reset retains a stale source timestamp");
}

double transientError(const std::vector<float>& audio, double rate,
                      int first, int last, float target)
{
    std::vector<double> crossings;
    for (int n = std::max(1, first); n < last; ++n)
    {
        const float before = audio[(size_t) n - 1], after = audio[(size_t) n];
        if (before <= 0.0f && after > 0.0f)
            crossings.push_back((double) n - 1.0 - (double) before / (double) (after - before));
    }
    if (crossings.size() < 3) return std::numeric_limits<double>::infinity();
    double total = 0.0;
    for (size_t i = 1; i < crossings.size(); ++i)
        total += std::abs(1200.0 * std::log2(rate / (crossings[i] - crossings[i - 1]) / target));
    return total / (double) (crossings.size() - 1);
}

void heldHarmony(double rate)
{
    VoiceBuffer buffer;
    buffer.prepare(rate);
    std::array<PitchDetector, 2> detectors;
    std::array<AutoSourcePitch, 2> controls;
    std::array<PhaseLockedPsolaGrainVoice, 2> readers;
    std::array<AutoHarmonyVoice, 2> harmonies;
    for (size_t i = 0; i < detectors.size(); ++i)
    {
        detectors[i].prepare(rate);
        detectors[i].setEnhancedTracking(i == 1);
        controls[i].prepare(rate);
        readers[i].prepare(rate, 0.37f);
        harmonies[i].prepare(rate, 0.37f);
    }
    const int warm = (int) std::lround(rate * 0.5), phrase = (int) std::lround(rate * 0.12);
    const std::array<float, 6> notes {330.0f, 220.0f, 293.66477f, 261.62557f, 330.0f, 220.0f};
    const int count = warm + phrase * (int) notes.size() + (int) std::lround(rate * 0.18);
    std::array<std::vector<float>, 2> output;
    for (auto& audio : output) audio.resize((size_t) count);
    double phase = 0.0;
    bool finite = true;
    for (int n = 0; n < count; ++n)
    {
        const int section = n < warm ? -1 : std::min((n - warm) / phrase, (int) notes.size() - 1);
        const float hz = section < 0 ? 220.0f : notes[(size_t) section];
        const float input = tone(phase, hz, rate);
        buffer.write(input);
        for (size_t i = 0; i < detectors.size(); ++i)
        {
            detectors[i].pushSample(input);
            if (detectors[i].getConfidence() > 0.45f)
                controls[i].setTarget(detectors[i].getTrackedFrequency());
            const float source = controls[i].getNextValue();
            const float value = harmonies[i].process(readers[i], buffer, 440.0f,
                source, source, 1.0f, 1.0f);
            finite = finite && std::isfinite(value) && std::abs(value) < 0.6f;
            output[i][(size_t) n] = value;
        }
    }
    expect(finite, "recent source compensation produces invalid/excessive audio");
    std::array<double, 2> error {};
    for (size_t i = 0; i < error.size(); ++i)
    {
        for (int note = 0; note < (int) notes.size(); ++note)
        {
            const int start = warm + note * phrase + readers[i].getLatencySamples();
            error[i] += transientError(output[i], rate,
                start + (int) std::lround(rate * 0.010),
                start + (int) std::lround(rate * 0.075), 440.0f);
        }
        error[i] /= (double) notes.size();
    }
    std::cout << "Held harmony " << rate << " Hz: classic " << error[0]
        << " ct, recent " << error[1] << " ct\n";
    // Build 46 measured 43.4, 9.1 and 17.1 cents on these synthetic
    // transitions. A single 55-cent threshold missed a 48 kHz regression
    // to 29 cents when testing short-period interpolation.
    const double limit = rate == 48000.0 ? 15.0 : rate == 96000.0 ? 25.0 : 55.0;
    expect(error[1] < limit,
        "recent detector source changes exceed held-harmony transient error bound");
    expect(error[1] < error[0] * 0.5,
        "recent detector did not halve held-harmony transition error");
}

void liveQualitySwitch(double rate)
{
    PitchDetector detector;
    detector.prepare(rate);
    double phase = 0.0;
    bool valid = true;
    std::uint32_t lastRevision = 0;
    int estimates = 0;
    for (int n = 0; n < (int) rate; ++n)
    {
        if (n % 127 == 0) detector.setEnhancedTracking((n / 127) % 2 == 0);
        detector.pushSample(tone(phase, 220.0, rate, true));
        if (detector.getRevision() != lastRevision)
        {
            lastRevision = detector.getRevision();
            if (n > (int) std::lround(rate * 0.2))
            {
                ++estimates;
                valid = valid && std::abs(detector.getTrackedFrequency() - 220.0f) < 2.0f
                    && detector.getConfidence() > 0.7f;
            }
        }
    }
    expect(valid && estimates > 40,
        "live quality switches reset history, corrupt frames or stop detector progress");
}
}

int main()
{
    tuningAndRangeEdges(22050.0);
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        staticRanges(rate);
        tuningAndRangeEdges(rate);
        octavesAndSilence(rate);
        heldHarmony(rate);
        liveQualitySwitch(rate);
    }
    if (failures != 0) std::cerr << failures << " pitch timing tests failed\n";
    else std::cout << "All pitch timing tests passed\n";
    return failures == 0 ? 0 : 1;
}
