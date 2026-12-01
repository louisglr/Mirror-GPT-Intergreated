#include "AutoHarmonyVoice.h"
#include <array>
#include <cmath>
#include <iostream>
#include <vector>

namespace
{
constexpr double tau = 6.283185307179586476925286766559;
int failures = 0;
void check(bool value, const char* message)
{
    if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
double measuredFrequency(const std::vector<float>& audio, double rate, int first, int last)
{
    double start = 0.0, end = 0.0;
    int count = 0;
    for (int n = std::max(1, first); n < std::min(last, (int) audio.size()); ++n)
    {
        const float a = audio[(size_t) n - 1], b = audio[(size_t) n];
        if (a <= 0.0f && b > 0.0f)
        {
            end = (double) n - 1.0 - (double) a / (double) (b - a);
            if (count++ == 0) start = end;
        }
    }
    return count >= 3 ? (count - 1) * rate / (end - start) : 0.0;
}
void retarget(double rate, float source, float firstTarget, float nextTarget)
{
    VoiceBuffer buffer;
    buffer.prepare(rate, 1.0f);
    buffer.setEnhancedResampling(true);
    PhaseLockedPsolaGrainVoice primary;
    primary.prepare(rate, 0.2f);
    AutoHarmonyVoice transition;
    transition.prepare(rate, 0.2f);
    const int change = (int) std::lround(rate * 0.5);
    const int total = change + (int) std::lround(rate * 0.13);
    std::vector<float> output((size_t) total);
    double phase = 0.0;
    bool finite = true;
    for (int n = 0; n < total; ++n)
    {
        buffer.write(0.16f * (float) std::sin(phase));
        phase = std::fmod(phase + tau * source / rate, tau);
        output[(size_t) n] = transition.process(primary, buffer,
            n < change ? firstTarget : nextTarget, source, source, 1.0f, 1.0f);
        finite = finite && std::isfinite(output[(size_t) n]) && std::abs(output[(size_t) n]) < 0.25f;
        if (n == change + transition.getFadeSamples() - 1)
            check(!transition.isTransitioning(), "MIDI note transition did not finish in its fixed 8ms budget");
    }
    const double measured = measuredFrequency(output, rate,
        change + (int) std::lround(rate * 0.030), change + (int) std::lround(rate * 0.110));
    const double error = measured > 0.0 ? std::abs(1200.0 * std::log2(measured / nextTarget)) : 9999.0;
    std::cout << "MIDI core " << rate << " Hz: " << firstTarget << " -> " << nextTarget
              << " Hz, settled error " << error << " ct\n";
    check(finite, "MIDI retarget generated invalid or excessive samples");
    check(error < 18.0, "MIDI retarget still travels between pitches after its bounded crossfade");
}
void rapidTargets(double rate)
{
    VoiceBuffer buffer;
    buffer.prepare(rate, 1.0f);
    PhaseLockedPsolaGrainVoice primary;
    primary.prepare(rate);
    AutoHarmonyVoice transition;
    transition.prepare(rate, 0.0f);
    const int start = (int) std::lround(rate * 0.2);
    const int total = start + (int) std::lround(rate * 0.05);
    double phase = 0.0;
    for (int n = 0; n < total; ++n)
    {
        buffer.write(0.12f * (float) std::sin(phase));
        phase = std::fmod(phase + tau * 220.0 / rate, tau);
        const float target = n < start ? 220.0f
            : (n < start + (int) (rate * 0.002) ? 330.0f : 440.0f);
        const float sample = transition.process(primary, buffer, target, 220.0f, 220.0f, 1.0f, 1.0f);
        check(std::isfinite(sample) && std::abs(sample) < 0.2f, "rapid MIDI note retarget emitted a spike");
    }
    check(!transition.isTransitioning() && transition.getTargetFrequency() == 440.0f,
          "rapid MIDI retarget retained an obsolete target or growing queue");
}
}
int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        retarget(rate, 220.0f, 220.0f, 440.0f);
        retarget(rate, 220.0f, 440.0f, 220.0f);
        retarget(rate, 220.0f, 261.625565f, 329.627557f);
        rapidTargets(rate);
    }
    std::cout << (failures ? "MIDI transition core tests FAILED\n" : "MIDI transition core tests passed\n");
    return failures ? 1 : 0;
}
