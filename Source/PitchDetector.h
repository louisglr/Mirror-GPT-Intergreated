#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>
#include <cmath>
#include <juce_core/juce_core.h>

// Real-time YIN tracker with bounded audio-thread work.
//
// A conventional YIN implementation performs the entire difference function
// in one hop. At a low vocal range that meant roughly 177,000 multiply/add
// operations in a *single* audio callback sample every 10 ms. The total
// analysis work is still necessary for the same detector quality, but it is
// now spread in deterministic slices over successive input samples. A frame
// snapshot is analysed in the background while the live history keeps filling;
// no allocation, resize, FFT, lock or unbounded loop happens in pushSample().
class PitchDetector
{
public:
    void prepare(double inputSampleRate)
    {
        prepared = false;
        inputRate = std::isfinite(inputSampleRate) && inputSampleRate >= 1000.0
            ? inputSampleRate : 44100.0;
        // Always derive the integer factor from the target analysis rate.
        // The former 30 kHz threshold left uncommon but valid 22.05, 24 and
        // 29.4 kHz hosts on three different behaviours, and 29.4 kHz could not
        // fit the full 55 Hz lag into this fixed analysis window. They now all
        // decimate by two, yielding 11.025, 12 and 14.7 kHz respectively.
        decimationFactor = juce::jmax(1,
            (int) std::ceil(inputRate / kTargetAnalysisRate));
        analysisSampleRate = inputRate / (double) decimationFactor;

        // 896 samples are roughly 56 ms at 16 kHz: over three periods at
        // 55 Hz, but far cheaper than the previous 1024-sample scan.
        windowSize = 896;
        maxLag = windowSize / 2;
        hopSize = juce::jmax(1, (int) std::lround(analysisSampleRate * 0.010));

        history.assign((size_t) windowSize, 0.0f);
        frame.assign((size_t) windowSize, 0.0f);
        diffFn.assign((size_t) maxLag + 1, 0.0f);
        cmnd.assign((size_t) maxLag + 1, 1.0f);

        // Four inexpensive one-pole stages plus the decimation average give
        // the detector meaningful anti-alias rejection without allocating or
        // using an FFT in processBlock.
        const float antiAliasHz = juce::jmin(6000.0f,
            (float) analysisSampleRate * 0.30f);
        const float nextAntiAliasCoeff = 1.0f - std::exp(
            -juce::MathConstants<float>::twoPi * antiAliasHz / (float) inputRate);
        antiAliasCoeff = std::isfinite(nextAntiAliasCoeff)
            ? juce::jlimit(0.0f, 1.0f, nextAntiAliasCoeff) : 0.3f;
        // Approximate low-frequency centroid of the causal anti-alias stages
        // and decimation average, for informational estimate timestamps.
        frontEndDelaySamples = 4.0 * (1.0 - (double) antiAliasCoeff)
            / juce::jmax(1.0e-9, (double) antiAliasCoeff)
            + 0.5 * (double) (decimationFactor - 1);
        // Preserve the original ~10.5 Hz DC rejection at every host rate.  A
        // fixed per-sample coefficient moved the corner above 45 Hz at 192 kHz
        // and could thin low voices before pitch analysis.
        const float nextDcRemovalCoeff = 1.0f - std::exp(
            -juce::MathConstants<float>::twoPi * 10.5f / (float) inputRate);
        dcRemovalCoeff = std::isfinite(nextDcRemovalCoeff)
            ? juce::jlimit(0.0f, 1.0f, nextDcRemovalCoeff) : 0.0015f;
        reset();
        prepared = true;
    }

