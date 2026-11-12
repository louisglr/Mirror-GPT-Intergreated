#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

#include "AutoHarmonyVoice.h"
#include "PitchDetector.h"

namespace
{
constexpr double tau = 6.283185307179586476925286766559;
constexpr float amplitude = 0.18f;
int failures = 0;

void expect(bool condition, const char* message)
{
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}

int samples(double rate, double seconds)
{ return std::max(1, (int) std::lround(rate * seconds)); }

float tone(double& phase, float hz, double rate)
{
    const float value = amplitude * (float) std::sin(phase);
    phase += tau * (double) hz / rate;
    if (phase >= tau) phase = std::fmod(phase, tau);
    return value;
}

double cents(double measured, double target)
{
    return measured > 0.0 && target > 0.0
        ? 1200.0 * std::log2(measured / target)
        : std::numeric_limits<double>::infinity();
}

std::vector<double> crossings(const std::vector<float>& signal, int first, int last)
{
    std::vector<double> result;
    first = std::max(1, first);
    last = std::min((int) signal.size(), last);
    result.reserve((std::size_t) std::max(0, last - first) / 20);
    for (int n = first; n < last; ++n)
    {
        const float before = signal[(std::size_t) n - 1];
        const float after = signal[(std::size_t) n];
        if (before <= 0.0f && after > 0.0f && after > before)
            result.push_back((double) n - 1.0 + (double) -before / (double) (after - before));
    }
    return result;
}

double frequency(const std::vector<float>& signal, double rate, int first, int last)
{
    const auto positions = crossings(signal, first, last);
    if (positions.size() < 3) return 0.0;
    return (double) (positions.size() - 1) * rate / (positions.back() - positions.front());
}

double meanAbsolutePitchError(const std::vector<float>& signal, double rate,
                             float target, int first, int last)
{
    const auto positions = crossings(signal, first, last);
    if (positions.size() < 3) return std::numeric_limits<double>::infinity();
    double sum = 0.0;
    for (std::size_t i = 1; i < positions.size(); ++i)
        sum += std::abs(cents(rate / (positions[i] - positions[i - 1]), target));
    return sum / (double) (positions.size() - 1);
}

void sourceCompensation(double rate)
{
    AutoSourcePitch controller;
    controller.prepare(rate);
    expect(controller.getNextValue() == 0.0f, "source controller starts with a stale pitch");
    controller.setTarget(std::numeric_limits<float>::quiet_NaN());
    expect(controller.getNextValue() == 0.0f, "invalid first source estimate seeded the controller");
    controller.setTarget(220.0f);
    expect(controller.getNextValue() == 220.0f, "first valid source pitch did not enter immediately");
    const int ramp = samples(rate, 0.002);
    float previous = 220.0f;
    controller.setTarget(330.0f);
    for (int n = 0; n < ramp; ++n)
    {
        // A repeated detector value must not restart a two-millisecond ramp.
        controller.setTarget(330.0f);
        const float current = controller.getNextValue();
        expect(std::isfinite(current) && current >= previous && current <= 330.0f,
               "source compensation ramp overshot or reversed");
        previous = current;
    }
    expect(previous == 330.0f, "source compensation did not finish in exactly two milliseconds");
    constexpr float target = 440.0f;
    expect(std::abs((target / previous) * 330.0f - target) < 0.0001f,
           "fixed harmony pitch follows a source note after compensation settles");
    float oldRatio = target / 220.0f;
    const float coefficient = 1.0f - std::exp(-1.0f / (float) (rate * 0.032));
    for (int n = 0; n < ramp; ++n)
        oldRatio += (target / 330.0f - oldRatio) * coefficient;
    expect(std::abs(cents(oldRatio * 330.0f, target)) > 300.0,
           "legacy comparison no longer exposes source-compensation glide");
    controller.setTarget(220.0f);
    for (int n = 0; n < ramp; ++n) previous = controller.getNextValue();
    expect(previous == 220.0f, "downward source step did not settle");
    for (float invalid : { 0.0f, -1.0f, 54.0f, 2201.0f,
                           std::numeric_limits<float>::infinity(),
                           -std::numeric_limits<float>::infinity(),
                           std::numeric_limits<float>::quiet_NaN() })
    {
        controller.setTarget(invalid);
        expect(controller.getNextValue() == 220.0f, "invalid source pitch was not held safely");
    }
    controller.setTarget(330.0f);
    for (int n = 0; n < ramp / 2; ++n) (void) controller.getNextValue();
    controller.setTarget(280.0f);
    for (int n = 0; n < ramp; ++n) previous = controller.getNextValue();
    expect(previous == 280.0f, "interrupted compensation ramp did not reach the latest estimate");
    controller.reset();
    expect(controller.getNextValue() == 0.0f, "source reset retained a pitch");
    controller.setTarget(55.0f);
    expect(controller.getNextValue() == 55.0f, "lowest valid source frequency rejected");
    controller.setTarget(2200.0f);
    for (int n = 0; n < ramp; ++n) previous = controller.getNextValue();
    expect(previous == 2200.0f, "highest valid source frequency rejected");
}

struct Rig
{
    explicit Rig(double sampleRate, float stagger = 0.37f) : rate(sampleRate)
    {
        buffer.prepare(rate, 0.5f);
        primary.prepare(rate, stagger);
        harmony.prepare(rate, stagger);
    }
    float tick(float target, float source, bool accept = true)
    {
        buffer.write(tone(phase, source, rate));
        return harmony.process(primary, buffer, target, source, source, 1.0f, 1.0f, accept);
    }
    void warm(float target, float source)
    { for (int n = 0; n < samples(rate, 0.22); ++n) (void) tick(target, source); }
    double rate;
    double phase = 0.0;
    VoiceBuffer buffer;
    PhaseLockedPsolaGrainVoice primary;
    AutoHarmonyVoice harmony;
};

void stationaryEquivalence(double rate)
{
    for (float source : { 65.0f, 220.0f, 1700.0f })
        for (float ratio : { 0.75f, 1.0f, 1.5f })
        {
            Rig rig(rate);
            PhaseLockedPsolaGrainVoice direct;
            direct.prepare(rate, 0.37f);
            const float target = source * ratio;
            float maximumError = 0.0f;
            bool finite = true;
            for (int n = 0; n < samples(rate, 0.24); ++n)
            {
                const float actual = rig.tick(target, source);
                const float reference = direct.process(rig.buffer, target / source, source, 1.0f);
                maximumError = std::max(maximumError, std::abs(actual - reference));
                finite = finite && std::isfinite(actual) && std::abs(actual) < 0.6f;
            }
            expect(finite, "stationary Auto wrapper emitted non-finite or unbounded audio");
            expect(maximumError <= 1.0e-7f, "stationary Auto wrapper changed the original PSOLA sound");
            expect(!rig.harmony.isTransitioning(), "unchanged target repeatedly started a fade");
            expect(rig.primary.getLatencySamples() == direct.getLatencySamples(), "Auto changed declared reader latency");
        }
}

void fadeBoundsAndLatestTarget(double rate)
{
    Rig rig(rate);
    rig.warm(220.0f, 220.0f);
    const int fade = rig.harmony.getFadeSamples();
    expect(fade == samples(rate, 0.008), "Auto target fade is not the declared eight milliseconds");
    bool finite = true;
    for (int n = 0; n < fade; ++n)
    {
        const float requested = n < fade / 3 ? 330.0f : (n < 2 * fade / 3 ? 440.0f : 550.0f);
        const float value = rig.tick(requested, 220.0f);
        finite = finite && std::isfinite(value) && std::abs(value) < 0.6f;
        expect(rig.harmony.getTargetFrequency() == 330.0f, "rapid note discarded an already audible fade");
        expect(rig.harmony.isTransitioning() == (n + 1 < fade), "target fade ended early or exceeded its bound");
    }
    (void) rig.tick(550.0f, 220.0f);
    expect(rig.harmony.isTransitioning() && rig.harmony.getTargetFrequency() == 550.0f,
           "latest requested note was not accepted immediately after the bounded fade");
    for (int n = 1; n < fade; ++n) (void) rig.tick(550.0f, 220.0f);
    expect(!rig.harmony.isTransitioning() && rig.harmony.getTargetFrequency() == 550.0f,
           "latest target did not finish its fade");
    for (int n = 0; n < fade; ++n) (void) rig.tick(660.0f, 220.0f, false);
    expect(!rig.harmony.isTransitioning() && rig.harmony.getTargetFrequency() == 550.0f,
           "an inactive or releasing voice accepted an unwanted new target");
    expect(finite, "rapidly interrupted fade produced non-finite or excessive output");
    for (float invalid : { std::numeric_limits<float>::quiet_NaN(),
                           std::numeric_limits<float>::infinity(), -1.0f, 0.0f })
    {
        const float value = rig.tick(invalid, 220.0f);
        expect(std::isfinite(value) && rig.harmony.getTargetFrequency() == 550.0f,
               "invalid target changed an active harmony");
    }
    rig.harmony.reset();
    expect(!rig.harmony.hasTarget() && !rig.harmony.isTransitioning()
        && rig.harmony.getTargetFrequency() == 0.0f, "Auto reset retained a target or half-finished fade");
    rig.primary.reset();
    (void) rig.tick(330.0f, 220.0f);
    expect(!rig.harmony.isTransitioning() && rig.harmony.getTargetFrequency() == 330.0f,
           "first target after reset faded from a stale note");
}

void transitionPitchAndClicks(double rate)
{
    for (float source : { 65.0f, 220.0f, 1700.0f })
    {
        Rig rig(rate);
        PhaseLockedPsolaGrainVoice legacy;
        legacy.prepare(rate, 0.37f);
        PhaseLockedPsolaGrainVoice settledReference;
        settledReference.prepare(rate, 0.37f);
        const float oldTarget = source * 1.5f;
        const float newTarget = source * 2.0f;
        for (int n = 0; n < samples(rate, 0.24); ++n)
        {
            (void) rig.tick(oldTarget, source);
            (void) legacy.process(rig.buffer, 1.5f, source, 1.0f);
        }
        const int total = samples(rate, 0.24);
        std::vector<float> output((std::size_t) total), oldOutput((std::size_t) total), referenceOutput((std::size_t) total);
        float oldRatio = 1.5f;
        const float coefficient = 1.0f - std::exp(-1.0f / (float) (rate * 0.032));
        float peak = 0.0f, maximumStep = 0.0f;
        bool finite = true;
        double differenceEnergy = 0.0;
        for (int n = 0; n < total; ++n)
        {
            output[(std::size_t) n] = rig.tick(newTarget, source);
            oldRatio += (2.0f - oldRatio) * coefficient;
            oldOutput[(std::size_t) n] = legacy.process(rig.buffer, oldRatio, source, 1.0f);
            referenceOutput[(std::size_t) n] = settledReference.process(rig.buffer, 2.0f, source, 1.0f);
            finite = finite && std::isfinite(output[(std::size_t) n]) && std::isfinite(oldOutput[(std::size_t) n]);
            peak = std::max(peak, std::abs(output[(std::size_t) n]));
            if (n > 0)
            {
                const float delta = output[(std::size_t) n] - output[(std::size_t) n - 1];
                maximumStep = std::max(maximumStep, std::abs(delta));
                if (n < samples(rate, 0.030)) differenceEnergy += (double) delta * delta;
            }
        }
        const double measured = frequency(output, rate, samples(rate, 0.026), samples(rate, 0.090));
        const double oldMeasured = frequency(oldOutput, rate, samples(rate, 0.026), samples(rate, 0.090));
        const double error = std::abs(cents(measured, newTarget));
        const double oldError = std::abs(cents(oldMeasured, newTarget));
        const double referenceError = std::abs(cents(frequency(referenceOutput, rate, samples(rate, 0.026), samples(rate, 0.090)), newTarget));
        const double lateError = std::abs(cents(frequency(output, rate, samples(rate, 0.130), samples(rate, 0.220)), newTarget));
        expect(std::isfinite(error) && error < 18.0, "new Auto target did not settle after its fade and grain margin");
        expect(oldError > 35.0 && error < oldError * 0.30,
               "new Auto still has the long audible pitch trajectory of the legacy ratio glide");
        expect(finite && std::isfinite(peak) && peak < 0.6f, "target transition produced invalid or excessive output");
        const double normalStep = amplitude * 2.0 * std::sin(3.141592653589793 * newTarget / rate);
        expect(maximumStep < std::max(0.04, 3.5 * normalStep + 0.01), "target fade produced a large sample discontinuity");
        const double expectedDifferenceEnergy = (double) samples(rate, 0.030) * 0.5 * normalStep * normalStep;
        expect(differenceEnergy < std::max(0.015, expectedDifferenceEnergy * 6.0), "target fade produced excessive click-like difference energy");
        std::cout << "Target step " << (int) rate << " Hz / source " << source
                  << ": new " << error << " ct, legacy " << oldError
                  << " ct; direct " << referenceError << " ct; late " << lateError
                  << " ct; peak step " << maximumStep << '\n';

        // Both directions through the transparent unity path must retain
        // bounded fades, including a reader that has slept at unity.
        for (float target : { source, oldTarget, source })
        {
            bool finite = true;
            for (int n = 0; n < samples(rate, 0.08); ++n)
            {
                const float value = rig.tick(target, source);
                finite = finite && std::isfinite(value) && std::abs(value) < 0.6f;
            }
            expect(finite && !rig.harmony.isTransitioning(), "unity/shifted handoff failed to settle safely");
        }
    }
}

void seededModeEntry(double rate)
{
    Rig rig(rate);
    rig.warm(275.0f, 220.0f);
    // Keep the canonical reader running, as when Auto is enabled on an
    // already audible Manual harmony. Only reset the Auto controller.
    rig.harmony.reset();
    rig.harmony.seedFromCurrentRatio(std::numeric_limits<float>::quiet_NaN(), 220.0f, 1.0f);
    expect(!rig.harmony.hasTarget(), "invalid legacy ratio seeded Auto mode entry");
    rig.harmony.seedFromCurrentRatio(1.25f, 220.0f, 1.0f);
    expect(rig.harmony.getTargetFrequency() == 275.0f && !rig.harmony.isTransitioning(),
           "Auto mode entry did not preserve the currently audible pitch");
    rig.harmony.seedFromCurrentRatio(2.0f, 220.0f, 1.0f);
    expect(rig.harmony.getTargetFrequency() == 275.0f, "mode-entry seeding overwrote an existing target");
    PhaseLockedPsolaGrainVoice reference;
    reference.prepare(rate, 0.37f);
    reference.copyPlaybackStateFrom(rig.primary);
    const float first = rig.tick(330.0f, 220.0f);
    const float held = reference.process(rig.buffer, 1.25f, 220.0f, 1.0f);
    expect(rig.harmony.isTransitioning() && rig.harmony.getTargetFrequency() == 330.0f,
           "first planned Auto note did not crossfade from the existing voice");
    expect(std::abs(first - held) < 0.0001f, "Auto mode entry jumped away from the audible legacy voice");
    for (int n = 1; n < rig.harmony.getFadeSamples(); ++n) (void) rig.tick(330.0f, 220.0f);
    expect(!rig.harmony.isTransitioning(), "seeded Auto entry did not finish its bounded fade");
}

void pitchMarkerCoordinates(double rate)
{
    for (float hz : { 65.0f, 220.0f, 1700.0f })
    {
        VoiceBuffer buffer;
        buffer.prepare(rate, 0.5f);
        expect(buffer.findRisingPitchMarkAtOrBefore(10.5, 40) == 0.0,
               "unprimed pitch-marker search returned a fabricated history coordinate");
        expect(!buffer.isValidRisingPitchMark(0.0), "unprimed pitch marker self-validates");
        constexpr double offset = 0.37111;
        const double omega = tau * (double) hz / rate;
        const double period = rate / (double) hz;
        const int count = samples(rate, 0.30);
        for (int n = 0; n < count; ++n)
            buffer.write(amplitude * (float) std::sin(omega * (double) n + offset));
        const int radius = (int) std::ceil(period * 1.5) + 6;
        for (int cycle = 3; cycle <= 11; ++cycle)
        {
            // The symmetric five-point binomial marker filter has no phase
            // shift on this sine. Its true rising crossing is analytic; only
            // the sub-sample linear interpolation error remains (well under
            // .004 samples even at the highest register here).
            const double expected = (tau * (double) cycle - offset) / omega;
            const double query = expected + period * 0.25;
            const double filtered = buffer.findRisingPitchMarkAtOrBefore(query, radius);
            const double causal = buffer.findNearestRisingZeroCrossingAtOrBefore(query, radius);
            const double nearest = buffer.findNearestRisingZeroCrossing(query, radius);
            expect(filtered <= query && buffer.isValidRisingPitchMark(filtered),
                   "returned pitch marker does not pass its own rising-crossing validity check");
            expect(std::abs(filtered - expected) < 0.004,
                   "filtered pitch marker is displaced from its analytic source crossing");
            expect(causal <= query && std::abs(causal - expected) < 0.004,
                   "causal raw zero crossing has an incorrect sample coordinate");
            expect(std::abs(nearest - expected) < 0.004,
                   "nearest raw zero crossing has an incorrect sample coordinate");
        }
        const double negative = -(double) radius * 2.0 - 20.5;
        expect(buffer.findRisingPitchMarkAtOrBefore(negative, radius) == negative
            && !buffer.isValidRisingPitchMark(negative), "negative history query fabricated a valid pitch marker");
        expect(buffer.findNearestRisingZeroCrossingAtOrBefore(negative, radius) == negative
            && buffer.findNearestRisingZeroCrossing(negative, radius) == negative,
            "raw zero-crossing search leaked samples into an unavailable negative history range");
    }
}

void detectorApiRegression(double rate)
{
    PitchDetector detector;
    detector.prepare(rate);
    detector.setVocalRange(0);
    double phase = 0.0;
    std::uint32_t revision = detector.getRevision();
    bool finite = true, legacyMapping = true, observedSeparateEstimate = false;
    for (int n = 0; n < samples(rate, 1.35); ++n)
    {
        // A gradual, phase-continuous glide keeps YIN confident and its EMA
        // history alive. Abrupt leaps can legitimately become unvoiced and
        // clear history, making the first later estimate seed both getters.
        const double progress = std::clamp(((double) n / rate - 0.30) / 0.60, 0.0, 1.0);
        const float hz = 220.0f + 220.0f * (float) progress;
        const float before = detector.getFrequency();
        detector.pushSample(tone(phase, hz, rate));
        finite = finite && std::isfinite(detector.getTrackedFrequency()) && std::isfinite(detector.getFrequency());
        if (detector.getRevision() != revision)
        {
            revision = detector.getRevision();
            if (detector.getConfidence() > 0.0f)
            {
                const float candidate = detector.getTrackedFrequency();
                const float response = detector.getConfidence() > 0.78f ? 0.40f : 0.22f;
                const float expected = before > 0.0f ? before + (candidate - before) * response : candidate;
                legacyMapping = legacyMapping && std::abs(detector.getFrequency() - expected) < 0.0001f;
                observedSeparateEstimate = observedSeparateEstimate || std::abs(candidate - detector.getFrequency()) > 1.0f;
            }
        }
    }
    expect(finite && legacyMapping, "exposing tracked pitch changed the legacy detector EMA mapping");
    expect(observedSeparateEstimate, "tracked source API still exposes only the smoothed legacy pitch");
    for (int n = 0; n < samples(rate, 0.3); ++n) detector.pushSample(0.0f);
    expect(detector.getTrackedFrequency() == 0.0f && detector.getFrequency() == 0.0f,
           "silence retained a tracked or legacy source frequency");
    detector.reset();
    expect(detector.getTrackedFrequency() == 0.0f && detector.getFrequency() == 0.0f,
           "detector reset retained source-pitch telemetry");
}

void realDetectorSourceSteps()
{
    constexpr double rate = 48000.0;
    constexpr float target = 440.0f;
    Rig rig(rate);
    PhaseLockedPsolaGrainVoice legacy;
    legacy.prepare(rate, 0.37f);
    PitchDetector detector;
    detector.prepare(rate);
    detector.setVocalRange(0);
    AutoSourcePitch compensation;
    compensation.prepare(rate);
    const int warm = samples(rate, 0.5), phrase = samples(rate, 0.12);
    const std::array<float, 6> notes { 330.0f, 220.0f, 293.66477f, 261.62557f, 330.0f, 220.0f };
    const int total = warm + phrase * (int) notes.size() + samples(rate, 0.18);
    std::vector<float> output((std::size_t) total), oldOutput((std::size_t) total);
    float oldRatio = 2.0f;
    const float coefficient = 1.0f - std::exp(-1.0f / (float) (rate * 0.032));
    bool finite = true;
    for (int n = 0; n < total; ++n)
    {
        const int section = n < warm ? -1 : std::min((n - warm) / phrase, (int) notes.size() - 1);
        const float source = section < 0 ? 220.0f : notes[(std::size_t) section];
        const float input = tone(rig.phase, source, rate);
        rig.buffer.write(input);
        detector.pushSample(input);
        if (detector.getConfidence() > 0.45f) compensation.setTarget(detector.getTrackedFrequency());
        const float sourcePitch = compensation.getNextValue();
        output[(std::size_t) n] = rig.harmony.process(rig.primary, rig.buffer, target,
            sourcePitch, sourcePitch, 1.0f, 1.0f);
        const float legacyPitch = detector.getFrequency();
        const float requestedRatio = legacyPitch > 20.0f ? std::clamp(target / legacyPitch, 0.25f, 4.0f) : oldRatio;
        oldRatio += (requestedRatio - oldRatio) * coefficient;
        oldOutput[(std::size_t) n] = legacy.process(rig.buffer, oldRatio, legacyPitch, 1.0f);
        finite = finite && std::isfinite(output[(std::size_t) n]) && std::abs(output[(std::size_t) n]) < 0.6f
            && std::isfinite(oldOutput[(std::size_t) n]);
    }
    expect(finite, "real detector/source-note transition path generated invalid or excessive output");
    double newError = 0.0, oldError = 0.0;
    for (int note = 0; note < (int) notes.size(); ++note)
    {
        const int start = warm + note * phrase + rig.primary.getLatencySamples();
        newError += meanAbsolutePitchError(output, rate, target, start + samples(rate, 0.010), start + samples(rate, 0.075));
        oldError += meanAbsolutePitchError(oldOutput, rate, target, start + samples(rate, 0.010), start + samples(rate, 0.075));
    }
    newError /= (double) notes.size(); oldError /= (double) notes.size();
    expect(std::isfinite(newError) && std::isfinite(oldError), "real detector test has no measurable held harmony");
    // Report rather than assert a universal perceptual-quality threshold:
    // YIN frames and PSOLA source grains cover different historical spans.
    std::cout << "Real detector rapid-source phrase: new mean absolute error " << newError
              << " ct, legacy " << oldError << " ct (diagnostic, not a listening score)\n";
}
}

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        sourceCompensation(rate);
        stationaryEquivalence(rate);
        fadeBoundsAndLatestTarget(rate);
        transitionPitchAndClicks(rate);
        seededModeEntry(rate);
        pitchMarkerCoordinates(rate);
        detectorApiRegression(rate);
    }
    realDetectorSourceSteps();
    std::cout << (failures ? "Auto transition tests FAILED\n" : "Auto transition tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
