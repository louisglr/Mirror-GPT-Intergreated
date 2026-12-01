#pragma once

#include <algorithm>
#include <array>
#include <vector>
#include <cmath>
#include <juce_core/juce_core.h>

// Shared circular mono buffer for the lead and all harmony generators.
class VoiceBuffer
{
public:
    void prepare(double sampleRate, float seconds = 1.0f)
    {
        const double safeRate = std::isfinite(sampleRate) && sampleRate > 1.0
            ? sampleRate : 44100.0;
        const float safeSeconds = std::isfinite(seconds)
            ? juce::jlimit(0.05f, 4.0f, seconds) : 1.0f;
        size = juce::jmax(1024, (int) (safeRate * (double) safeSeconds));
        buf.assign((size_t) size, 0.0f);
        buildResampleKernels();
        buildEnhancedResampleKernels();
        qualityTransitionStep = 1.0f / (float) juce::jmax(1,
            (int) std::lround(safeRate * 0.020));
        reset();
    }

    // Transport jumps and host resets invalidate the old timeline in O(1).
    // Every reader checks the absolute valid range, so stale circular memory
    // can never leak into a newly primed grain.  Avoiding a full one-second
    // buffer clear here is important when a host calls reset on a 32-sample
    // real-time boundary at a high sample rate.
    void reset()
    {
        writeHead = 0;
        validSamples = 0;
        enhancedResamplingBlend = enhancedResamplingTarget ? 1.0f : 0.0f;
        enhancedKernelConfiguration.sourceIncrement = -1.0f;
    }

    // Called at block boundaries. Tables are prepared in advance; switching
    // revisions crossfades for 20 ms while write() advances the common clock.
    // Original interpolation stays unchanged regardless of this switch.
    void setEnhancedResampling(bool enabled) { enhancedResamplingTarget = enabled; }

    void write(float x)
    {
        if (size <= 0 || buf.empty())
            return;
        // Never let one invalid host sample contaminate every later grain.
        buf[(size_t) wrapIndex(writeHead)] = std::isfinite(x) ? x : 0.0f;
        ++writeHead;
        validSamples = juce::jmin(size, validSamples + 1);
        if (enhancedResamplingTarget)
            enhancedResamplingBlend = juce::jmin(1.0f,
                enhancedResamplingBlend + qualityTransitionStep);
        else
            enhancedResamplingBlend = juce::jmax(0.0f,
                enhancedResamplingBlend - qualityTransitionStep);
    }