    void reset()
    {
        std::fill(history.begin(), history.end(), 0.0f);
        std::fill(frame.begin(), frame.end(), 0.0f);
        std::fill(diffFn.begin(), diffFn.end(), 0.0f);
        std::fill(cmnd.begin(), cmnd.end(), 1.0f);

        writePos = 0;
        inputSampleCount = 0;
        snapshotNewestInputSample = 0;
        estimateSourcePosition = -1.0;
        hopCounter = 0;
        validHistorySamples = 0;
        decimationPhase = 0;
        decimationSum = 0.0f;
        dcState = 0.0f;
        antiAlias1 = antiAlias2 = antiAlias3 = antiAlias4 = 0.0f;
        lastFrequency = 0.0f;
        trackedFrequency = 0.0f;
        lastConfidence = 0.0f;
        pendingOctaveFrequency = 0.0f;
        pendingOctaveFrames = 0;
        unvoicedFrames = 0;
        estimateRevision = 0;

        analysisState = AnalysisState::idle;
        analysisQueued = false;
        snapshotWritePos = 0;
        snapshotIndex = 0;
        frameEnergy = 0.0f;
        frameMinHz = expectedMinHz;
        frameMaxHz = expectedMaxHz;
        frameMinTau = 2;
        frameMaxTau = 4;
        frameUsable = 0;
        differenceTau = 1;
        differenceIndex = 0;
        differenceSum = 0.0f;
        cmndTau = 1;
        cmndRunningSum = 0.0f;
        scanTau = 2;
    }

    void pushSample(float x)
    {
        if (!prepared)
            return;
        ++inputSampleCount;

        // A bad host/input sample must not poison a recursive state and leave
        // the tracker unstable for the rest of a session.
        if (!std::isfinite(x))
            x = 0.0f;

        // Recover the inexpensive recursive input front-end locally. A single
        // invalid state must not contaminate every later detector frame, and a
        // full history reset would be unnecessarily disruptive here.
        if (!std::isfinite(dcState) || !std::isfinite(antiAlias1)
            || !std::isfinite(antiAlias2) || !std::isfinite(antiAlias3)
            || !std::isfinite(antiAlias4) || !std::isfinite(decimationSum)
            || !std::isfinite(antiAliasCoeff) || !std::isfinite(dcRemovalCoeff))
        {
            dcState = antiAlias1 = antiAlias2 = antiAlias3 = antiAlias4 = 0.0f;
            decimationSum = 0.0f;
            decimationPhase = 0;
            antiAliasCoeff = 0.3f;
            dcRemovalCoeff = 0.0015f;
        }

        dcState += dcRemovalCoeff * (x - dcState);
        const float dcFree = x - dcState;

        antiAlias1 += antiAliasCoeff * (dcFree - antiAlias1);
        antiAlias2 += antiAliasCoeff * (antiAlias1 - antiAlias2);
        antiAlias3 += antiAliasCoeff * (antiAlias2 - antiAlias3);
        antiAlias4 += antiAliasCoeff * (antiAlias3 - antiAlias4);
        decimationSum += antiAlias4;

        if (++decimationPhase >= decimationFactor)
        {
            const float analysisSample = decimationSum / (float) decimationFactor;
            decimationSum = 0.0f;
            decimationPhase = 0;

            history[(size_t) writePos] = std::isfinite(analysisSample) ? analysisSample : 0.0f;
            writePos = (writePos + 1) % windowSize;
            validHistorySamples = juce::jmin(windowSize, validHistorySamples + 1);

            if (++hopCounter >= hopSize)
            {
                hopCounter = 0;
                requestAnalysis();
            }
        }

        // Do this on every input sample, not just on decimated samples. It
        // spreads one analysis hop across the whole host buffer and bounds the
        // worst single-sample workload even at 64-sample I/O settings.
        advanceAnalysis(kWorkUnitsPerInputSample);
    }

    float getFrequency() const { return lastFrequency; }
    // Validated, octave-guarded estimate BEFORE the legacy display/control
    // EMA. Auto uses it for source compensation; Manual/MIDI keep getFrequency.
    float getTrackedFrequency() const { return trackedFrequency; }
    float getConfidence() const { return lastConfidence; }
    std::uint32_t getRevision() const { return estimateRevision; }
    bool isPrimed() const { return validHistorySamples >= windowSize; }

    // Revision changes apply to the NEXT complete analysis frame. Never mix
    // two difference-function layouts inside an in-progress sliced analysis,
    // and never clear live input history for a user-facing quality switch.
    void setEnhancedTracking(bool enabled) { enhancedTracking = enabled; }

    // Representative source-pair centre, in zero-based input sample positions,
    // for the last valid estimate. This includes the analysis frame location
    // and approximate front-end delay; it is not an exact note-onset timestamp
    // or a promise that every active synthesis grain reads that same instant.
    double getEstimateSourcePosition() const { return estimateSourcePosition; }

