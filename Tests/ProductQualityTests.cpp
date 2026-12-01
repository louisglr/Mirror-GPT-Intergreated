#include "EnsembleStyle.h"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>

namespace
{
int failures = 0;
void expect(bool pass, const char* message)
{
    if (!pass) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}

void controlTravel()
{
    for (int style = 0; style < 4; ++style)
        for (float character : { 0.0f, 0.5f, 1.0f })
        {
            expect(EnsembleStyle::width(0, style, character, true) == 0,
                   "Enhanced Width zero does not centre the harmonies");
            expect(EnsembleStyle::width(1, style, character, true) == 2,
                   "Enhanced Width cannot reach its full range");
            float previousWidth = -1, previousSpace = -1;
            for (int step = 0; step <= 1000; ++step)
            {
                const float amount = (float) step / 1000.0f;
                const float width = EnsembleStyle::width(amount, style, character, true);
                const float space = EnsembleStyle::space(amount, style, true);
                expect(width >= 0 && width <= 2 && width > previousWidth,
                       "Enhanced Width has a plateau, reversal or invalid range");
                expect(space >= 0 && space <= 1 && space > previousSpace,
                       "Enhanced Space has a plateau, reversal or invalid range");
                previousWidth = width; previousSpace = space;
            }
        }
    for (int step = 0; step <= 100; ++step)
    {
        const float amount = (float) step / 100.0f;
        expect(EnsembleStyle::width(amount, 1, 0, true) == amount * 2,
               "Natural Width lost its reference mapping");
        expect(EnsembleStyle::space(amount, 1, true) == amount,
               "Natural Space lost its reference mapping");
    }
    expect(EnsembleStyle::space(0.9f, 3, true) < EnsembleStyle::space(1, 3, true),
           "Choir Space has no useful final travel");
    expect(EnsembleStyle::width(0.9f, 3, 1, true) < EnsembleStyle::width(1, 3, 1, true),
           "Choir Width has no useful final travel");
}

void classicCompatibility()
{
    constexpr float widthFactors[] { 0.55f, 1, 1.25f, 1.45f };
    constexpr float spaceFactors[] { 0.35f, 1, 1.15f, 1.55f };
    for (int style = 0; style < 4; ++style)
        for (int step = 0; step <= 100; ++step)
        {
            const float amount = (float) step / 100.0f;
            for (float colour : { 0.0f, 0.23f, 1.0f })
                expect(EnsembleStyle::width(amount, style, colour, false)
                    == std::clamp(amount * 2 * widthFactors[style] + colour * 0.1f, 0.0f, 2.0f),
                    "Classic Width changed an existing song's macro mapping");
            expect(EnsembleStyle::space(amount, style, false)
                == std::clamp(amount * spaceFactors[style], 0.0f, 1.0f),
                "Classic Space changed an existing song's macro mapping");
        }
}

void defensiveInputs()
{
    for (float input : { -100.0f, 100.0f, std::numeric_limits<float>::quiet_NaN(),
                         std::numeric_limits<float>::infinity() })
        for (bool enhanced : { false, true })
            for (int style : { -20, 0, 3, 100 })
            {
                const float width = EnsembleStyle::width(input, style, input, enhanced);
                const float space = EnsembleStyle::space(input, style, enhanced);
                const float humanize = EnsembleStyle::humanize(input, style);
                expect(std::isfinite(width) && width >= 0 && width <= 2,
                       "invalid Width automation escaped the safe range");
                expect(std::isfinite(space) && space >= 0 && space <= 1,
                       "invalid Space automation escaped the safe range");
                expect(std::isfinite(humanize) && humanize >= 0 && humanize <= 1,
                       "invalid Humanize automation escaped the safe range");
            }
}
}

int main()
{
    controlTravel(); classicCompatibility(); defensiveInputs();
    std::cout << (failures ? "Product quality tests FAILED\n" : "Product quality tests passed\n");
    return failures ? 1 : 0;
}
