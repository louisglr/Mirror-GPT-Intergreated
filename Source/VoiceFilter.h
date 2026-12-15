#pragma once

#include <array>
#include <cmath>
#include <limits>
#include <juce_core/juce_core.h>

// Two smooth 12 dB/octave filters plus a level-relative de-esser.  Coefficients
// are interpolated safely, so Tone automation remains click-free.
class VoiceFilter
{
public:
    void prepare(double sampleRateIn)
    {
        sampleRate = std::isfinite(sampleRateIn) && sampleRateIn >= 1000.0
            ? sampleRateIn : 44100.0;
        deEssCoeff = coefficientForHz(5400.0f);
        // Keep the dynamics and coefficient interpolation expressed in time,
        // not samples.  A 96 kHz session must not sound twice as twitchy as a
        // 48 kHz session.
        filterSmoothingCoeff = timeCoefficientMs(9.0f);
        deEssAttackCoeff = timeCoefficientMs(2.5f);
        deEssReleaseCoeff = timeCoefficientMs(120.0f);
        broadbandAttackCoeff = timeCoefficientMs(5.0f);
        broadbandReleaseCoeff = timeCoefficientMs(185.0f);
        gainAttackCoeff = timeCoefficientMs(1.8f);
        gainReleaseCoeff = timeCoefficientMs(150.0f);
        highPass.setSmoothingCoefficient(filterSmoothingCoeff);
        lowPass.setSmoothingCoefficient(filterSmoothingCoeff);
        reset();
        setCutoffs(100.0f, 12000.0f, true);
    }

    void reset()
    {
        highPass.reset();
        lowPass.reset();
        deEssLow = deEssEnvelope = broadbandEnvelope = 0.0f;
        deEssGain = 1.0f;
    }

    void setCutoffs(float highPassHz, float lowPassHz)
    {
        setCutoffs(highPassHz, lowPassHz, false);
    }

