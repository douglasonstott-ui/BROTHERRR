// Factory presets. Values are what the knobs show: percent, or dB for input and output. Anything not listed rests at its default.
// mode: 0 Light, 1 Heavy. pmode: 0 Subtle, 1 Balanced, 2 Extreme, 3 Highs, 4 Mids. lions: 0 to 16.
#pragma once
#include <vector>
#include <utility>
#include <string>

struct Preset { const char* folder; const char* name; std::vector<std::pair<std::string, float>> v; };

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p {
        { "", "Sleeping Lion (reset)", {} },

        // one voice, straight down the middle, from tidy to rabid
        { "Mono", "Tame Cub",            { { "mode", 0 }, { "roar", 30 }, { "warmth", 8 }, { "clarity", 18 }, { "growl", -20 }, { "snarl", -25 }, { "air", 12 }, { "focus", 35 }, { "output", 0.5 } } },
        { "Mono", "House Cat",           { { "mode", 0 }, { "roar", 52 }, { "warmth", 22 }, { "clarity", 28 }, { "growl", -25 }, { "snarl", -35 }, { "body", 10 }, { "air", 35 }, { "focus", 40 } } },
        { "Mono", "Purr",                { { "mode", 0 }, { "roar", 72 }, { "warmth", 30 }, { "clarity", 25 }, { "growl", 25 }, { "snarl", -55 }, { "body", 35 }, { "air", 50 }, { "focus", 60 }, { "output", -2 } } },
        { "Mono", "On The Prowl",        { { "roar", 66 }, { "warmth", 32 }, { "clarity", 32 }, { "growl", -55 }, { "snarl", -40 }, { "body", 12 }, { "air", 32 }, { "focus", 50 }, { "output", -0.5 } } },
        { "Mono", "First Blood",         { { "roar", 62 }, { "warmth", 75 }, { "clarity", 25 }, { "growl", -20 }, { "snarl", -35 }, { "body", 15 }, { "air", 25 }, { "hunt", 12 }, { "focus", 45 }, { "output", -2 } } },
        { "Mono", "Alpha Male",          { { "roar", 82 }, { "warmth", 45 }, { "clarity", 40 }, { "growl", -25 }, { "snarl", -35 }, { "body", 18 }, { "air", 35 }, { "hunt", 25 }, { "focus", 60 }, { "output", -4.5 } } },
        { "Mono", "Cave Guttural",       { { "roar", 88 }, { "warmth", 65 }, { "clarity", 20 }, { "growl", -15 }, { "snarl", -20 }, { "body", 60 }, { "air", 25 }, { "hunt", 32 }, { "focus", 65 }, { "output", -6.5 } } },
        { "Mono", "Hyena Shriek",        { { "roar", 75 }, { "warmth", 20 }, { "clarity", 65 }, { "growl", -30 }, { "snarl", -60 }, { "body", 30 }, { "air", 5 }, { "hunt", 55 }, { "focus", 55 }, { "output", -1.5 } } },
        { "Mono", "Caged",               { { "roar", 92 }, { "warmth", 50 }, { "snarl", -45 }, { "body", -75 }, { "hunt", 100 }, { "focus", 70 }, { "output", -4.5 } } },
        { "Mono", "Rabid",               { { "roar", 100 }, { "warmth", 100 }, { "clarity", 20 }, { "growl", 45 }, { "snarl", -20 }, { "body", 35 }, { "air", 60 }, { "hunt", 60 }, { "focus", 60 }, { "mix", 88 }, { "output", -5 } } },

        // the pride joins in, from one tight double to an army
        { "Stereo", "Shadow",            { { "mode", 0 }, { "roar", 55 }, { "warmth", 20 }, { "clarity", 25 }, { "growl", -35 }, { "snarl", -35 }, { "air", 25 }, { "focus", 40 }, { "pride", 1 }, { "pmode", 0 }, { "width", 20 }, { "lions", 2 }, { "loose", 25 }, { "blend", 60 }, { "output", 0.5 } } },
        { "Stereo", "Golden Hour",       { { "roar", 58 }, { "warmth", 25 }, { "clarity", 35 }, { "growl", -35 }, { "snarl", -50 }, { "air", 55 }, { "focus", 45 }, { "pride", 1 }, { "pmode", 3 }, { "width", 50 }, { "lions", 4 }, { "loose", 40 }, { "blend", 50 } } },
        { "Stereo", "Echo Canyon",       { { "roar", 55 }, { "warmth", 30 }, { "clarity", 25 }, { "growl", -20 }, { "snarl", -40 }, { "body", -10 }, { "air", 35 }, { "focus", 55 }, { "pride", 1 }, { "pmode", 2 }, { "width", 95 }, { "tone", 35 }, { "lions", 0 }, { "output", -1.5 } } },
        { "Stereo", "Eyes In The Grass", { { "mode", 0 }, { "roar", 80 }, { "warmth", 15 }, { "clarity", 30 }, { "growl", 40 }, { "snarl", -60 }, { "body", -15 }, { "air", 65 }, { "focus", 60 }, { "pride", 1 }, { "pmode", 3 }, { "width", 40 }, { "lions", 6 }, { "loose", 85 }, { "blend", 85 }, { "scatter", 70 }, { "output", -1 } } },
        { "Stereo", "Savanna Choir",     { { "mode", 0 }, { "roar", 62 }, { "warmth", 25 }, { "clarity", 35 }, { "growl", -50 }, { "snarl", -60 }, { "body", 15 }, { "air", 50 }, { "focus", 55 }, { "pride", 1 }, { "pmode", 1 }, { "width", 35 }, { "lions", 12 }, { "loose", 60 }, { "blend", 100 }, { "scatter", 15 }, { "output", 0.5 } } },
        { "Stereo", "Radio Pack",        { { "roar", 85 }, { "warmth", 45 }, { "snarl", -40 }, { "body", -40 }, { "hunt", 95 }, { "focus", 65 }, { "pride", 1 }, { "pmode", 4 }, { "width", 70 }, { "lions", 2 }, { "loose", 45 }, { "blend", 70 }, { "output", -6 } } },
        { "Stereo", "Circling Prey",     { { "roar", 78 }, { "warmth", 40 }, { "clarity", 30 }, { "growl", 15 }, { "snarl", -40 }, { "body", 10 }, { "air", 35 }, { "hunt", 35 }, { "focus", 60 }, { "pride", 1 }, { "pmode", 0 }, { "width", 15 }, { "lions", 4 }, { "loose", 75 }, { "blend", 100 }, { "scatter", 100 }, { "output", -3.5 } } },
        { "Stereo", "Stampede",          { { "roar", 80 }, { "warmth", 45 }, { "clarity", 35 }, { "growl", -40 }, { "snarl", -45 }, { "body", 15 }, { "air", 30 }, { "hunt", 22 }, { "focus", 60 }, { "pride", 1 }, { "pmode", 1 }, { "width", 45 }, { "lions", 8 }, { "loose", 70 }, { "blend", 90 }, { "output", -4.5 } } },
        { "Stereo", "Fever Dream",       { { "roar", 90 }, { "warmth", 80 }, { "clarity", 40 }, { "growl", 60 }, { "snarl", -30 }, { "body", -20 }, { "air", 60 }, { "hunt", 50 }, { "focus", 45 }, { "pride", 1 }, { "pmode", 2 }, { "width", 80 }, { "lions", 10 }, { "loose", 100 }, { "blend", 100 }, { "scatter", 55 }, { "output", -6.5 } } },
        { "Stereo", "Army of Scar",      { { "roar", 100 }, { "warmth", 100 }, { "clarity", 10 }, { "growl", -15 }, { "snarl", 35 }, { "body", 100 }, { "air", 100 }, { "hunt", 36 }, { "focus", 70 }, { "pride", 1 }, { "pmode", 3 }, { "width", 90 }, { "lions", 16 }, { "loose", 75 }, { "blend", 100 }, { "scatter", 25 }, { "output", -11.5 } } },
    };
    return p;
}
