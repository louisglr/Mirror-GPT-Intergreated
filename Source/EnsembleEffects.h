#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace MirrorEnsemble
{
// Short musical delay. Each side of a transition reads a FIXED delay tap:
// moving a single tap would resample the vocal and create a Doppler pitch
// sweep. An interrupted transition finishes first, then accepts the latest
// requested delay. There is no growing automation queue and no allocation
// after prepare().
class MicroDelayLine
{
public:
    void prepare(double sampleRateIn)
    {
        sampleRate = std::isfinite(sampleRateIn) && sampleRateIn >= 1000.0
            && sampleRateIn <= 768000.0 ? sampleRateIn : 44100.0;
        buffer.assign((size_t) std::ceil(sampleRate * 0.060) + 8, 0.0f);
        transitionSamples = std::max(1, (int) std::lround(sampleRate * 0.012));
        reset();
    }

    void reset() noexcept
    {
        std::fill(buffer.begin(), buffer.end(), 0.0f);
        writePosition = 0;
        requestedDelay = 0.0;
        currentTap = incomingTap = makeTap(0.0);
        transitionPosition = 0;
        transitioning = false;
        hasDelay = false;
    }

    float process(float input, float delayMs) noexcept
    {
        if (!std::isfinite(input))
            input = 0.0f;
        if (buffer.empty())
            return input;

        // A malformed automation value holds the last valid musical delay.
        // It must not cause an unexpected jump to zero delay.
        if (std::isfinite(delayMs))
            requestedDelay = (double) std::clamp(delayMs, 0.0f, 55.0f)
                * 0.001 * sampleRate;

        if (!hasDelay)
        {
            // After prepare/reset every history sample is zero. Start at the
            // actual requested tap instead of performing a needless start-up
            // delay sweep/crossfade from an arbitrary zero-delay setting.
            currentTap = incomingTap = makeTap(requestedDelay);
            hasDelay = true;
        }
        else if (!transitioning && std::abs(requestedDelay - currentTap.delaySamples) > 1.0e-6)
        {
            incomingTap = makeTap(requestedDelay);
            transitionPosition = 0;
            transitioning = true;
        }

        buffer[(size_t) writePosition] = input;
        float output = readFixedTap(currentTap);
        if (transitioning)
        {
            const float incoming = readFixedTap(incomingTap);
            const float t = (float) (++transitionPosition) / (float) transitionSamples;
            const float blend = t * t * (3.0f - 2.0f * t);
            // Linear-sum weights retain DC and identical/correlated taps at
            // unity. Equal-power weights would boost those signals mid-fade.
            output += (incoming - output) * blend;
            if (transitionPosition >= transitionSamples)
            {
                currentTap = incomingTap;
                transitionPosition = 0;
                transitioning = false;
            }
        }

        if (++writePosition == (int) buffer.size())
            writePosition = 0;
        return std::isfinite(output) ? output : 0.0f;
    }

private:
    struct Tap
    {
        double delaySamples = 0.0;
        int whole = 0;
        std::array<double, 4> coefficients { 1.0, 0.0, 0.0, 0.0 };
        bool fractional = false;
    };

    static Tap makeTap(double delaySamples) noexcept
    {
        Tap tap;
        tap.delaySamples = delaySamples;
        tap.whole = (int) delaySamples;
        const double f = delaySamples - (double) tap.whole;
        tap.fractional = f >= 1.0e-9;
        if (tap.fractional)
        {
            // These coefficients stay constant for a fixed tap. Calculate
            // them only when accepting a target, never for every audio sample.
            tap.coefficients = {
                -(f - 1.0) * (f - 2.0) * (f - 3.0) / 6.0,
                f * (f - 2.0) * (f - 3.0) / 2.0,
                -f * (f - 1.0) * (f - 3.0) / 2.0,
                f * (f - 1.0) * (f - 2.0) / 6.0
            };
        }
        return tap;
    }

    float readFixedTap(const Tap& tap) const noexcept
    {
        int index = writePosition - tap.whole;
        if (index < 0)
            index += (int) buffer.size();

        const float newest = buffer[(size_t) index];
        if (!tap.fractional)
            return newest;

        float samples[4] { newest, 0.0f, 0.0f, 0.0f };
        for (int i = 1; i < 4; ++i)
        {
            if (--index < 0)
                index = (int) buffer.size() - 1;
            samples[i] = buffer[(size_t) index];
        }

        // Causal third-order Lagrange interpolation. All four samples are
        // already written, including delays below one sample; a centred cubic
        // interpolator there would read future/stale circular-buffer content.
        // Integer delays, including zero, remain exact and add no latency.
        return (float) (tap.coefficients[0] * samples[0] + tap.coefficients[1] * samples[1]
            + tap.coefficients[2] * samples[2] + tap.coefficients[3] * samples[3]);
    }

    std::vector<float> buffer;
    double sampleRate = 44100.0;
    double requestedDelay = 0.0;
    Tap currentTap, incomingTap;
    int writePosition = 0;
    int transitionSamples = 529, transitionPosition = 0;
    bool transitioning = false, hasDelay = false;
};

// Schroeder allpass diffuser. The feedback uses the output, not the previous
// delayed sample: substituting the latter turns this into a boosted comb
// filter instead of a unity-magnitude allpass.
class SimpleAllpass
{
public:
    void prepare(int delaySamples, float coefficientIn)
    {
        buffer.assign((size_t) std::max(1, delaySamples), 0.0f);
        coefficient = std::isfinite(coefficientIn)
            ? std::clamp(coefficientIn, -0.95f, 0.95f) : 0.0f;
        position = 0;
    }

    void reset() noexcept
    {
        std::fill(buffer.begin(), buffer.end(), 0.0f);
        position = 0;
    }

    float process(float input) noexcept
    {
        if (!std::isfinite(input))
            input = 0.0f;
        if (buffer.empty())
            return input;

        const float delayed = buffer[(size_t) position];
        const float output = delayed - coefficient * input;
        const float next = input + coefficient * output;
        buffer[(size_t) position] = std::isfinite(next) ? next : 0.0f;
        if (++position == (int) buffer.size())
            position = 0;
        return std::isfinite(output) ? output : 0.0f;
    }

private:
    std::vector<float> buffer;
    int position = 0;
    float coefficient = 0.0f;
};
}
