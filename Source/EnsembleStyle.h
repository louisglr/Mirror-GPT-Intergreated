#pragma once

#include <algorithm>
#include <cmath>

// Small, allocation-free musical mappings shared by the processor and tests.
// Classic is kept explicit so loading an existing song does not change its mix.
namespace EnsembleStyle
{
inline float unit(float value) noexcept
{
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
}

inline int index(int style) noexcept { return std::clamp(style, 0, 3); }

inline float humanize(float amount, int style) noexcept
{
    constexpr float factors[] = { 0.35f, 1.0f, 1.15f, 0.85f };
    return unit(unit(amount) * factors[index(style)] * 0.70f);
}

inline float shapedAmount(float amount, float factor) noexcept
{
    const float x = unit(amount);
    // Both endpoints remain reachable; current factors keep the derivative
    // strictly positive throughout the range. Unlike multiply-and-clip this
    // gives the final part of the knob useful travel in Wide and Choir.
    return x + (factor - 1.0f) * x * (1.0f - x);
}

inline float width(float amount, int style, float character, bool enhanced) noexcept
{
    constexpr float factors[] = { 0.55f, 1.0f, 1.25f, 1.45f };
    const float factor = factors[index(style)];
    if (!enhanced)
        return std::clamp(unit(amount) * 2.0f * factor + unit(character) * 0.1f,
                          0.0f, 2.0f);
    // Character adds a little separation without shifting the zero point or
    // flattening the top of Width. At full Width the per-voice pans still set
    // the available stereo placement; this does not add voices or delays.
    return 2.0f * shapedAmount(amount, factor + unit(character) * 0.1f);
}

inline float space(float amount, int style, bool enhanced) noexcept
{
    constexpr float factors[] = { 0.35f, 1.0f, 1.15f, 1.55f };
    const float factor = factors[index(style)];
    return enhanced ? shapedAmount(amount, factor) : unit(unit(amount) * factor);
}
}