    void setVocalRange(int range)
    {
        static constexpr float minHz[] = { 55.0f, 55.0f, 75.0f, 95.0f, 145.0f, 210.0f };
        static constexpr float maxHz[] = { 1100.0f, 250.0f, 350.0f, 550.0f, 750.0f, 1100.0f };
        const int index = juce::jlimit(0, 5, range);
        if (index != vocalRangeIndex)
        {
            pendingOctaveFrames = 0;
            pendingOctaveFrequency = 0.0f;
            vocalRangeIndex = index;
        }
        expectedMinHz = minHz[index];
        expectedMaxHz = maxHz[index];
    }

    void setInstrumentRange()
    {
        // Same bounded YIN work/window; extend the upper register for a
        // single saxophone, trumpet or flute. Chords are not tracked here.
        if (vocalRangeIndex != 6)
        {
            pendingOctaveFrames = 0;
            pendingOctaveFrequency = 0.0f;
            vocalRangeIndex = 6;
        }
        expectedMinHz = 55.0f;
        expectedMaxHz = 2000.0f;
    }

private:
    static constexpr double kTargetAnalysisRate = 16000.0;
    // One unit is one short scalar operation from Copy, Difference, CMND or
    // Scan. 640 units is over 275x smaller than the old worst YIN burst while
    // still completing a 48 kHz / 55 Hz frame before the next 10 ms hop.
    static constexpr int kWorkUnitsPerInputSample = 640;

    enum class AnalysisState
    {
        idle,
        snapshot,
        difference,
        cmnd,
        scan
    };

    void requestAnalysis()
    {
        if (validHistorySamples < windowSize)
        {
            markUnvoiced();
            ++estimateRevision;
            return;
        }

        if (analysisState == AnalysisState::idle)
            beginAnalysis();
        else
            // A boolean is intentional: a fresh snapshot after the current
            // frame is more useful than a growing queue of stale analyses.
            analysisQueued = true;
    }

    void beginAnalysis()
    {
        // writePos points to the oldest element once the ring is full. Freeze
        // it and the range for a self-consistent frame while new audio arrives.
        snapshotWritePos = writePos;
        // A queued frame can begin between decimated writes. Its newest
        // history sample belongs to the last completed decimation group.
        snapshotNewestInputSample = inputSampleCount - 1 - (std::uint64_t) decimationPhase;
        frameEnhancedTracking = enhancedTracking;
        // Lock down the oldest sample before the live ring can overwrite that
        // slot on a following decimated input sample. The remaining copy stays
        // work-sliced exactly as before.
        const float first = history[(size_t) snapshotWritePos];
        const float safeFirst = std::isfinite(first) ? first : 0.0f;
        frame[0] = safeFirst;
        snapshotIndex = 1;
        frameEnergy = safeFirst * safeFirst;
        frameMinHz = expectedMinHz;
        frameMaxHz = expectedMaxHz;
        analysisState = AnalysisState::snapshot;
    }

    void completeAnalysis()
    {
        analysisState = AnalysisState::idle;
        if (analysisQueued)
        {
            analysisQueued = false;
            beginAnalysis();
        }
    }

    void finishUnvoicedAnalysis()
    {
        markUnvoiced();
        ++estimateRevision;
        completeAnalysis();
    }

