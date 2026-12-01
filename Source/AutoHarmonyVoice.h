#pragma once

#include <algorithm>
#include <cmath>
#include "PhaseLockedPsolaGrainVoice.h"

// Source compensation and musical note selection are deliberately separate.
// A complete, bounded 2 ms ramp follows validated source estimates; there is
// no 32 ms exponential lag on the target/source quotient. Invalid estimates
// hold the previous pitch while the processor's confidence gate releases.
class AutoSourcePitch
{
public:
    void prepare(double sampleRate)
    {
        const double rate = std::isfinite(sampleRate) && sampleRate >= 1000.0
            ? sampleRate : 44100.0;
        rampSamples = std::max(1, (int) std::lround(rate * 0.002));
        reset();
    }

    void reset() { current = target = step = 0.0f; remaining = 0; }

    void setTarget(float hz)
    {
        if (!std::isfinite(hz) || hz < 55.0f || hz > 2200.0f || hz == target)
            return;
        target = hz;
        if (current <= 0.0f) { current = target; remaining = 0; step = 0.0f; }
        else { remaining = rampSamples; step = (target - current) / (float) remaining; }
    }

    float getNextValue()
    {
        if (remaining > 0)
        {
            current += step;
            if (--remaining == 0) current = target;
        }
        return current;
    }

private:
    float current = 0.0f, target = 0.0f, step = 0.0f;
    int remaining = 0, rampSamples = 88;
};

// The normal reader remains canonical, so Manual/Classic MIDI can retain
// their original path. A prepared second reader is clocked only during an
// 8 ms Auto/Enhanced MIDI note change; at completion its state is adopted by the
// normal reader. No allocation, lookahead or unbounded queue is introduced.
class AutoHarmonyVoice
{
public:
    void prepare(double sampleRate, float renewalStagger)
    {
        const double rate = std::isfinite(sampleRate) && sampleRate >= 1000.0
            ? sampleRate : 44100.0;
        alternate.prepare(rate, renewalStagger);
        fadeSamples = std::max(1, (int) std::lround(rate * 0.008));
        reset();
    }

    void reset()
    {
        alternate.reset();
        activeHz = incomingHz = 0.0f;
        fadePosition = 0;
        fading = false;
    }

    bool isTransitioning() const { return fading; }
    bool hasTarget() const { return activeHz > 0.0f; }
    float getTargetFrequency() const { return fading ? incomingHz : activeHz; }
    int getFadeSamples() const { return fadeSamples; }

    // Entering a bounded mode from an already-audible legacy voice starts at its
    // REAL current ratio, not a stale/default Auto note. The first valid Auto
    // target then takes the same bounded crossfade as any later note change.
    void seedFromCurrentRatio(float ratio, float ratioSourceHz, float modulation)
    {
        if (hasTarget() || !std::isfinite(ratio) || !std::isfinite(ratioSourceHz)
            || !std::isfinite(modulation) || ratio <= 0.0f
            || ratioSourceHz <= 20.0f || modulation <= 0.0f)
            return;
        activeHz = ratio * ratioSourceHz / modulation;
    }

    float process(PhaseLockedPsolaGrainVoice& primary, const VoiceBuffer& buffer,
                  float requestedHz, float sourceHz, float ratioSourceHz,
                  float modulation, float refinement, bool acceptNewTarget = true)
    {
        const bool validTarget = std::isfinite(requestedHz) && requestedHz > 0.0f;
        if (activeHz <= 0.0f)
            activeHz = validTarget ? requestedHz : 440.0f;

        const float denominator = std::isfinite(ratioSourceHz) && ratioSourceHz > 20.0f
            ? ratioSourceHz : 440.0f;
        const float colour = std::isfinite(modulation)
            ? std::clamp(modulation, 0.5f, 2.0f) : 1.0f;
        const auto ratioFor = [=](float hz)
        { return std::clamp(hz * colour / denominator, 0.25f, 4.0f); };

        // During an unfinished fade, keep both audible branches. The next
        // call after completion considers the LATEST requested target only;
        // a fast third note cannot discard an audible mixture or grow a queue.
        if (!fading && acceptNewTarget && validTarget && requestedHz != activeHz)
        {
            incomingHz = requestedHz;
            alternate.beginTransitionFrom(primary, buffer, ratioFor(incomingHz), sourceHz);
            fadePosition = 0;
            fading = true;
        }

        const float oldSample = primary.process(buffer, ratioFor(activeHz), sourceHz, refinement);
        if (!fading) return oldSample;

        const float newSample = alternate.process(buffer, ratioFor(incomingHz), sourceHz, refinement);
        const float t = (float) (fadePosition + 1) / (float) fadeSamples;
        const float mix = t * t * (3.0f - 2.0f * t);
        // Linear-sum weights avoid the +3 dB bump of an equal-power fade
        // between initially phase-aligned copies of the same source.
        const float output = oldSample + (newSample - oldSample) * mix;
        if (++fadePosition >= fadeSamples)
        {
            primary.copyPlaybackStateFrom(alternate);
            activeHz = incomingHz;
            fading = false;
        }
        return std::isfinite(output) ? output : 0.0f;
    }

private:
    PhaseLockedPsolaGrainVoice alternate;
    float activeHz = 0.0f, incomingHz = 0.0f;
    int fadePosition = 0, fadeSamples = 353;
    bool fading = false;
};
