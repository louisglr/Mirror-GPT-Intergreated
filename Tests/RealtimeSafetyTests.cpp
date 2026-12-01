#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <new>

#include "AutoHarmonyVoice.h"
#include "EnsembleEffects.h"
#include "FormantTilt.h"
#include "HumanizeWalker.h"
#include "VoiceFilter.h"
#include "WarmSaturator.h"

namespace
{
std::atomic<bool> countAllocations { false };
std::atomic<unsigned long long> allocations { 0 };
constexpr double twoPi = 6.2831853071795864769;
constexpr double rate = 48000.0;

void recordAllocation() noexcept
{
    if (countAllocations.load(std::memory_order_relaxed))
        allocations.fetch_add(1, std::memory_order_relaxed);
}

void* allocate(std::size_t size)
{
    recordAllocation();
    if (void* p = std::malloc(size == 0 ? 1 : size))
        return p;
#if defined(__cpp_exceptions)
    throw std::bad_alloc();
#else
    std::abort();
#endif
}

#if defined(__cpp_aligned_new)
void* allocateAligned(std::size_t size, std::size_t alignment)
{
    recordAllocation();
    void* pointer = nullptr;
    if (::posix_memalign(&pointer, std::max(alignment, sizeof(void*)), size == 0 ? 1 : size) == 0)
        return pointer;
#if defined(__cpp_exceptions)
    throw std::bad_alloc();
#else
    std::abort();
#endif
}
#endif

// Actual production DSP classes, combined without a DAW/JUCE processor wrapper.
// This is an allocation/state-containment test, not a native callback timing
// benchmark, listening verdict, host validator or full-processor equivalence test.
class CompositeChain
{
public:
    void prepare()
    {
        history.prepare(rate, 1.0f);
        sourceController.prepare(rate);
        for (size_t voice = 0; voice < primary.size(); ++voice)
        {
            const float stagger = (float) (voice + 1) / 5.0f;
            primary[voice].prepare(rate, stagger);
            transition[voice].prepare(rate, stagger);
            humanize[voice].prepare(rate, 1000 + (int) voice * 137);
            delay[voice].prepare(rate);
            filter[voice].prepare(rate);
            saturation[voice].prepare(rate);
            formant[voice].prepare(rate);
            const float pan = ((float) voice - 1.5f) * 0.48f;
            const float angle = (pan * 0.5f + 0.5f) * (float) (twoPi * 0.25);
            panLeft[voice] = std::cos(angle);
            panRight[voice] = std::sin(angle);
        }
        spaceLeft1.prepare((int) (rate * 0.009), 0.55f);
        spaceLeft2.prepare((int) (rate * 0.015), 0.45f);
        spaceRight1.prepare((int) (rate * 0.011), 0.55f);
        spaceRight2.prepare((int) (rate * 0.017), 0.45f);
        busLeft.prepare(rate);
        busRight.prepare(rate);
        reset();
    }

    void reset() noexcept
    {
        history.reset();
        sourceController.reset();
        sourceController.setTarget(220.0f);
        for (size_t voice = 0; voice < primary.size(); ++voice)
        {
            primary[voice].reset();
            transition[voice].reset();
            humanize[voice].reset();
            delay[voice].reset();
            filter[voice].reset();
            saturation[voice].reset();
            formant[voice].reset();
        }
        spaceLeft1.reset();
        spaceLeft2.reset();
        spaceRight1.reset();
        spaceRight2.reset();
        busLeft.reset();
        busRight.reset();
    }

    std::array<float, 2> process(float input, int sample, float amount) noexcept
    {
        // Alternate the actual interpolation paths while readers and note
        // crossfades are active. Fixed safety margins must hold in either path.
        const bool enhanced = (sample / 20640) % 2 == 0;
        history.setEnhancedResampling(enhanced);
        history.write(input); // Includes a deliberately injected invalid sample.
        const float sourceHz = sourceController.getNextValue();
        const int retargetPeriod = sample % 48000 < 4800 ? 144 : 1920;
        const int noteStep = sample / retargetPeriod;
        static constexpr float targets[] = {
            110.0f, 164.813778f, 220.0f, 277.182631f, 329.627557f,
            440.0f, 554.365262f, 659.255114f, 880.0f
        };
        static constexpr float delaysMs[] = { 0.0f, 0.1f, 7.3f, 20.0f, 32.7f, 45.0f };
        static constexpr float levels[] = { 0.60f, 0.44f, 0.39f, 0.30f };

        float left = 0.0f, right = 0.0f;
        for (size_t voice = 0; voice < primary.size(); ++voice)
        {
            const auto variation = humanize[voice].tick(amount);
            const float modulation = 1.0f + variation.pitchCents * 0.0005777895f;
            const float target = targets[(noteStep + (int) voice * 2) % 9];
            float generated = transition[voice].process(primary[voice], history,
                target, sourceHz, sourceHz, modulation, enhanced ? 1.0f : 0.0f);
            generated = formant[voice].process(generated,
                (amount - 0.5f) * 0.5f - (float) voice * 0.04f);
            generated = saturation[voice].process(generated, 0.05f + amount * 0.6f);
            if ((sample & 127) == 0)
                filter[voice].setCutoffs(45.0f + (float) voice * 22.0f + amount * 100.0f,
                    6000.0f + amount * 7000.0f);
            generated = filter[voice].process(generated);
            const float requestedDelay = delaysMs[(sample / 113 + (int) voice) % 6];
            generated = delay[voice].process(generated, requestedDelay);
            generated *= levels[voice] * (1.0f + variation.ampMod);
            left += generated * panLeft[voice];
            right += generated * panRight[voice];
        }

        left *= 0.65f;
        right *= 0.65f;
        const float shared = 0.5f * (left + right);
        const float spaceLeft = spaceLeft2.process(spaceLeft1.process(shared));
        const float spaceRight = spaceRight2.process(spaceRight1.process(shared));
        left += (spaceLeft - left) * 0.25f;
        right += (spaceRight - right) * 0.25f;
        const float lead = history.readInterpolated((double) history.getWriteHead()
            - primary[0].getLatencySamples() - 1.0);
        left = busLeft.process(left + lead * 0.45f, 0.12f);
        right = busRight.process(right + lead * 0.45f, 0.12f);
        return { left, right };
    }

private:
    VoiceBuffer history;
    AutoSourcePitch sourceController;
    std::array<PhaseLockedPsolaGrainVoice, 4> primary;
    std::array<AutoHarmonyVoice, 4> transition;
    std::array<HumanizeWalker, 4> humanize;
    std::array<MirrorEnsemble::MicroDelayLine, 4> delay;
    std::array<VoiceFilter, 4> filter;
    std::array<WarmSaturator, 4> saturation;
    std::array<FormantTilt, 4> formant;
    std::array<float, 4> panLeft {}, panRight {};
    MirrorEnsemble::SimpleAllpass spaceLeft1, spaceLeft2, spaceRight1, spaceRight2;
    WarmSaturator busLeft, busRight;
};
}

