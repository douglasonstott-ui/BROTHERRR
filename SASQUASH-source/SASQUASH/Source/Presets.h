// Factory presets, in order from the softest to the most brutal. Tuned on raw recordings of real drummers, and levelled so switching between them compares sound, not volume.
// Values are what the knobs show (percent, dB, seconds, or the position of a stepped knob). Anything not listed rests at its default.
#pragma once
#include <vector>
#include <utility>
#include <string>

struct Preset { const char* folder; const char* name; std::vector<std::pair<std::string, float>> v; };

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p {
        { "", "Asleep In The Swamp (reset)", {} },
        { "", "1  Tame Beast", { { "mode", 0.0f }, { "s_thr", -20.0f }, { "s_ratio", 1.0f }, { "s_att", 6.0f }, { "s_rel", 6.0f }, { "s_hpf", 60.0f }, { "s_make", 1.5f }, { "drive", 2.0f }, { "output", -0.5f } } },
        { "", "2  Soft Footprints", { { "mode", 0.0f }, { "s_thr", -24.0f }, { "s_ratio", 0.0f }, { "s_att", 5.0f }, { "s_rel", 3.0f }, { "s_hpf", 90.0f }, { "s_make", 2.5f }, { "sizzle", 20.0f }, { "drive", 5.0f }, { "output", -1.0f } } },
        { "", "3  Canopy Shimmer", { { "mode", 2.0f }, { "p_punchy", 30.0f }, { "p_classic", 25.0f }, { "p_low", 15.0f }, { "p_high", 45.0f }, { "p_trans", 20.0f }, { "p_sat", 20.0f }, { "sizzle", 45.0f }, { "drive", 5.0f }, { "output", -2.5f } } },
        { "", "4  Mossy Glue", { { "mode", 0.0f }, { "s_thr", -22.0f }, { "s_ratio", 3.0f }, { "s_att", 6.0f }, { "s_rel", 6.0f }, { "s_hpf", 70.0f }, { "s_make", 3.0f }, { "thump", 12.0f }, { "sizzle", 12.0f }, { "drive", 8.0f }, { "output", -1.5f } } },
        { "", "5  Knuckle Walk", { { "mode", 1.0f }, { "a_thr", -24.0f }, { "a_ratio", 2.0f }, { "a_att", 6.0f }, { "a_rel", 0.15f }, { "a_knee", 1.0f }, { "a_thrust", 2.0f }, { "a_make", 3.0f }, { "thump", 20.0f }, { "sizzle", 20.0f }, { "drive", 7.0f }, { "output", -2.0f } } },
        { "", "6  Cabin Room", { { "mode", 2.0f }, { "p_punchy", 10.0f }, { "p_classic", 80.0f }, { "p_low", 20.0f }, { "p_high", 10.0f }, { "p_trans", -15.0f }, { "p_sat", 45.0f }, { "thump", 10.0f }, { "drive", 9.0f }, { "output", -1.0f } } },
        { "", "7  Snapping Turtle", { { "mode", 2.0f }, { "p_punchy", 60.0f }, { "p_classic", 15.0f }, { "p_low", 20.0f }, { "p_high", 40.0f }, { "p_trans", 60.0f }, { "p_sat", 15.0f }, { "thump", 10.0f }, { "sizzle", 20.0f }, { "drive", 6.0f }, { "output", -2.5f } } },
        { "", "8  Van Nuys, 1991", { { "mode", 0.0f }, { "s_thr", -23.0f }, { "s_ratio", 3.0f }, { "s_att", 5.0f }, { "s_rel", 1.0f }, { "s_hpf", 60.0f }, { "s_make", 3.5f }, { "thump", 18.0f }, { "sizzle", 20.0f }, { "drive", 15.0f }, { "output", -2.5f } } },
        { "", "9  Breakdown Bog", { { "mode", 2.0f }, { "p_punchy", 70.0f }, { "p_classic", 45.0f }, { "p_low", 50.0f }, { "p_high", 45.0f }, { "p_trans", 35.0f }, { "p_sat", 30.0f }, { "thump", 35.0f }, { "sizzle", 25.0f }, { "drive", 10.0f }, { "output", -2.5f } } },
        { "", "10  Mud Wrestler", { { "mode", 1.0f }, { "a_thr", -27.0f }, { "a_ratio", 4.0f }, { "a_att", 5.0f }, { "a_rel", 0.12f }, { "a_knee", 2.0f }, { "a_thrust", 2.0f }, { "a_type", 1.0f }, { "a_make", 6.0f }, { "thump", 50.0f }, { "sizzle", 35.0f }, { "drive", 14.0f }, { "output", 0.0f } } },
        { "", "11  Tree Snapper", { { "mode", 1.0f }, { "a_thr", -36.0f }, { "a_ratio", 6.0f }, { "a_att", 3.0f }, { "a_rel", 0.06f }, { "a_knee", 0.0f }, { "a_thrust", 1.0f }, { "a_make", 14.0f }, { "mix", 50.0f }, { "thump", 25.0f }, { "sizzle", 20.0f }, { "drive", 14.0f }, { "output", 0.0f } } },
        { "", "12  Rabid Backwoods", { { "mode", 2.0f }, { "p_punchy", 90.0f }, { "p_classic", 75.0f }, { "p_low", 65.0f }, { "p_high", 30.0f }, { "p_trans", 50.0f }, { "p_sat", 50.0f }, { "thump", 40.0f }, { "sizzle", 25.0f }, { "drive", 16.0f }, { "output", -2.0f } } },
        { "", "13  SquatchStomp", { { "mode", 2.0f }, { "p_punchy", 100.0f }, { "p_classic", 100.0f }, { "p_low", 90.0f }, { "p_high", 25.0f }, { "p_trans", 65.0f }, { "p_sat", 70.0f }, { "p_trim", 3.0f }, { "thump", 70.0f }, { "sizzle", 20.0f }, { "drive", 20.0f }, { "output", -4.0f } } },
    };
    return p;
}