    float refinePeriod(int tauEstimate) const
    {
        // Keep Classic's CMND interpolation and rounding unchanged. Its
        // normalisation also keeps long-period note transitions stable.
        float betterTau = (float) tauEstimate;
        const float left = cmnd[(size_t) (tauEstimate - 1)];
        const float centre = cmnd[(size_t) tauEstimate];
        const float right = cmnd[(size_t) (tauEstimate + 1)];
        const float cmndDenominator = 2.0f * centre - right - left;
        if (std::abs(cmndDenominator) > 1.0e-9f)
            betterTau += 0.5f * (right - left) / cmndDenominator;
        if (!frameEnhancedTracking || betterTau >= 40.0f)
            return betterTau;

        // At short periods the normalisation skews the valley sharp.
        // Fit the unnormalised differences instead, fading out the correction
        // from 32 to 40 analysis samples (500 to 400 Hz at 16 kHz).
        const float s0 = diffFn[(size_t) (tauEstimate - 1)];
        const float s1 = diffFn[(size_t) tauEstimate];
        const float s2 = diffFn[(size_t) (tauEstimate + 1)];
        const float denominator = 2.0f * s1 - s2 - s0;
        if (!(denominator < -1.0e-9f))
            return betterTau;

        // CMND can choose the bin next to the raw minimum. Allow just
        // over half a sample, without extrapolating across a flat valley.
        float offset = juce::jlimit(-0.625f, 0.625f, 0.5f * (s2 - s0) / denominator);
        if (tauEstimate > 2 && tauEstimate + 2 <= frameMaxTau)
        {
            // A sinusoid's difference valley is a raised cosine. Its
            // two-step / one-step curvature ratio is 4 - 4 sin²(w/2).
            // Use the leading correction to the parabolic offset, bounded
            // for non-periodic material. No extra sample pairs or scans.
            const float wider = 2.0f * s1 - diffFn[(size_t) (tauEstimate - 2)]
                                          - diffFn[(size_t) (tauEstimate + 2)];
            const float curvature = juce::jlimit(0.0f, 2.0f, 4.0f - wider / denominator);
            offset += offset * (1.0f - 4.0f * offset * offset) * (curvature / 12.0f);
        }
        const float refined = (float) tauEstimate + offset;
        const float blend = juce::jmin(1.0f, (40.0f - betterTau) / 8.0f);
        return betterTau + blend * (refined - betterTau);
    }

    void finishCandidateAnalysis(int tauEstimate)
    {
        const float betterTau = refinePeriod(tauEstimate);
        const float confidence = juce::jlimit(0.0f, 1.0f, 1.0f - cmnd[(size_t) tauEstimate]);
        float candidate = betterTau > 1.0f
            ? (float) analysisSampleRate / betterTau : 0.0f;
        // Tiny phase-dependent errors at an exact limit must not repeatedly
        // drop a held note. Allow one cent, then enforce the actual limits.
        constexpr float oneCent = 0.00057779f; // 2^(1/1200) - 1
        const float tolerance = frameEnhancedTracking ? oneCent : 0.0f;
        if (!std::isfinite(candidate) || candidate < frameMinHz * (1.0f - tolerance)
            || candidate > frameMaxHz * (1.0f + tolerance))
        {
            finishUnvoicedAnalysis();
            return;
        }

        candidate = juce::jlimit(frameMinHz, frameMaxHz, candidate);
        candidate = suppressTransientOctaveJump(candidate, confidence);
        const double pairCentre = 0.5 * (double) (frameUsable - 1)
            + (frameEnhancedTracking ? (double) frameMaxTau - 0.5 * (double) betterTau
                                     : 0.5 * (double) betterTau);
        estimateSourcePosition = (double) snapshotNewestInputSample
            - ((double) (windowSize - 1) - pairCentre) * (double) decimationFactor
            - frontEndDelaySamples;
        candidate = juce::jlimit(frameMinHz, frameMaxHz, candidate);
        trackedFrequency = candidate;
        const float response = confidence > 0.78f ? 0.40f : 0.22f;
        lastFrequency = lastFrequency > 0.0f
            ? lastFrequency + (candidate - lastFrequency) * response
            : candidate;
        lastFrequency = std::isfinite(lastFrequency) ? lastFrequency : 0.0f;
        lastConfidence = confidence;
        unvoicedFrames = 0;
        ++estimateRevision;
        completeAnalysis();
    }

    bool passesYinThreshold(int tau) const
    {
        if (cmnd[(size_t) tau] < 0.15f)
            return true;

        // At 22.05 kHz a 2 kHz instrument has a period of 5.5125 analysis
        // samples. Both nearest lags can just miss 0.15, selecting the
        // octave below. Only consider that ambiguity at very short periods,
        // when two adjacent bins agree and two full cycles match closely.
        // Inactive at standard 44.1 kHz and higher host rates.
        if (!frameEnhancedTracking || tau > 6 || analysisSampleRate > 6.0 * frameMaxHz
            || cmnd[(size_t) tau] >= 0.165f)
            return false;
        const int neighbour = cmnd[(size_t) (tau - 1)] < cmnd[(size_t) (tau + 1)]
            ? tau - 1 : tau + 1;
        const int twoPeriods = tau + neighbour;
        return twoPeriods <= frameMaxTau && cmnd[(size_t) neighbour] < 0.18f
            && cmnd[(size_t) twoPeriods] < 0.005f;
    }