void* operator new(std::size_t size) { return allocate(size); }
void* operator new[](std::size_t size) { return allocate(size); }
void operator delete(void* pointer) noexcept { std::free(pointer); }
void operator delete[](void* pointer) noexcept { std::free(pointer); }
#if defined(__cpp_sized_deallocation)
void operator delete(void* pointer, std::size_t) noexcept { std::free(pointer); }
void operator delete[](void* pointer, std::size_t) noexcept { std::free(pointer); }
#endif
#if defined(__cpp_aligned_new)
void* operator new(std::size_t size, std::align_val_t alignment)
{ return allocateAligned(size, (std::size_t) alignment); }
void* operator new[](std::size_t size, std::align_val_t alignment)
{ return allocateAligned(size, (std::size_t) alignment); }
void operator delete(void* pointer, std::align_val_t) noexcept { std::free(pointer); }
void operator delete[](void* pointer, std::align_val_t) noexcept { std::free(pointer); }
#if defined(__cpp_sized_deallocation)
void operator delete(void* pointer, std::size_t, std::align_val_t) noexcept { std::free(pointer); }
void operator delete[](void* pointer, std::size_t, std::align_val_t) noexcept { std::free(pointer); }
#endif
#endif

int main(int argc, char** argv)
{
    // A shorter explicit duration is useful for instrumented local runs.
    double seconds = argc > 1 ? std::strtod(argv[1], nullptr) : 120.0;
    if (!std::isfinite(seconds) || seconds < 4.0 || seconds > 600.0)
    {
        std::cerr << "Duration must be between 4 and 600 seconds.\n";
        return 2;
    }
    const int samples = (int) std::lround(rate * seconds);
    const int tailSamples = (int) std::lround(rate * std::min(2.0, seconds * 0.20));
    const int resetPeriod = (int) std::lround(rate * std::min(7.0, seconds * 0.25));
    auto chain = std::make_unique<CompositeChain>();
    chain->prepare();
    bool finite = true;
    double energy = 0.0, tailEnergy = 0.0;
    double peak = 0.0;
    double phase = 0.0, automationPhase = 0.0;
    int resets = 0;

    allocations.store(0);
    countAllocations.store(true);
    for (int n = 0; n < samples; ++n)
    {
        if (n > 0 && n % resetPeriod == 0)
        {
            chain->reset();
            ++resets;
        }
        phase += twoPi * 220.0 / rate;
        if (phase >= twoPi) phase -= twoPi;
        automationPhase += twoPi * 0.8 / rate;
        if (automationPhase >= twoPi) automationPhase -= twoPi;
        float input = n < samples - tailSamples
            ? (float) (0.15 * (std::sin(phase) + 0.25 * std::sin(phase * 2.0)
                + 0.10 * std::sin(phase * 3.0))) : 0.0f;
        if (n == samples / 3)
            input = std::numeric_limits<float>::quiet_NaN();
        const float amount = (float) (0.5 + 0.5 * std::sin(automationPhase));
        const auto output = chain->process(input, n, amount);
        for (float channel : output)
        {
            finite = finite && std::isfinite(channel);
            peak = std::max(peak, (double) std::abs(channel));
            energy += (double) channel * channel;
            if (n >= samples - (int) (rate * 0.1))
                tailEnergy += (double) channel * channel;
        }
    }
    countAllocations.store(false);

    const auto heapCalls = allocations.load();
    const double meanEnergy = energy / (2.0 * samples);
    std::cout << "Composite DSP synthetic duration=" << seconds << "s, resets=" << resets
        << ", heap calls=" << heapCalls << ", peak=" << peak
        << ", mean energy=" << meanEnergy << ", final tail energy=" << tailEnergy << '\n';
    if (!finite || heapCalls != 0 || peak >= 1.0 || meanEnergy < 1.0e-5
        || meanEnergy >= 0.25 || tailEnergy >= 1.0e-8 || resets < 3)
    {
        std::cerr << "FAIL: composite DSP allocation/state-containment regression.\n";
        return 1;
    }
    std::cout << "MIRROR composite realtime-safety tests passed.\n";
    return 0;
}