    float readInterpolated(double absPos) const
    {
        if (!std::isfinite(absPos) || size <= 0)
            return 0.0f;

        const long long i0 = (long long) std::floor(absPos);
        const float frac = (float) (absPos - (double) i0);

        // Four-point Hermite interpolation is cleaner than linear
        // interpolation when a voice is read at a different speed.
        const float y0 = sourceSample(i0 - 1);
        const float y1 = sourceSample(i0);
        const float y2 = sourceSample(i0 + 1);
        const float y3 = sourceSample(i0 + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        const float output = ((c3 * frac + c2) * frac + c1) * frac + y1;
        return std::isfinite(output) ? output : 0.0f;
    }

    // A windowed-sinc reader is used for substantial upward shifts.  Hermite
    // interpolation is excellent for small ratios, but cannot remove source
    // frequencies that would fold back above Nyquist when a voice reads more
    // quickly than real time.  The kernels are made in prepare(), so this is
    // allocation-free and deterministic on the audio thread.
    float readBandLimited(double absPos, float sourceIncrement, float refinement = 0.0f) const
    {
        if (!std::isfinite(absPos) || !std::isfinite(sourceIncrement) || size <= 0)
            return 0.0f;
        const float safeRefinement = std::isfinite(refinement)
            ? juce::jlimit(0.0f, 1.0f, refinement) : 0.0f;
        const float qualityMix = enhancedResamplingBlend * safeRefinement;
        if (qualityMix <= 0.0f || enhancedResampleKernels.empty())
            return readLegacyBandLimited(absPos, sourceIncrement, refinement);

        const float enhanced = readEnhancedBandLimited(absPos, sourceIncrement);
        if (qualityMix >= 1.0f)
            return enhanced;
        const float legacy = readLegacyBandLimited(absPos, sourceIncrement, refinement);
        const float output = legacy + qualityMix * (enhanced - legacy);
        return std::isfinite(output) ? output : 0.0f;
    }

private:
    // Preserve the established Original / Classic-Refined coefficients,
    // threshold and arithmetic, including old-session interpolation choices.
    float readLegacyBandLimited(double absPos, float sourceIncrement, float refinement) const
    {
        if (!std::isfinite(absPos) || !std::isfinite(sourceIncrement) || size <= 0)
            return 0.0f;

        const float legacyWeight = sourceIncrement > 1.075f ? 1.0f : 0.0f;
        const float transition = juce::jlimit(0.0f, 1.0f, (sourceIncrement - 1.05f) / 0.05f);
        const float continuousWeight = transition * transition * (3.0f - 2.0f * transition);
        const float safeRefinement = std::isfinite(refinement) ? juce::jlimit(0.0f, 1.0f, refinement) : 0.0f;
        const float blend = legacyWeight + safeRefinement
            * (continuousWeight - legacyWeight);
        if (blend <= 0.0f || resampleKernels.empty())
            return readInterpolated(absPos);

        const float cutoff = juce::jlimit(kMinimumResampleCutoff, 1.0f,
            1.0f / juce::jmax(1.0f, sourceIncrement));
        const float bandPosition = (cutoff - kMinimumResampleCutoff)
            / (1.0f - kMinimumResampleCutoff) * (float) (kResampleCutoffBands - 1);
        const float clampedBandPosition = juce::jlimit(0.0f,
            (float) (kResampleCutoffBands - 1), bandPosition);
        const int band0 = juce::jlimit(0, kResampleCutoffBands - 1,
            (int) std::floor(clampedBandPosition));
        const int band1 = juce::jmin(kResampleCutoffBands - 1, band0 + 1);
        const float bandFraction = clampedBandPosition - (float) band0;

        const long long i0 = (long long) std::floor(absPos);
        const float fraction = juce::jlimit(0.0f, 1.0f,
            (float) (absPos - (double) i0));
        const float phasePosition = fraction * (float) (kResamplePhases - 1);
        const int phase0 = juce::jlimit(0, kResamplePhases - 1,
            (int) std::floor(phasePosition));
        const int phase1 = juce::jmin(kResamplePhases - 1, phase0 + 1);
        const float phaseFraction = phasePosition - (float) phase0;

        // Do not quantise cutoff or fractional phase while a glide/vibrato is
        // moving.  Every table kernel has unity DC gain, so bilinear blending
        // retains that gain while removing the old small band/phase steps.
        const size_t offset00 = kernelOffsetFor(band0, phase0);
        const size_t offset01 = kernelOffsetFor(band0, phase1);
        const size_t offset10 = kernelOffsetFor(band1, phase0);
        const size_t offset11 = kernelOffsetFor(band1, phase1);
        float output = 0.0f;
        for (int tap = 0; tap < kResampleTaps; ++tap)
        {
            const int sourceOffset = tap - (kResampleTaps / 2 - 1);
            const size_t kernelTap = (size_t) tap;
            const float phase0Coefficient = resampleKernels[offset00 + kernelTap]
                + phaseFraction * (resampleKernels[offset01 + kernelTap]
                    - resampleKernels[offset00 + kernelTap]);
            const float phase1Coefficient = resampleKernels[offset10 + kernelTap]
                + phaseFraction * (resampleKernels[offset11 + kernelTap]
                    - resampleKernels[offset10 + kernelTap]);
            const float coefficient = phase0Coefficient + bandFraction
                * (phase1Coefficient - phase0Coefficient);
            output += sourceSample(i0 + (long long) sourceOffset) * coefficient;
        }
        if (blend < 1.0f)
        {
            const float hermite = readInterpolated(absPos);
            output = hermite + blend * (output - hermite);
        }
        return std::isfinite(output) ? output : 0.0f;
    }

public:
    // Pitch marks use a tiny five-point binomial low-pass before finding the
    // crossing. It suppresses very high frequency crossings; it is not a
    // fundamental extractor. The synthesiser also checks phase consistency
    // against its active grains before accepting a new mark.
    double findRisingPitchMarkAtOrBefore(double absPos, int searchRadius) const
    {
        if (!std::isfinite(absPos) || size <= 0 || validSamples < 5)
            return (double) writeHead;

        const long long centre = (long long) std::floor(absPos);
        const long long start = centre - juce::jmax(1, searchRadius);
        double bestPosition = absPos;
        double bestDistance = (double) searchRadius + 1.0;
        // Carry the five-sample binomial window while scanning. This keeps the
        // robust marker to one new circular-buffer read per candidate instead
        // of re-reading the same five samples at every position.
        float x0 = sourceSample(start - 3);
        float x1 = sourceSample(start - 2);
        float x2 = sourceSample(start - 1);
        float x3 = sourceSample(start);
        float x4 = sourceSample(start + 1);
        float previous = binomialPitchMark(x0, x1, x2, x3, x4);

        for (long long i = start; i <= centre; ++i)
        {
            const float next = sourceSample(i + 2);
            const float current = binomialPitchMark(x1, x2, x3, x4, next);
            const float slope = current - previous;
            if (std::isfinite(previous) && std::isfinite(current)
                && previous <= 0.0f && current > 0.0f && slope > 1.0e-9f)
            {
                // previous is centred at i-1 and current at i. The old
                // coordinate was one sample late, so the marker could fail
                // its own rising-crossing validity check on the next read.
                const double crossing = (double) (i - 1) - (double) previous / (double) slope;
                const double distance = absPos - crossing;
                if (distance >= 0.0 && distance < bestDistance)
                {
                    bestDistance = distance;
                    bestPosition = crossing;
                }
            }
            previous = current;
            x1 = x2;
            x2 = x3;
            x3 = x4;
            x4 = next;
        }
        return bestPosition;
    }

    bool isValidRisingPitchMark(double marker) const
    {
        if (!std::isfinite(marker) || size <= 0 || validSamples < 5)
            return false;

        const long long upperIndex = (long long) std::ceil(marker);
        // All samples of both centred five-point windows must belong to this
        // timeline. Zero padding at an unprimed/reset boundary is not a mark.
        const long long oldestRetained = writeHead - (long long) validSamples;
        if (upperIndex - 3 < oldestRetained || upperIndex + 2 >= writeHead)
            return false;
        const float before = pitchMarkSample(upperIndex - 1);
        const float after = pitchMarkSample(upperIndex);
        if (!std::isfinite(before) || !std::isfinite(after) || before > 0.0f)
            return false;
        if (after > 0.0f && after - before > 1.0e-9f)
        {
            const double crossing = (double) (upperIndex - 1)
                - (double) before / (double) (after - before);
            // A failed bounded search returns the requested position. Merely
            // sharing a rising sample interval does not make that fallback a
            // genuine crossing, especially if the real crossing was later.
            return std::abs(marker - crossing) <= 1.0e-5;
        }

        // A search interpolates [0, positive] to the exact integer position
        // of the zero sample (also the end of a zero plateau). ceil(marker)
        // then points AT zero, so validate the following interval as well.
        if (marker == (double) upperIndex && after == 0.0f
            && upperIndex + 3 < writeHead)
        {
            const float next = pitchMarkSample(upperIndex + 1);
            return std::isfinite(next) && next > 1.0e-9f;
        }
        return false;
    }

    // Find a nearby rising zero crossing to use as a lightweight pitch mark.
    // The search is only performed when a grain is renewed, never per sample.
    double findNearestRisingZeroCrossing(double absPos, int searchRadius) const
    {
        if (!std::isfinite(absPos) || size <= 0 || validSamples < 2)
            return (double) writeHead;

        const long long centre = (long long) std::llround(absPos);
        const long long start = centre - juce::jmax(1, searchRadius);
        const long long end = centre + juce::jmax(1, searchRadius);
        double bestPosition = absPos;
        double bestDistance = (double) searchRadius + 1.0;

        for (long long i = start; i <= end; ++i)
        {
            const float previous = sourceSample(i - 1);
            const float current = sourceSample(i);
            if (std::isfinite(previous) && std::isfinite(current)
                && previous <= 0.0f && current > 0.0f)
            {
                const double crossing = (double) (i - 1) - (double) previous / (double) (current - previous);
                const double distance = std::abs(crossing - absPos);
                if (distance < bestDistance)
                {
                    bestDistance = distance;
                    bestPosition = crossing;
                }
            }
        }
        return bestPosition;
    }

    // When a grain is started, a future crossing is unsafe: a fast upward
    // read can otherwise reach unwritten samples before its window ends.  The
    // previous crossing gives the same phase-reference benefit without ever
    // compromising the fixed-latency safety margin.
    double findNearestRisingZeroCrossingAtOrBefore(double absPos, int searchRadius) const
    {
        if (!std::isfinite(absPos) || size <= 0 || validSamples < 2)
            return (double) writeHead;

        const long long centre = (long long) std::floor(absPos);
        const long long start = centre - juce::jmax(1, searchRadius);
        double bestPosition = absPos;
        double bestDistance = (double) searchRadius + 1.0;

        for (long long i = start; i <= centre; ++i)
        {
            const float previous = sourceSample(i - 1);
            const float current = sourceSample(i);
            if (std::isfinite(previous) && std::isfinite(current)
                && previous <= 0.0f && current > 0.0f)
            {
                const double crossing = (double) (i - 1) - (double) previous / (double) (current - previous);
                if (crossing <= absPos)
                {
                    const double distance = absPos - crossing;
                    if (distance < bestDistance)
                    {
                        bestDistance = distance;
                        bestPosition = crossing;
                    }
                }
            }
        }
        return bestPosition;
    }

    long long getWriteHead() const { return writeHead; }
    int getSize() const { return size; }

private:
    static constexpr int kResampleTaps = 12;
    static constexpr int kResamplePhases = 128;
    static constexpr int kResampleCutoffBands = 24;
    static constexpr float kMinimumResampleCutoff = 0.25f;
    static constexpr int kEnhancedMaximumTaps = 64;
    static constexpr int kEnhancedCutoffBands = 48;
    static constexpr float kEnhancedMinimumCutoff = 0.20f;

    struct EnhancedKernelConfiguration
    {
        float sourceIncrement = -1.0f;
        float bandFraction = 0.0f;
        int firstTap = 0, lastTap = 0;
        size_t bandOffset0 = 0, bandOffset1 = 0;
    };

    static float sinc(float x)
    {
        const float piX = juce::MathConstants<float>::pi * x;
        return std::abs(piX) < 1.0e-5f ? 1.0f : std::sin(piX) / piX;
    }

    size_t kernelOffsetFor(int band, int phase) const
    {
        return ((size_t) band * (size_t) kResamplePhases + (size_t) phase)
            * (size_t) kResampleTaps;
    }

    static size_t enhancedKernelOffsetFor(int band, int phase)
    {
        return ((size_t) band * (size_t) kResamplePhases + (size_t) phase)
            * (size_t) kEnhancedMaximumTaps;
    }

    float readEnhancedBandLimited(double absPos, float sourceIncrement) const
    {
        const float transition = juce::jlimit(0.0f, 1.0f,
            (sourceIncrement - 1.05f) / 0.05f);
        const float blend = transition * transition * (3.0f - 2.0f * transition);
        if (blend <= 0.0f)
            return readInterpolated(absPos);

        // All four grains of a voice share a ratio. Cache only the most recent
        // cutoff calculation, so the per-grain reads need phase interpolation
        // and a bounded dot product, without a lookup/queue or an allocation.
        auto& configuration = enhancedKernelConfiguration;
        if (configuration.sourceIncrement != sourceIncrement)
        {
            const float ratio = juce::jlimit(1.0f, 4.0f, sourceIncrement);
            // Reserve a transition band below output Nyquist. At 2x/4x the
            // guard is 0.88/0.82, rather than centring a 12-tap transition at
            // Nyquist where its first aliased components were barely reduced.
            const float guard = 0.76f + 0.24f / ratio;
            const float cutoff = juce::jlimit(kEnhancedMinimumCutoff, 1.0f, guard / ratio);
            const float bandPosition = (cutoff - kEnhancedMinimumCutoff)
                / (1.0f - kEnhancedMinimumCutoff) * (float) (kEnhancedCutoffBands - 1);
            const int band0 = juce::jlimit(0, kEnhancedCutoffBands - 1,
                (int) std::floor(bandPosition));
            const int band1 = juce::jmin(kEnhancedCutoffBands - 1, band0 + 1);
            configuration.sourceIncrement = sourceIncrement;
            configuration.bandFraction = bandPosition - (float) band0;
            configuration.bandOffset0 = enhancedKernelOffsetFor(band0, 0);
            configuration.bandOffset1 = enhancedKernelOffsetFor(band1, 0);
            const int taps = juce::jmax(enhancedTapCounts[(size_t) band0],
                enhancedTapCounts[(size_t) band1]);
            configuration.firstTap = (kEnhancedMaximumTaps - taps) / 2;
            configuration.lastTap = configuration.firstTap + taps;
        }

        const long long i0 = (long long) std::floor(absPos);
        const float fraction = juce::jlimit(0.0f, 1.0f, (float) (absPos - (double) i0));
        const float phasePosition = fraction * (float) (kResamplePhases - 1);
        const int phase0 = juce::jlimit(0, kResamplePhases - 1,
            (int) std::floor(phasePosition));
        const int phase1 = juce::jmin(kResamplePhases - 1, phase0 + 1);
        const float phaseFraction = phasePosition - (float) phase0;
        const size_t phaseOffset0 = (size_t) phase0 * (size_t) kEnhancedMaximumTaps;
        const size_t phaseOffset1 = (size_t) phase1 * (size_t) kEnhancedMaximumTaps;
        const size_t offset00 = configuration.bandOffset0 + phaseOffset0;
        const size_t offset01 = configuration.bandOffset0 + phaseOffset1;
        const size_t offset10 = configuration.bandOffset1 + phaseOffset0;
        const size_t offset11 = configuration.bandOffset1 + phaseOffset1;

        float output = 0.0f;
        for (int tap = configuration.firstTap; tap < configuration.lastTap; ++tap)
        {
            const size_t index = (size_t) tap;
            const float phase0Coefficient = enhancedResampleKernels[offset00 + index]
                + phaseFraction * (enhancedResampleKernels[offset01 + index]
                    - enhancedResampleKernels[offset00 + index]);
            const float phase1Coefficient = enhancedResampleKernels[offset10 + index]
                + phaseFraction * (enhancedResampleKernels[offset11 + index]
                    - enhancedResampleKernels[offset10 + index]);
            const float coefficient = phase0Coefficient + configuration.bandFraction
                * (phase1Coefficient - phase0Coefficient);
            const int sourceOffset = tap - (kEnhancedMaximumTaps / 2 - 1);
            output += sourceSample(i0 + (long long) sourceOffset) * coefficient;
        }
        if (blend < 1.0f)
        {
            const float hermite = readInterpolated(absPos);
            output = hermite + blend * (output - hermite);
        }
        return std::isfinite(output) ? output : 0.0f;
    }

    float pitchMarkSample(long long absoluteIndex) const
    {
        // [1 4 6 4 1] / 16: a light, symmetric high-frequency smoother. Its
        // phase is consistent for all searches, with vocal fundamentals well
        // inside its passband; lower harmonics can still have extra crossings.
        return binomialPitchMark(sourceSample(absoluteIndex - 2),
                                 sourceSample(absoluteIndex - 1),
                                 sourceSample(absoluteIndex),
                                 sourceSample(absoluteIndex + 1),
                                 sourceSample(absoluteIndex + 2));
    }

    static float binomialPitchMark(float x0, float x1, float x2, float x3, float x4)
    {
        const float output = (x0 + 4.0f * x1 + 6.0f * x2 + 4.0f * x3 + x4) * 0.0625f;
        return std::isfinite(output) ? output : 0.0f;
    }

    float sourceSample(long long absoluteIndex) const
    {
        const long long oldestRetained = writeHead - (long long) validSamples;
        if (absoluteIndex < oldestRetained || absoluteIndex >= writeHead)
            return 0.0f;

        const float sample = buf[(size_t) wrapIndex(absoluteIndex)];
        return std::isfinite(sample) ? sample : 0.0f;
    }

    void buildResampleKernels()
    {
        resampleKernels.assign((size_t) kResampleCutoffBands
            * (size_t) kResamplePhases * (size_t) kResampleTaps, 0.0f);

        for (int band = 0; band < kResampleCutoffBands; ++band)
        {
            const float cutoff = kMinimumResampleCutoff
                + (1.0f - kMinimumResampleCutoff) * (float) band
                    / (float) (kResampleCutoffBands - 1);
            for (int phase = 0; phase < kResamplePhases; ++phase)
            {
                const float fractional = (float) phase / (float) (kResamplePhases - 1);
                const size_t offset = ((size_t) band * (size_t) kResamplePhases
                    + (size_t) phase) * (size_t) kResampleTaps;
                float normaliser = 0.0f;

                for (int tap = 0; tap < kResampleTaps; ++tap)
                {
                    const int sampleOffset = tap - (kResampleTaps / 2 - 1);
                    const float x = (float) sampleOffset - fractional;
                    const float windowPhase = (float) tap / (float) (kResampleTaps - 1);
                    const float blackman = 0.42f
                        - 0.5f * std::cos(juce::MathConstants<float>::twoPi * windowPhase)
                        + 0.08f * std::cos(2.0f * juce::MathConstants<float>::twoPi * windowPhase);
                    const float coefficient = cutoff * sinc(cutoff * x) * blackman;
                    resampleKernels[offset + (size_t) tap] = coefficient;
                    normaliser += coefficient;
                }

                if (std::abs(normaliser) > 1.0e-8f)
                    for (int tap = 0; tap < kResampleTaps; ++tap)
                        resampleKernels[offset + (size_t) tap] /= normaliser;
                else
                    resampleKernels[offset + (size_t) (kResampleTaps / 2 - 1)] = 1.0f;
            }
        }
    }

    void buildEnhancedResampleKernels()
    {
        enhancedResampleKernels.assign((size_t) kEnhancedCutoffBands
            * (size_t) kResamplePhases * (size_t) kEnhancedMaximumTaps, 0.0f);
        for (int band = 0; band < kEnhancedCutoffBands; ++band)
        {
            const float cutoff = kEnhancedMinimumCutoff
                + (1.0f - kEnhancedMinimumCutoff) * (float) band
                    / (float) (kEnhancedCutoffBands - 1);
            // Work increases only for larger shifts: approximately 24 taps at
            // a fifth, 32 at an octave, and at most 64 at two octaves. Adjacent
            // cutoff banks share the same centre and include zero padding, so
            // bilinear interpolation also crossfades differing support sizes.
            const int requestedTaps = 2 * (int) std::ceil(7.0f / cutoff);
            const int taps = juce::jlimit(24, kEnhancedMaximumTaps, requestedTaps);
            enhancedTapCounts[(size_t) band] = taps;
            const int firstTap = (kEnhancedMaximumTaps - taps) / 2;
            for (int phase = 0; phase < kResamplePhases; ++phase)
            {
                const float fractional = (float) phase / (float) (kResamplePhases - 1);
                const size_t offset = enhancedKernelOffsetFor(band, phase);
                float normaliser = 0.0f;
                for (int localTap = 0; localTap < taps; ++localTap)
                {
                    const int tap = firstTap + localTap;
                    const float x = (float) (tap - (kEnhancedMaximumTaps / 2 - 1)) - fractional;
                    const float windowPhase = (float) localTap / (float) (taps - 1);
                    const float blackman = 0.42f
                        - 0.5f * std::cos(juce::MathConstants<float>::twoPi * windowPhase)
                        + 0.08f * std::cos(2.0f * juce::MathConstants<float>::twoPi * windowPhase);
                    const float coefficient = cutoff * sinc(cutoff * x) * blackman;
                    enhancedResampleKernels[offset + (size_t) tap] = coefficient;
                    normaliser += coefficient;
                }
                if (std::abs(normaliser) > 1.0e-8f)
                    for (int tap = firstTap; tap < firstTap + taps; ++tap)
                        enhancedResampleKernels[offset + (size_t) tap] /= normaliser;
                else
                    enhancedResampleKernels[offset + (size_t) (kEnhancedMaximumTaps / 2 - 1)] = 1.0f;
            }
        }
    }

    int wrapIndex(long long i) const
    {
        const long long m = i % (long long) size;
        return (int) (m < 0 ? m + size : m);
    }

    std::vector<float> buf;
    std::vector<float> resampleKernels;
    std::vector<float> enhancedResampleKernels;
    std::array<int, kEnhancedCutoffBands> enhancedTapCounts {};
    mutable EnhancedKernelConfiguration enhancedKernelConfiguration;
    bool enhancedResamplingTarget = false;
    float enhancedResamplingBlend = 0.0f;
    float qualityTransitionStep = 1.0f / 960.0f;
    long long writeHead = 0;
    int validSamples = 0;
    int size = 0;
};
