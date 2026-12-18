#pragma once

// The Keys group also recalls a MIDI performance setup. Interval values
// correspond to the existing host choices in MusicalIntervals.h.
namespace MirrorPresets
{
enum Interval : int
{
    unison = 0, secondUp = 1, thirdUp = 3, thirdDown = 4,
    fourthUp = 5, fourthDown = 6, fifthUp = 7, fifthDown = 8,
    sixthUp = 9, sixthDown = 10, octaveUp = 13,
    octaveDown = 14, ninthUp = 15, tenthUp = 17
};

enum Style : int { tight = 0, natural = 1, wide = 2, choir = 3 };

struct Voice
{
    bool enabled;
    Interval interval;
    float level, pan, formant, cents, tone, saturation, delayMs, vibrato, rate;
};

struct Preset
{
    const char* heading; // Start a menu section when present.
    const char* name;
    const char* description;
    Style style;
    float humanize, character, spread, ambience, dry, saturation;
    Voice voices[4];
    // Negative preserves the current performance setup. Zero is a valid sensitivity.
    float midiVelocity = -1.0f;
    constexpr bool isKeys() const noexcept { return midiVelocity >= 0.0f; }
};

// Each row also configures the muted slots for recall and later layering.
// Keep the low anchor near centre. Use outer voices for width and motion.
inline constexpr Preset bank[] {
    { "Signature", "Cold Water", "Open, grainy chords around a clear lead. Try playing four notes via MIDI.",
      natural, 0.18f, 0.20f, 0.72f, 0.13f, 0.54f, 0.04f, {
        { true, octaveDown, 0.39f,  0.01f,  0.11f, -0.5f, 0.33f, 0.14f, 0.0f, 0.01f, 0.29f },
        { true, fourthDown, 0.54f, -0.43f, -0.05f, -2.0f, 0.20f, 0.10f, 2.3f, 0.04f, 0.34f },
        { true, thirdUp,    0.55f,  0.49f, -0.13f,  2.0f, 0.18f, 0.07f, 0.7f, 0.03f, 0.47f },
        { true, ninthUp,    0.21f, -0.54f, -0.24f,  3.5f, 0.48f, 0.03f, 7.8f, 0.07f, 0.38f }
    } },
    { nullptr, "Paper Voices", "Four tightly voiced parts with very little room. Try a bare vocal.",
      tight, 0.01f, 0.03f, 0.63f, 0.02f, 0.485f, 0.01f, {
        { true, fourthDown, 0.59f, -0.21f,  0.07f,  0.0f, 0.14f, 0.04f, 0.0f, 0.00f, 0.31f },
        { true, thirdDown,  0.44f,  0.43f, -0.04f, -0.5f, 0.18f, 0.02f, 0.8f, 0.00f, 0.42f },
        { true, unison,     0.57f,  0.00f,  0.04f,  0.0f, 0.04f, 0.01f, 0.0f, 0.00f, 0.46f },
        { true, thirdUp,    0.55f, -0.25f, -0.10f,  0.5f, 0.19f, 0.02f, 1.4f, 0.00f, 0.50f }
    } },
    { nullptr, "Velvet Wire", "Warm, focused octave layers with a tight attack. Try a rhythmic hook.",
      tight, 0.03f, 0.32f, 0.61f, 0.05f, 0.42f, 0.10f, {
        { true, octaveDown, 0.54f,  0.00f,  0.22f,  0.0f, 0.46f, 0.28f, 0.0f, 0.00f, 0.30f },
        { true, unison,     0.58f, -0.12f, -0.29f, -1.0f, 0.29f, 0.24f, 0.0f, 0.02f, 0.44f },
        { true, fifthUp,    0.32f,  0.51f,  0.10f,  1.5f, 0.28f, 0.13f, 3.4f, 0.04f, 0.52f },
        { true, octaveUp,   0.32f, -0.35f, -0.21f,  0.0f, 0.41f, 0.11f, 1.1f, 0.06f, 0.36f }
    } },

    { "Intimate", "Second Skin", "Two soft doubles leave the lyric in front. Try it on a quiet verse.",
      natural, 0.22f, 0.08f, 0.67f, 0.06f, 0.64f, 0.01f, {
        { true,  unison,     0.20f, -0.57f, -0.09f, -5.0f, 0.21f, 0.04f, 11.6f, 0.01f, 0.24f },
        { true,  unison,     0.19f,  0.59f,  0.06f,  6.5f, 0.29f, 0.03f, 18.9f, 0.03f, 0.43f },
        { false, thirdUp,    0.21f,  0.25f, -0.07f, -1.0f, 0.23f, 0.03f,  4.0f, 0.02f, 0.41f },
        { false, octaveUp,   0.11f, -0.25f, -0.13f,  2.0f, 0.41f, 0.03f,  8.0f, 0.02f, 0.36f }
    } },
    { nullptr, "Understory", "A low, soft reply under the melody. Try the last line of a verse.",
      natural, 0.27f, 0.19f, 0.42f, 0.16f, 0.62f, 0.03f, {
        { true,  octaveDown, 0.18f,  0.07f,  0.15f,  0.0f, 0.52f, 0.14f,  1.2f, 0.00f, 0.21f },
        { true,  thirdDown,  0.45f, -0.19f, -0.06f, -2.0f, 0.35f, 0.08f, 12.4f, 0.11f, 0.38f },
        { false, unison,     0.17f,  0.38f,  0.07f,  4.0f, 0.31f, 0.03f, 15.6f, 0.05f, 0.45f },
        { false, fifthUp,    0.14f, -0.34f, -0.11f,  1.0f, 0.46f, 0.04f,  9.0f, 0.04f, 0.41f }
    } },
    { nullptr, "Two Chairs", "One answering voice with a gentle late entrance. Try a duet in Manual.",
      natural, 0.29f, 0.14f, 0.51f, 0.11f, 0.58f, 0.02f, {
        { true,  thirdUp,    0.56f,  0.13f, -0.16f, -1.5f, 0.25f, 0.06f, 17.8f, 0.15f, 0.37f },
        { false, thirdDown,  0.35f, -0.26f,  0.05f,  1.0f, 0.29f, 0.05f,  5.2f, 0.09f, 0.42f },
        { false, fifthUp,    0.19f, -0.43f, -0.08f, -3.0f, 0.38f, 0.02f, 11.0f, 0.04f, 0.30f },
        { false, octaveUp,   0.12f,  0.39f, -0.15f,  4.0f, 0.50f, 0.03f, 14.0f, 0.03f, 0.49f }
    } },

    { "Hooks", "Gold Rush", "Bright upper voices spread to the sides. Try a rising chorus.",
      wide, 0.15f, 0.10f, 0.72f, 0.15f, 0.55f, 0.04f, {
        { true,  thirdUp,  0.49f, -0.37f, -0.10f, -3.5f, 0.13f, 0.05f,  3.1f, 0.03f, 0.35f },
        { true,  fifthUp,  0.43f,  0.44f, -0.14f,  2.0f, 0.21f, 0.06f,  8.0f, 0.04f, 0.49f },
        { true,  octaveUp, 0.24f, -0.06f, -0.22f,  0.0f, 0.38f, 0.02f,  0.0f, 0.01f, 0.51f },
        { false, ninthUp,  0.14f,  0.58f, -0.18f,  4.0f, 0.46f, 0.02f, 12.0f, 0.04f, 0.39f }
    } },
    { nullptr, "Sunday Linen", "A rounded four-part chord with a soft top. Let the last note ring.",
      natural, 0.26f, 0.22f, 0.62f, 0.22f, 0.55f, 0.05f, {
        { true, sixthDown,  0.38f,  0.06f,  0.08f, -1.0f, 0.30f, 0.13f,  2.5f, 0.04f, 0.35f },
        { true, fourthDown, 0.51f, -0.50f, -0.03f, -3.5f, 0.25f, 0.09f,  9.1f, 0.08f, 0.41f },
        { true, secondUp,   0.30f,  0.53f, -0.07f,  4.5f, 0.43f, 0.04f, 14.8f, 0.10f, 0.33f },
        { true, sixthUp,    0.38f,  0.29f, -0.14f,  1.5f, 0.35f, 0.04f,  5.2f, 0.06f, 0.51f }
    } },
    { nullptr, "Basement FM", "A dark octave and a short, gritty double. Try a low, percussive line.",
      tight, 0.02f, 0.42f, 0.30f, 0.00f, 0.47f, 0.12f, {
        { true,  octaveDown, 0.51f,  0.00f, -0.07f,  0.0f, 0.58f, 0.34f, 0.0f, 0.00f, 0.31f },
        { true,  unison,     0.33f,  0.05f, -0.34f, -2.5f, 0.51f, 0.31f, 4.9f, 0.00f, 0.33f },
        { false, fifthUp,    0.23f, -0.38f, -0.13f,  3.0f, 0.42f, 0.13f, 2.2f, 0.02f, 0.30f },
        { false, octaveUp,   0.15f,  0.36f, -0.21f, -3.0f, 0.51f, 0.12f, 4.0f, 0.02f, 0.51f }
    } },

    { "Wide & Cinematic", "Still Air", "A floating, unresolved chord. Leave space between phrases.",
      wide, 0.17f, 0.11f, 0.79f, 0.32f, 0.57f, 0.02f, {
        { true, octaveDown, 0.32f,  0.00f,  0.15f,  0.0f, 0.37f, 0.06f,  1.4f, 0.01f, 0.23f },
        { true, fourthUp,   0.46f, -0.49f, -0.14f, -4.5f, 0.28f, 0.02f, 11.7f, 0.06f, 0.39f },
        { true, fifthUp,    0.41f,  0.53f, -0.16f,  3.5f, 0.31f, 0.02f, 17.2f, 0.08f, 0.48f },
        { true, ninthUp,    0.23f, -0.20f, -0.19f,  6.0f, 0.51f, 0.01f, 22.5f, 0.13f, 0.31f }
    } },
    { nullptr, "North Brass", "Open intervals and fast attacks. Try Instruments on a single horn.",
      tight, 0.03f, 0.06f, 0.71f, 0.09f, 0.55f, 0.03f, {
        { true,  fifthDown, 0.37f, -0.31f,  0.10f,  0.0f, 0.14f, 0.09f, 0.0f, 0.00f, 0.20f },
        { true,  fifthUp,   0.52f,  0.35f, -0.07f,  1.0f, 0.08f, 0.06f, 1.1f, 0.00f, 0.34f },
        { true,  tenthUp,   0.22f, -0.33f, -0.16f, -2.0f, 0.28f, 0.03f, 3.2f, 0.00f, 0.45f },
        { false, octaveUp,  0.16f,  0.35f, -0.15f,  3.0f, 0.27f, 0.02f, 4.6f, 0.00f, 0.39f }
    } },
    { nullptr, "Afterimage", "A slow, wide shimmer above the lead. Try sustained vowels or an outro.",
      choir, 0.35f, 0.24f, 0.81f, 0.51f, 0.59f, 0.02f, {
        { true, unison,   0.35f, -0.47f, -0.18f, -8.0f, 0.48f, 0.04f, 16.7f, 0.12f, 0.23f },
        { true, fifthUp,  0.39f,  0.46f, -0.07f,  4.0f, 0.33f, 0.03f, 10.1f, 0.10f, 0.40f },
        { true, octaveUp, 0.42f, -0.40f, -0.25f, -3.5f, 0.36f, 0.03f, 24.7f, 0.14f, 0.29f },
        { true, tenthUp,  0.23f,  0.51f, -0.26f,  7.0f, 0.58f, 0.02f, 32.6f, 0.17f, 0.46f }
    } },

    { "MIDI Keys", "Cold Water Keys", "Play four MIDI notes for deep, open chords. Try moving just the bass.",
        natural, 0.18f, 0.2f, 0.72f, 0.16f, 0.44f, 0.04f, {
        { true, octaveDown, 0.49f, 0.01f, 0.11f, 0.0f, 0.33f, 0.14f, 0.0f, 0.01f, 0.29f },
        { true, fourthDown, 0.54f, -0.43f, -0.05f, -2.0f, 0.2f, 0.1f, 2.3f, 0.04f, 0.34f },
        { true, thirdUp,    0.55f, 0.49f, -0.13f, 2.0f, 0.18f, 0.07f, 0.7f, 0.03f, 0.47f },
        { true, ninthUp,    0.4f, -0.54f, -0.24f, 3.5f, 0.48f, 0.03f, 4.5f, 0.07f, 0.38f }
    }, 0.41f },
    { nullptr, "Paper Voices Keys", "Play close MIDI chords. Hold a vowel and move the inner voices.",
        tight, 0.01f, 0.03f, 0.63f, 0.025f, 0.19f, 0.01f, {
        { true, fourthDown, 0.59f, -0.21f, 0.07f, 0.0f, 0.14f, 0.04f, 0.0f, 0.0f, 0.31f },
        { true, thirdDown,  0.6f, 0.43f, -0.04f, 0.0f, 0.18f, 0.02f, 0.8f, 0.0f, 0.42f },
        { true, unison,     0.64f, 0.0f, 0.04f, 0.0f, 0.04f, 0.01f, 0.0f, 0.0f, 0.46f },
        { true, thirdUp,    0.55f, -0.25f, -0.1f, 0.0f, 0.19f, 0.02f, 0.8f, 0.0f, 0.5f }
    }, 0.18f },
    { nullptr, "Velvet Wire Keys", "Play short MIDI chords. Stronger strikes bring the octaves forward.",
        tight, 0.03f, 0.32f, 0.61f, 0.048f, 0.39f, 0.1f, {
        { true, octaveDown, 0.54f, 0.0f, 0.22f, 0.0f, 0.46f, 0.28f, 0.0f, 0.0f, 0.3f },
        { true, unison,     0.58f, -0.12f, -0.29f, -1.0f, 0.29f, 0.24f, 0.0f, 0.02f, 0.44f },
        { true, fifthUp,    0.5f, 0.51f, 0.1f, 1.5f, 0.28f, 0.13f, 1.1f, 0.04f, 0.52f },
        { true, octaveUp,   0.38f, -0.35f, -0.21f, 0.0f, 0.41f, 0.11f, 1.1f, 0.09f, 0.36f }
    }, 0.79f }
};
}
