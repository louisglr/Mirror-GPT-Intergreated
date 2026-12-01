#include <atomic>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>

#include "HumanizeWalker.h"

namespace
{
std::atomic<bool> countAllocations { false };
std::atomic<unsigned> allocations { 0 };
int failures = 0;
double maximumPitchError = 0.0, maximumAmplitudeError = 0.0;
double maximumCoefficientError = 0.0;

void check(bool condition, const char* message)
{
    if (!condition)
    {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

// Original controller as an independent sound/trajectory reference. It uses
// JUCE's actual Random in the native target, with the same seed and call order
// as the production walker. Only the coefficient evaluation is being changed.
class OriginalHumanize
{
public:
    void prepare(double rate, int seed)
    {
        sampleRate = std::isfinite(rate) && rate > 1.0 ? rate : 44100.0;
        random = juce::Random(seed);
        reset();
        lastAmount = -1.0f;
        smoothing = 0.0f;
    }

    void reset()
    {
        pitchValue = pitchTarget = amplitudeValue = amplitudeTarget = 0.0f;
        pitchCounter = amplitudeCounter = 0;
    }

    HumanizeWalker::Values tick(float inputAmount)
    {
        const float amount = std::isfinite(inputAmount)
            ? juce::jlimit(0.0f, 1.0f, inputAmount) : 0.0f;
        if (std::abs(amount - lastAmount) > 1.0e-6f)
        {
            const float ms = juce::jmap(amount, 0.0f, 1.0f, 500.0f, 120.0f);
            smoothing = 1.0f - std::exp(-1.0f / (float) (sampleRate * ms * 0.001));
            lastAmount = amount;
        }
        return { step(pitchValue, pitchTarget, pitchCounter, 15.0f) * amount,
                 step(amplitudeValue, amplitudeTarget, amplitudeCounter, 0.15f) * amount };
    }

private:
    float step(float& value, float& target, int& counter, float range)
    {
        if (--counter <= 0)
        {
            target = (random.nextFloat() * 2.0f - 1.0f) * range;
            const float ms = juce::jmap(random.nextFloat(), 300.0f, 900.0f);
            counter = juce::jmax(1, (int) (ms * 0.001 * sampleRate));
        }
        value += (target - value) * smoothing;
        if (!std::isfinite(value) || !std::isfinite(target))
            value = target = 0.0f;
        return value;
    }

    juce::Random random;
    double sampleRate = 44100.0;
    float pitchValue = 0.0f, pitchTarget = 0.0f;
    float amplitudeValue = 0.0f, amplitudeTarget = 0.0f;
    int pitchCounter = 0, amplitudeCounter = 0;
    float smoothing = 0.0f, lastAmount = -1.0f;
};

void compare(const HumanizeWalker::Values& actual, const HumanizeWalker::Values& reference)
{
    maximumPitchError = std::max(maximumPitchError,
        (double) std::abs(actual.pitchCents - reference.pitchCents));
    maximumAmplitudeError = std::max(maximumAmplitudeError,
        (double) std::abs(actual.ampMod - reference.ampMod));
    check(std::isfinite(actual.pitchCents) && std::abs(actual.pitchCents) <= 15.0001f,
        "Humanize emitted an invalid/out-of-range pitch value");
    check(std::isfinite(actual.ampMod) && std::abs(actual.ampMod) <= 0.15001f,
        "Humanize emitted an invalid/out-of-range amplitude value");
}

void coefficientTests(double sampleRate)
{
    HumanizeWalker walker;
    constexpr int seed = 937;
    walker.prepare(sampleRate, seed);
    juce::Random expectedRandom(seed);
    // Reset only the recursive values, preserving the shared random sequence.
    // The first sample exposes the controller coefficient without granting the
    // test access to private production members or duplicating table lookup.
    for (int i = 1; i <= 50000; ++i)
    {
        const float amount = (float) i / 50000.0f;
        walker.reset();
        const auto actual = walker.tick(amount);
        const float target = (expectedRandom.nextFloat() * 2.0f - 1.0f) * 15.0f;
        (void) expectedRandom.nextFloat();
        (void) expectedRandom.nextFloat();
        (void) expectedRandom.nextFloat();
        if (std::abs(target * amount) > 0.001f)
        {
            const double inferred = (double) actual.pitchCents / (double) (target * amount);
            const float responseMs = juce::jmap(amount, 0.0f, 1.0f, 500.0f, 120.0f);
            const float original = 1.0f - std::exp(
                -1.0f / (float) (sampleRate * responseMs * 0.001));
            maximumCoefficientError = std::max(maximumCoefficientError,
                std::abs(inferred - (double) original));
        }
    }
}

void trajectoryTests(double sampleRate)
{
    HumanizeWalker walker;
    OriginalHumanize reference;
    for (float amount : { 0.0f, 0.1f, 0.3f, 0.733333f, 1.0f })
    {
        walker.prepare(sampleRate, 137);
        reference.prepare(sampleRate, 137);
        for (int n = 0; n < (int) (sampleRate * 4.0); ++n)
            compare(walker.tick(amount), reference.tick(amount));
    }

    for (int pattern = 0; pattern < 3; ++pattern)
    {
        walker.prepare(sampleRate, 1137);
        reference.prepare(sampleRate, 1137);
        for (int n = 0; n < (int) (sampleRate * 4.0); ++n)
        {
            const double seconds = n / sampleRate;
            float amount;
            if (pattern == 0)
                amount = (float) (0.5 + 0.5 * std::sin(seconds * 19.0));
            else if (pattern == 1)
                amount = (float) (0.35 + 0.35 * std::exp(-std::fmod(seconds, 0.5) / 0.040));
            else
                amount = n % 2 == 0 ? 0.133333f : 0.866667f;

            // Existing reset semantics preserve the RNG stream rather than
            // reseeding every transport/voice reset. Verify that explicitly.
            if (n == (int) (sampleRate * 2.0))
            {
                walker.reset();
                reference.reset();
            }
            compare(walker.tick(amount), reference.tick(amount));
        }
    }
}

void boundaryAndDeterminismTests()
{
    HumanizeWalker first, same, other;
    first.prepare(48000.0, 1000);
    same.prepare(48000.0, 1000);
    other.prepare(48000.0, 1137);
    bool differentSeed = false;
    for (int n = 0; n < 48000; ++n)
    {
        const float amount = (float) (n % 1001) / 1000.0f;
        const auto a = first.tick(amount), b = same.tick(amount), c = other.tick(amount);
        check(a.pitchCents == b.pitchCents && a.ampMod == b.ampMod,
            "same Humanize seed/settings were not deterministic");
        differentSeed = differentSeed || a.pitchCents != c.pitchCents || a.ampMod != c.ampMod;
    }
    check(differentSeed, "independent Humanize voices lost their seed differences");

    first.prepare(48000.0, 1000);
    same.prepare(48000.0, 1000);
    for (float amount : { -1.0f, 2.0f, std::numeric_limits<float>::quiet_NaN(),
                         std::numeric_limits<float>::infinity(), 0.3f })
    {
        const float bounded = std::isfinite(amount) ? juce::jlimit(0.0f, 1.0f, amount) : 0.0f;
        const auto a = first.tick(amount), b = same.tick(bounded);
        check(a.pitchCents == b.pitchCents && a.ampMod == b.ampMod,
            "Humanize did not contain malformed amount automation");
    }

    first.prepare(std::numeric_limits<double>::quiet_NaN(), 1000);
    same.prepare(44100.0, 1000);
    for (int n = 0; n < 1024; ++n)
    {
        const auto a = first.tick(0.3f), b = same.tick(0.3f);
        check(a.pitchCents == b.pitchCents && a.ampMod == b.ampMod,
            "Humanize invalid sample-rate fallback changed");
    }
}

void allocationTest()
{
    HumanizeWalker walker;
    walker.prepare(96000.0, 137);
    bool finite = true;
    allocations.store(0);
    countAllocations.store(true);
    for (int n = 0; n < 96000; ++n)
    {
        const auto values = walker.tick((float) (n % 7919) / 7918.0f);
        finite = finite && std::isfinite(values.pitchCents) && std::isfinite(values.ampMod);
    }
    countAllocations.store(false);
    check(finite, "continuously automated Humanize emitted a non-finite value");
    check(allocations.load() == 0, "Humanize automation allocated heap memory");
}
}

void* operator new(std::size_t size)
{
    if (countAllocations.load(std::memory_order_relaxed))
        allocations.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(size == 0 ? 1 : size))
        return p;
#if defined(__cpp_exceptions)
    throw std::bad_alloc();
#else
    std::abort();
#endif
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
#if defined(__cpp_sized_deallocation)
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
#endif

int main()
{
    for (double rate : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        coefficientTests(rate);
        trajectoryTests(rate);
    }
    boundaryAndDeterminismTests();
    allocationTest();
    check(maximumCoefficientError < 6.5e-8,
        "Humanize coefficient lookup exceeded one original float-exp quantisation step");
    check(maximumPitchError < 0.05,
        "Humanize pitch trajectory drifted by more than 0.05 cents");
    check(maximumAmplitudeError < 0.0005,
        "Humanize amplitude trajectory drifted by more than 0.0005 gain");
    std::cout << "Humanize max coefficient error=" << maximumCoefficientError
        << ", pitch error=" << maximumPitchError << " cents, amp error="
        << maximumAmplitudeError << '\n';
    if (failures != 0)
    {
        std::cerr << failures << " MIRROR Humanize test(s) failed.\n";
        return 1;
    }
    std::cout << "MIRROR Humanize tests passed.\n";
    return 0;
}