    void advanceAnalysis(int budget)
    {
        while (budget > 0 && analysisState != AnalysisState::idle)
        {
            if (analysisState == AnalysisState::snapshot)
            {
                while (budget > 0 && snapshotIndex < windowSize)
                {
                    const float sample = history[(size_t) ((snapshotWritePos + snapshotIndex) % windowSize)];
                    const float safeSample = std::isfinite(sample) ? sample : 0.0f;
                    frame[(size_t) snapshotIndex] = safeSample;
                    frameEnergy += safeSample * safeSample;
                    ++snapshotIndex;
                    --budget;
                }

                if (snapshotIndex < windowSize)
                    break;

                if (!std::isfinite(frameEnergy)
                    || frameEnergy / (float) windowSize < 1.5e-7f)
                {
                    finishUnvoicedAnalysis();
                    continue;
                }

                // Every lag uses the same number of pairs. Classic preserves
                // the original common region. Enhanced aligns each pair set's
                // right edge to the most recent sample, rather than ignoring
                // up to (maxTau - tau) newer samples for higher input notes.
                frameMinTau = juce::jlimit(2, maxLag - 3,
                    (int) std::floor((float) analysisSampleRate / frameMaxHz) - 1);
                frameMaxTau = juce::jlimit(frameMinTau + 2, maxLag - 1,
                    (int) std::ceil((float) analysisSampleRate / frameMinHz) + 2);
                frameUsable = windowSize - frameMaxTau;
                diffFn[0] = 1.0f;
                cmnd[0] = 1.0f;
                differenceTau = 1;
                differenceIndex = 0;
                differenceSum = 0.0f;
                analysisState = AnalysisState::difference;
                continue;
            }

            if (analysisState == AnalysisState::difference)
            {
                while (budget > 0 && differenceTau <= frameMaxTau)
                {
                    const int recentOffset = frameEnhancedTracking
                        ? frameMaxTau - differenceTau : 0;
                    const float difference = frame[(size_t) (differenceIndex + recentOffset)]
                        - frame[(size_t) (differenceIndex + recentOffset + differenceTau)];
                    differenceSum += difference * difference;
                    ++differenceIndex;
                    --budget;

                    if (differenceIndex >= frameUsable)
                    {
                        diffFn[(size_t) differenceTau] = std::isfinite(differenceSum)
                            ? differenceSum : 0.0f;
                        ++differenceTau;
                        differenceIndex = 0;
                        differenceSum = 0.0f;
                    }
                }

                if (differenceTau <= frameMaxTau)
                    break;

                cmndTau = 1;
                cmndRunningSum = 0.0f;
                analysisState = AnalysisState::cmnd;
                continue;
            }

            if (analysisState == AnalysisState::cmnd)
            {
                while (budget > 0 && cmndTau <= frameMaxTau)
                {
                    cmndRunningSum += diffFn[(size_t) cmndTau];
                    cmnd[(size_t) cmndTau] = cmndRunningSum > 0.0f
                        ? diffFn[(size_t) cmndTau] * (float) cmndTau / cmndRunningSum
                        : 1.0f;
                    ++cmndTau;
                    --budget;
                }

                if (cmndTau <= frameMaxTau)
                    break;

                scanTau = frameMinTau;
                analysisState = AnalysisState::scan;
                continue;
            }

            // First reliable local YIN minimum. Slice the scan so a failed
            // frame cannot create a full-lag callback spike.
            while (budget > 0 && scanTau < frameMaxTau)
            {
                const int tau = scanTau++;
                --budget;
                if (passesYinThreshold(tau)
                    && cmnd[(size_t) tau] < cmnd[(size_t) (tau + 1)]
                    && cmnd[(size_t) tau] <= cmnd[(size_t) (tau - 1)])
                {
                    finishCandidateAnalysis(tau);
                    break;
                }
            }

            if (analysisState == AnalysisState::scan && scanTau >= frameMaxTau)
                finishUnvoicedAnalysis();
        }
    }

