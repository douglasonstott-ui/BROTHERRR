#pragma once
#include "Net.h"
#include <juce_dsp/juce_dsp.h>
#include <atomic>
namespace tk {
// One-knob gate. It listens to the clean guitar, then closes in two places (before and after the amp), so hiss made by the
// amp's own gain goes away too. Hysteresis + hold + a release that follows the note's own decay = no chatter, no chopped tails.
class Gate {
public:
    void prepare (double sr) { fs = sr; hp.hp (sr, 75, 0.7); lp.lp (sr, 5200, 0.7); env = slow = 0; g = 0; open = false; hold = 0; preG = 1; }
    void setKnob (float k) { off = k < 0.01f; thr = threshold (k); }
    static float threshold (float k) { const float top = std::max (0.0f, k - .6f) / .4f; return -84.0f + 56.0f * k + 14.0f * top * top; } // the last part of the knob is for really loud interference
    static float knobFor (float d) { for (float k = .02f; k < 1; k += .005f) if (threshold (k) >= d) return k; return 1; } bool measuring = false; float noise = 0;
    // fills pre/post gain curves for this block from the clean input
    void detect (const float* key, float* pre, float* post, int n) {
        if (off && ! measuring) { for (int i = 0; i < n; ++i) { g += (1 - g) * 0.004f; pre[i] = post[i] = g; } open = true; return; }
        const float aA = (float) (1 - std::exp (-1 / (fs * 0.0004))), aR = (float) std::exp (-1 / (fs * 0.018)), sA = (float) (1 - std::exp (-1 / (fs * 0.06)));
        const float up = (float) (1 - std::exp (-1 / (fs * 0.0006)));
        for (int i = 0; i < n; ++i) {
            const float a = std::abs (lp (hp (key[i]))); env = a > env ? env + (a - env) * aA : env * aR; slow += (env - slow) * sA; noise = std::max (noise, env); const float d = todb (env);
            if (d > thr) { open = true; hold = (int) (fs * 0.022); } else if (d < thr - 7.0f) { if (hold > 0) --hold; else open = false; }
            // slowly decaying notes get a gentle release, a hard palm-mute stop gets a tight one
            const float fall = clamp01 ((todb (slow) - d) / 14.0f); const float rel = (float) (1.0 / (fs * lerp (0.075f, 0.007f, fall)));
            if (open) g += (1 - g) * up; else g += (0 - g) * std::min (1.0f, rel * 2.2f); if (g < 1e-5f) g = 0; pre[i] = std::sqrt (g); post[i] = g * std::sqrt (g);
        }
    }
    float gain() const { return g; }
private:
    double fs = 48000; Biquad hp, lp; float env = 0, slow = 0, g = 0, thr = -60, preG = 1; bool open = false, off = false; int hold = 0;
};
}
