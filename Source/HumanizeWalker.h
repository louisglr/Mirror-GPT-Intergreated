#pragma once

#include <array>
#include <cmath>
#include <juce_core/juce_core.h>

// Glat, langsomt varierende (filtreret random-walk) modulation - IKKE hvid
// støj. Hver harmonistemme har sin egen instans, seedet forskelligt, så de
// vandrer lidt forskelligt fra hinanden (giver "separate musikere"-følelsen
// i stedet for "én stemme kopieret tre gange").
class HumanizeWalker
{
public:
    void prepare(double sampleRateIn, int seed)
    {
        sampleRate = std::isfinite(sampleRateIn) && sampleRateIn > 1.0
            ? sampleRateIn : 44100.0;
        random = juce::Random(seed);
        pitchVal = 0.0f; pitchTarget = 0.0f; pitchCounter = 0;
        ampVal = 0.0f; ampTarget = 0.0f; ampCounter = 0;
        lastAmount = -1.0f;
        smoothing = 0.0f;
        // The response varies with Amount, but its exponential does not belong
        // in tick(): continuous automation/profile blending can otherwise
        // calculate it four times per audio sample. Build the original curve
        // off the audio callback and interpolate its coefficients instead.
        for (size_t i = 0; i < smoothingTable.size(); ++i)
        {
            const float amount = (float) i / (float) (kSmoothingTableSize - 1);
            const float responseMs = juce::jmap(amount, 0.0f, 1.0f, 500.0f, 120.0f);
            smoothingTable[i] = 1.0f - std::exp(
                -1.0f / (float) (sampleRate * responseMs * 0.001));
        }
    }

    void reset()
    {
        pitchVal = pitchTarget = 0.0f;
        ampVal = ampTarget = 0.0f;
        pitchCounter = ampCounter = 0;
    }

    struct Values { float pitchCents, ampMod; };

    Values tick(float amount)
    {
        const float boundedAmount = std::isfinite(amount)
            ? juce::jlimit(0.0f, 1.0f, amount) : 0.0f;
        if (std::abs(boundedAmount - lastAmount) > 1.0e-6f)
        {
            const float position = boundedAmount * (float) (kSmoothingTableSize - 1);
            const int index = juce::jlimit(0, kSmoothingTableSize - 2, (int) position);
            const float fraction = position - (float) index;
            const float lower = smoothingTable[(size_t) index];
            smoothing = lower + (smoothingTable[(size_t) (index + 1)] - lower) * fraction;
            lastAmount = boundedAmount;
        }

        Values v;
        v.pitchCents = step(pitchVal, pitchTarget, pitchCounter, boundedAmount, 15.0f) * boundedAmount;
        v.ampMod = step(ampVal, ampTarget, ampCounter, boundedAmount, 0.15f) * boundedAmount;
        return v;
    }

private:
    float step(float& val, float& target, int& counter, float /*amount*/, float range)
    {
        if (--counter <= 0)
        {
            target = (random.nextFloat() * 2.0f - 1.0f) * range;
            float ms = juce::jmap(random.nextFloat(), 300.0f, 900.0f);
            counter = juce::jmax(1, (int) (ms * 0.001 * sampleRate));
        }
        val += (target - val) * smoothing;
        if (!std::isfinite(val) || !std::isfinite(target))
        {
            val = 0.0f;
            target = 0.0f;
        }
        return val;
    }

    juce::Random random;
    double sampleRate = 44100.0;
    float pitchVal = 0.0f, pitchTarget = 0.0f; int pitchCounter = 0;
    float ampVal = 0.0f, ampTarget = 0.0f; int ampCounter = 0;
    float lastAmount = -1.0f;
    float smoothing = 0.0f;
    static constexpr int kSmoothingTableSize = 2049;
    std::array<float, kSmoothingTableSize> smoothingTable {};
};