    void markUnvoiced()
    {
        lastConfidence = 0.0f;
        // This counter only distinguishes 0, 1, 2 and "three or more".  Keep
        // it saturated so even an always-open installation cannot overflow.
        unvoicedFrames = juce::jmin(3, unvoicedFrames + 1);
        if (unvoicedFrames >= 3)
        {
            lastFrequency = 0.0f;
            trackedFrequency = 0.0f;
            estimateSourcePosition = -1.0;
            pendingOctaveFrequency = 0.0f;
            pendingOctaveFrames = 0;
        }
    }

    bool isNearPendingOctave(float candidate) const
    {
        if (pendingOctaveFrequency <= 0.0f || !std::isfinite(pendingOctaveFrequency))
            return false;
        const float ratio = candidate / pendingOctaveFrequency;
        return ratio > 0.92f && ratio < 1.08f;
    }

    float suppressTransientOctaveJump(float candidate, float confidence)
    {
        const bool hasReliableHistory = lastFrequency > 0.0f
            && lastConfidence > 0.50f && unvoicedFrames == 0;
        if (!hasReliableHistory || confidence < 0.58f)
        {
            pendingOctaveFrames = 0;
            pendingOctaveFrequency = 0.0f;
            return candidate;
        }

        const float ratio = candidate / lastFrequency;
        const bool octaveUp = ratio > 1.78f && ratio < 2.25f;
        const bool octaveDown = ratio > 0.445f && ratio < 0.562f;
        if (!octaveUp && !octaveDown)
        {
            pendingOctaveFrames = 0;
            pendingOctaveFrequency = 0.0f;
            return candidate;
        }

        if (isNearPendingOctave(candidate))
            ++pendingOctaveFrames;
        else
        {
            pendingOctaveFrequency = candidate;
            pendingOctaveFrames = 1;
        }

        // A real octave leap is allowed after 30 ms of consistent, confident
        // evidence. Isolated harmonic errors instead stay on the established
        // fundamental and cannot make a harmony suddenly double in pitch.
        if (pendingOctaveFrames >= 3)
        {
            pendingOctaveFrames = 0;
            pendingOctaveFrequency = 0.0f;
            return candidate;
        }

        return octaveUp ? candidate * 0.5f : candidate * 2.0f;
    }

    std::vector<float> history, frame, diffFn, cmnd;
    int windowSize = 896, maxLag = 448, hopSize = 160;
    int writePos = 0, hopCounter = 0, validHistorySamples = 0;
    int decimationPhase = 0, decimationFactor = 1;
    int vocalRangeIndex = 0;
    float decimationSum = 0.0f, dcState = 0.0f;
    float antiAlias1 = 0.0f, antiAlias2 = 0.0f, antiAlias3 = 0.0f, antiAlias4 = 0.0f;
    float antiAliasCoeff = 0.3f, dcRemovalCoeff = 0.0015f;
    double inputRate = 44100.0, analysisSampleRate = 16000.0;

    float lastFrequency = 0.0f;
    float trackedFrequency = 0.0f;
    float lastConfidence = 0.0f;
    float expectedMinHz = 55.0f, expectedMaxHz = 1100.0f;
    float pendingOctaveFrequency = 0.0f;
    int pendingOctaveFrames = 0;
    int unvoicedFrames = 0;
    std::uint32_t estimateRevision = 0;

    AnalysisState analysisState = AnalysisState::idle;
    bool analysisQueued = false;
    int snapshotWritePos = 0, snapshotIndex = 0;
    float frameEnergy = 0.0f, frameMinHz = 55.0f, frameMaxHz = 1100.0f;
    int frameMinTau = 2, frameMaxTau = 4, frameUsable = 0;
    int differenceTau = 1, differenceIndex = 0;
    float differenceSum = 0.0f;
    int cmndTau = 1;
    float cmndRunningSum = 0.0f;
    int scanTau = 2;
    bool prepared = false;
    bool enhancedTracking = false, frameEnhancedTracking = false;
    std::uint64_t inputSampleCount = 0, snapshotNewestInputSample = 0;
    double estimateSourcePosition = -1.0, frontEndDelaySamples = 0.0;
};