    float process(float x, float deEssAmount = 1.0f)
    {
        if (!std::isfinite(x))
        {
            reset();
            return 0.0f;
        }

        const float shaped = lowPass.process(highPass.process(x));
        if (!std::isfinite(shaped))
        {
            reset();
            return 0.0f;
        }

        deEssLow += deEssCoeff * (shaped - deEssLow);
        const float sibilance = shaped - deEssLow;
        const float highMagnitude = std::abs(sibilance);
        const float broadMagnitude = std::abs(shaped);

        deEssEnvelope += (highMagnitude > deEssEnvelope ? deEssAttackCoeff : deEssReleaseCoeff)
                       * (highMagnitude - deEssEnvelope);
        broadbandEnvelope += (broadMagnitude > broadbandEnvelope ? broadbandAttackCoeff : broadbandReleaseCoeff)
                           * (broadMagnitude - broadbandEnvelope);

        const float relativeHigh = deEssEnvelope / (broadbandEnvelope + 1.0e-4f);
        const float over = broadbandEnvelope > 0.001f
            ? juce::jlimit(0.0f, 1.0f, (relativeHigh - 0.18f) / 0.52f)
            : 0.0f;
        const float targetGain = 1.0f - deEssStrength * over;
        deEssGain += (targetGain - deEssGain)
                   * (targetGain < deEssGain ? gainAttackCoeff : gainReleaseCoeff);

        // Wind instruments need their upper harmonics, not vocal sibilance
        // reduction. Keep detector/filter states warm while blending smoothly.
        const float amount = std::isfinite(deEssAmount)
            ? juce::jlimit(0.0f, 1.0f, deEssAmount) : 1.0f;
        const float output = deEssLow + sibilance * (1.0f + (deEssGain - 1.0f) * amount);
        if (!std::isfinite(output) || !std::isfinite(deEssLow)
            || !std::isfinite(deEssEnvelope) || !std::isfinite(broadbandEnvelope)
            || !std::isfinite(deEssGain))
        {
            reset();
            return 0.0f;
        }
        return output;
    }

private:
    // At low cutoffs 1 + a1 + a2 is very small. With float interpolation
    // a1 and a2 can stop moving at different offsets, even putting a pole
    // outside the unit circle at high sample rates. Keep the entire feedback
    // path and its interpolation in double precision.
    struct Coefficients
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    };

    class SmoothBiquad
    {
    public:
        void reset()
        {
            z1 = z2 = 0.0;
            if (!areFinite(current) || !areFinite(target))
                current = target = Coefficients {};
        }

        void setSmoothingCoefficient(double next)
        {
            smoothingCoefficient = std::isfinite(next)
                ? juce::jlimit(0.0, 1.0, next) : 1.0;
        }

        void setTarget(const Coefficients& c, bool immediate)
        {
            if (!areFinite(c))
                return;
            target = c;
            if (immediate) current = target;
        }

        float process(float x)
        {
            if (!std::isfinite(x) || !std::isfinite(smoothingCoefficient)
                || !areFinite(current) || !areFinite(target)
                || !std::isfinite(z1) || !std::isfinite(z2))
            {
                current = areFinite(target) ? target : Coefficients {};
                target = current;
                smoothingCoefficient = std::isfinite(smoothingCoefficient)
                    ? juce::jlimit(0.0, 1.0, smoothingCoefficient) : 1.0;
                z1 = z2 = 0.0;
                return 0.0f;
            }

            current.b0 += smoothingCoefficient * (target.b0 - current.b0);
            current.b1 += smoothingCoefficient * (target.b1 - current.b1);
            current.b2 += smoothingCoefficient * (target.b2 - current.b2);
            current.a1 += smoothingCoefficient * (target.a1 - current.a1);
            current.a2 += smoothingCoefficient * (target.a2 - current.a2);

            const double input = x;
            const double y = current.b0 * input + z1;
            z1 = current.b1 * input - current.a1 * y + z2;
            z2 = current.b2 * input - current.a2 * y;
            if (!std::isfinite(y) || std::abs(y) > (double) std::numeric_limits<float>::max()
                || !std::isfinite(z1) || !std::isfinite(z2))
            {
                z1 = z2 = 0.0;
                return 0.0f;
            }
            return (float) y;
        }

    private:
        static bool areFinite(const Coefficients& c)
        {
            return std::isfinite(c.b0) && std::isfinite(c.b1)
                && std::isfinite(c.b2) && std::isfinite(c.a1)
                && std::isfinite(c.a2);
        }

        Coefficients current, target;
        double z1 = 0.0, z2 = 0.0;
        double smoothingCoefficient = 0.0025;
    };

    void setCutoffs(float highPassHz, float lowPassHz, bool immediate)
    {
        const float sr = (float) sampleRate;
        const float safeHighPass = std::isfinite(highPassHz)
            ? highPassHz : (hasCutoffTargets ? lastHighPassHz : 100.0f);
        const float safeLowPass = std::isfinite(lowPassHz)
            ? lowPassHz : (hasCutoffTargets ? lastLowPassHz : 12000.0f);
        const float hp = juce::jlimit(35.0f, sr * 0.18f, safeHighPass);
        const float lp = juce::jlimit(hp * 1.8f, sr * 0.43f, safeLowPass);

        // Tone values are block-rate. Avoid recalculating trigonometric
        // biquad coefficients when the effective cutoffs have not moved by
        // an audible amount; the filter state still runs sample-by-sample.
        if (!immediate && hasCutoffTargets
            && std::abs(hp - lastHighPassHz) < 0.25f
            && std::abs(lp - lastLowPassHz) < 2.0f)
            return;

        highPass.setTarget(makeHighPass(hp), immediate);
        lowPass.setTarget(makeLowPass(lp), immediate);
        deEssStrength = juce::jlimit(0.16f, 0.50f, juce::jmap(lp, 6000.0f, 15000.0f, 0.48f, 0.18f));
        lastHighPassHz = hp;
        lastLowPassHz = lp;
        hasCutoffTargets = true;
    }

    Coefficients makeLowPass(float hz) const { return makeFilter(hz, false); }
    Coefficients makeHighPass(float hz) const { return makeFilter(hz, true); }

    Coefficients makeFilter(float hz, bool highPassFilter) const
    {
        const double sr = std::isfinite(sampleRate) && sampleRate >= 1000.0
            ? sampleRate : 44100.0;
        const double safeHz = std::isfinite(hz)
            ? juce::jlimit(1.0, sr * 0.49, (double) hz) : 1000.0;
        const double omega = juce::MathConstants<double>::twoPi * safeHz / sr;
        const double cosine = std::cos(omega);
        const double alpha = std::sin(omega) * 0.7071067811865475244;
        const double a0 = 1.0 + alpha;
        Coefficients c;

        if (highPassFilter)
        {
            c.b0 = (1.0 + cosine) * 0.5 / a0;
            c.b1 = -(1.0 + cosine) / a0;
            c.b2 = c.b0;
        }
        else
        {
            c.b0 = (1.0 - cosine) * 0.5 / a0;
            c.b1 = (1.0 - cosine) / a0;
            c.b2 = c.b0;
        }

        c.a1 = -2.0 * cosine / a0;
        c.a2 = (1.0 - alpha) / a0;
        return c;
    }

    float coefficientForHz(float hz) const
    {
        const float sr = std::isfinite(sampleRate) && sampleRate >= 1000.0
            ? (float) sampleRate : 44100.0f;
        const float safeHz = std::isfinite(hz)
            ? juce::jlimit(0.0f, sr * 0.49f, hz) : 0.0f;
        const float coefficient = 1.0f - std::exp(
            -juce::MathConstants<float>::twoPi * safeHz / sr);
        return std::isfinite(coefficient)
            ? juce::jlimit(0.0f, 1.0f, coefficient) : 0.0f;
    }

    float timeCoefficientMs(float milliseconds) const
    {
        const float sr = std::isfinite(sampleRate) && sampleRate >= 1000.0
            ? (float) sampleRate : 44100.0f;
        const float safeMilliseconds = std::isfinite(milliseconds)
            ? juce::jmax(0.0f, milliseconds) : 0.0f;
        const float samples = juce::jmax(1.0f, sr * safeMilliseconds * 0.001f);
        const float coefficient = 1.0f - std::exp(-1.0f / samples);
        return std::isfinite(coefficient)
            ? juce::jlimit(0.0f, 1.0f, coefficient) : 1.0f;
    }

    double sampleRate = 44100.0;
    SmoothBiquad highPass, lowPass;
    float deEssCoeff = 0.4f, deEssStrength = 0.25f, deEssGain = 1.0f;
    float filterSmoothingCoeff = 0.0025f;
    float deEssAttackCoeff = 0.16f, deEssReleaseCoeff = 0.0025f;
    float broadbandAttackCoeff = 0.08f, broadbandReleaseCoeff = 0.0015f;
    float gainAttackCoeff = 0.10f, gainReleaseCoeff = 0.0018f;
    float deEssLow = 0.0f, deEssEnvelope = 0.0f, broadbandEnvelope = 0.0f;
    float lastHighPassHz = -1.0f, lastLowPassHz = -1.0f;
    bool hasCutoffTargets = false;
};
