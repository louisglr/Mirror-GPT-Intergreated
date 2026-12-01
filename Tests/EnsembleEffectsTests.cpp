#include <atomic>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <vector>

#include "EnsembleEffects.h"

namespace
{
std::atomic<bool> countAllocations { false };
std::atomic<unsigned> allocations { 0 };
int failures = 0;
constexpr double twoPi = 6.2831853071795864769;

void check(bool condition, const char* message)
{
    if (!condition)
    {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

float source(int n, double sampleRate)
{
    if (n < 0)
        return 0.0f;
    return (float) (0.17 * std::sin(twoPi * 220.0 * n / sampleRate)
        + 0.053 * std::sin(twoPi * 997.0 * n / sampleRate));
}

void allpassTests(double sampleRate)
{
    MirrorEnsemble::SimpleAllpass first, second;
    first.prepare((int) (sampleRate * 0.009), 0.55f);
    second.prepare((int) (sampleRate * 0.015), 0.45f);
    std::vector<float> impulse((size_t) std::ceil(sampleRate * 0.5));
    double energy = 0.0, sum = 0.0;
    for (int n = 0; n < (int) impulse.size(); ++n)
    {
        const float y = second.process(first.process(n == 0 ? 1.0f : 0.0f));
        impulse[(size_t) n] = y;
        energy += (double) y * y;
        sum += y;
    }
    check(std::abs(energy - 1.0) < 2.0e-6,
        "allpass cascade did not preserve impulse energy");
    check(std::abs(sum - 1.0) < 2.0e-6,
        "allpass cascade amplified DC instead of preserving unity");

    // Test the actual rendered impulse, not the intended transfer formula.
    // The former comb recurrence fails both this and the energy/DC checks.
    for (double hz : { 0.0, 20.0, 100.0, 220.0, 997.0, 2500.0,
                       8000.0, 15000.0, sampleRate * 0.499 })
    {
        if (hz >= sampleRate * 0.5)
            continue;
        std::complex<double> response { 0.0, 0.0 };
        const std::complex<double> step = std::polar(1.0, -twoPi * hz / sampleRate);
        std::complex<double> phase { 1.0, 0.0 };
        for (float sample : impulse)
        {
            response += (double) sample * phase;
            phase *= step;
        }
        check(std::abs(std::abs(response) - 1.0) < 2.0e-5,
            "rendered allpass magnitude is not flat");
    }

    first.reset();
    second.reset();
    bool silent = true;
    for (int n = 0; n < (int) impulse.size(); ++n)
        silent = silent && second.process(first.process(0.0f)) == 0.0f;
    check(silent, "allpass reset replayed stale reflections");
}

void fixedDelayTests(double sampleRate)
{
    MirrorEnsemble::MicroDelayLine delay;
    for (int samples : { 0, 1, (int) (sampleRate * 0.020) })
    {
        delay.prepare(sampleRate);
        const float delayMs = (float) ((double) samples * 1000.0 / sampleRate);
        double error = 0.0;
        for (int n = 0; n < (int) (sampleRate * 0.13); ++n)
            error = std::max(error, (double) std::abs(
                delay.process(source(n, sampleRate), delayMs) - source(n - samples, sampleRate)));
        check(error < 2.0e-6, "fixed integer Micro Delay changed the delayed signal");
    }

    // A sub-sample tap must be causal and must not consult future circular
    // history. A cubic polynomial is reproduced by Lagrange interpolation.
    delay.prepare(sampleRate);
    const float halfSampleMs = (float) (500.0 / sampleRate);
    double polynomialError = 0.0;
    for (int n = 0; n < 128; ++n)
    {
        const auto polynomial = [] (double position)
        {
            const double t = position / 128.0;
            return 0.1 + 0.2 * t - 0.3 * t * t + 0.4 * t * t * t;
        };
        const float actual = delay.process((float) polynomial(n), halfSampleMs);
        if (n >= 3)
            polynomialError = std::max(polynomialError,
                std::abs((double) actual - polynomial(n - 0.5)));
    }
    check(polynomialError < 2.0e-7, "fractional Micro Delay did not reconstruct a causal cubic");

    delay.reset();
    bool silent = true;
    for (int n = 0; n < (int) (sampleRate * 0.13); ++n)
        silent = silent && delay.process(0.0f, 20.0f) == 0.0f;
    check(silent, "Micro Delay reset replayed stale history");
}

double estimateFrequency(const std::vector<float>& audio, double sampleRate,
                         int begin, int end)
{
    double first = -1.0, last = -1.0;
    int crossings = 0;
    for (int n = std::max(1, begin); n < end; ++n)
    {
        const float a = audio[(size_t) (n - 1)], b = audio[(size_t) n];
        if (a <= 0.0f && b > 0.0f)
        {
            const double at = n - 1.0 - (double) a / (double) (b - a);
            if (first < 0.0)
                first = at;
            last = at;
            ++crossings;
        }
    }
    return crossings >= 2 ? (crossings - 1) * sampleRate / (last - first) : 0.0;
}

void delayTransitionTests(double sampleRate)
{
    const int warmup = (int) std::ceil(sampleRate * 0.100);
    const int count = (int) std::ceil(sampleRate * 0.055);
    MirrorEnsemble::MicroDelayLine delay;
    std::vector<float> output((size_t) count), legacy((size_t) count);

    for (bool reverse : { false, true })
    {
        delay.prepare(sampleRate);
        const float fromMs = reverse ? 20.0f : 0.0f;
        const float toMs = reverse ? 0.0f : 20.0f;
        const auto tone = [=] (double n)
        {
            return 0.2 * std::sin(twoPi * 220.0 * n / sampleRate);
        };
        for (int n = 0; n < warmup; ++n)
            (void) delay.process((float) tone(n), fromMs);

        bool fixedTapBounds = true;
        double largestDifference = 0.0;
        float previous = (float) tone(warmup - 1 - fromMs * 0.001 * sampleRate);
        for (int n = 0; n < count; ++n)
        {
            const double time = warmup + n;
            const float actual = delay.process((float) tone(time), toMs);
            output[(size_t) n] = actual;
            const float oldTap = (float) tone(time - fromMs * 0.001 * sampleRate);
            const float newTap = (float) tone(time - toMs * 0.001 * sampleRate);
            fixedTapBounds = fixedTapBounds
                && actual >= std::min(oldTap, newTap) - 2.0e-5f
                && actual <= std::max(oldTap, newTap) + 2.0e-5f;
            largestDifference = std::max(largestDifference,
                (double) std::abs(actual - previous));
            previous = actual;

            // Analytic reference for the former 25ms moving-delay ramp.
            // This changes source read velocity for the whole 25ms ramp.
            const double ramp = std::min(1.0, (n + 1.0) / (sampleRate * 0.025));
            const double movingMs = fromMs + (toMs - fromMs) * ramp;
            legacy[(size_t) n] = (float) tone(time - movingMs * 0.001 * sampleRate);
        }
        check(fixedTapBounds, "delay transition read a moving/intermediate tap");
        check(largestDifference < 0.009,
            "fixed-tap delay crossfade introduced an excessive sample step");

        const int begin = (int) std::ceil(sampleRate * 0.014);
        const int end = (int) std::floor(sampleRate * 0.024);
        const double fixedHz = estimateFrequency(output, sampleRate, begin, end);
        const double movingHz = estimateFrequency(legacy, sampleRate, begin, end);
        check(std::abs(fixedHz - 220.0) < 0.2,
            "fixed-tap delay did not retain the source pitch after its short crossfade");
        check(movingHz == 0.0 || std::abs(movingHz - 220.0) > 80.0,
            "delay regression stimulus did not expose the former Doppler pitch sweep");
    }

    // Constant material must not grow during correlated-tap crossfades.
    delay.prepare(sampleRate);
    for (int n = 0; n < warmup; ++n)
        (void) delay.process(0.25f, 0.0f);
    float dcError = 0.0f;
    for (int n = 0; n < warmup; ++n)
    {
        const float target = (n % 3 == 0) ? 0.0f : (n % 3 == 1 ? 20.0f : 45.0f);
        dcError = std::max(dcError, std::abs(delay.process(0.25f, target) - 0.25f));
    }
    check(dcError < 2.0e-7f, "delay retriggering boosted correlated material");

    // One-sample target interruptions cannot create an ever-growing queue.
    // Once automation stops, the final tap must settle within two 12ms fades.
    delay.prepare(sampleRate);
    int n = 0;
    for (; n < warmup; ++n)
        (void) delay.process(source(n, sampleRate), n % 2 == 0 ? 45.0f : 5.0f);
    const int stop = n;
    const int latestDelaySamples = (int) std::lround(sampleRate * 0.017);
    const float latestDelayMs = (float) (latestDelaySamples * 1000.0 / sampleRate);
    double settledError = 0.0;
    for (; n < stop + warmup; ++n)
    {
        const float actual = delay.process(source(n, sampleRate), latestDelayMs);
        if (n >= stop + (int) std::ceil(sampleRate * 0.026))
            settledError = std::max(settledError, (double) std::abs(
                actual - source(n - latestDelaySamples, sampleRate)));
    }
    check(settledError < 2.0e-6, "delay target interruptions caused a stale/unbounded queue");

    // Invalid automation holds the established tap; malformed input cannot
    // contaminate future history indefinitely.
    double heldError = 0.0;
    for (int i = 0; i < 128; ++i, ++n)
        heldError = std::max(heldError, (double) std::abs(delay.process(source(n, sampleRate),
            std::numeric_limits<float>::quiet_NaN()) - source(n - latestDelaySamples, sampleRate)));
    check(heldError < 2.0e-6, "invalid delay automation changed the established tap");
    bool finite = std::isfinite(delay.process(std::numeric_limits<float>::quiet_NaN(), latestDelayMs));
    for (int i = 0; i < warmup; ++i)
        finite = finite && std::isfinite(delay.process(0.0f, latestDelayMs));
    check(finite, "invalid input poisoned the delay history");
}

void allocationTest()
{
    MirrorEnsemble::MicroDelayLine delay;
    MirrorEnsemble::SimpleAllpass diffuser;
    delay.prepare(48000.0);
    diffuser.prepare(432, 0.55f);
    bool finite = true;
    allocations.store(0);
    countAllocations.store(true);
    for (int n = 0; n < 48000; ++n)
    {
        const float target = n % 97 < 32 ? 0.0f : (n % 97 < 64 ? 20.0f : 45.0f);
        const float y = diffuser.process(delay.process(source(n, 48000.0), target));
        finite = finite && std::isfinite(y);
    }
    countAllocations.store(false);
    check(finite, "rapid ensemble processing emitted a non-finite sample");
    check(allocations.load() == 0, "ensemble processing allocated heap memory");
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
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        allpassTests(rate);
        fixedDelayTests(rate);
        delayTransitionTests(rate);
    }
    allocationTest();
    if (failures != 0)
    {
        std::cerr << failures << " MIRROR ensemble effect test(s) failed.\n";
        return 1;
    }
    std::cout << "MIRROR ensemble effect tests passed.\n";
    return 0;
}
