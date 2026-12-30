#pragma once
#include "Dsp.h"
namespace tk {
// Hum Cancel: learns the exact level and phase of every mains harmonic during the gaps in your playing, then subtracts a
// mirror image. Unlike a comb or notch filter it removes only the hum, so note tone is left alone.
class HumCancel {
public:
    static constexpr int H = 40;
    void prepare (double sr) { fs = sr; reset(); hpDet.hp (sr, 40); for (int b = 0; b < 2; ++b) for (int h = 0; h < 3; ++h) { dw[b][h] = 0; } amt.rate (sr, 30); }
    void reset() { std::memset (cr, 0, sizeof cr); std::memset (ci, 0, sizeof ci); std::memset (pa, 0, sizeof pa); for (int h = 0; h < H; ++h) { oc[h] = 1; os_[h] = 0; } f0 = 60; envF = envS = 0; quiet = 0; upd = 0; std::memset (dr, 0, sizeof dr); std::memset (di, 0, sizeof di); std::memset (hist, 0, sizeof hist); steady = false; pw = 0; for (auto& b : dc) for (auto& c : b) c = 1; for (auto& b : ds) for (auto& c : b) c = 0; setFreq(); dsel = 0; settle = 0; }
    void setAmount (float a) { amt.t = a; }
    bool locked() const { return settle > 0.6f; } double mains() const { return f0; } float removed() const { return rem; }
    void process (float* x, int n) {
        if (amt.t < 0.001f && amt.v < 0.001f) return;
        const float kf = (float) (1 - std::exp (-1 / (fs * 0.02))), ks = (float) (1 - std::exp (-1 / (fs * 0.5)));
        for (int i = 0; i < n; ++i) {
            const float v = x[i]; float hum = 0; for (int h = 0; h < nh; ++h) hum += cr[h] * oc[h] + ci[h] * os_[h];
            const float e = v - hum;  const float ae = std::abs (e); envF += (ae - envF) * (ae > envF ? kf * 4 : kf); envS += (std::abs (v) - envS) * ks;
            // "playing" = residual clearly above what the learned floor looks like
            if (envF < floorEst) floorEst += (envF - floorEst) * 0.002f; else if (steady || envF < floorEst * 3.2f) floorEst += (std::min (envF, 0.05f) - floorEst) * riseK;
            if (refE < 0) refE = envF; const bool jump = envF > refE * 1.9f + 0.0012f; const bool play = jump || (! steady && envF > std::max (0.004f, floorEst * 3.2f)); if (! play || steady) refE += (envF - refE) * (envF > refE ? ks * .5f : ks * 2);
            if (play && wasLearning) { std::memcpy (cr, s2r, sizeof cr); std::memcpy (ci, s2i, sizeof ci); f0 = s2f; setFreq(); hasPrev = false; steady = false; for (float& q : hist) q = 0; wasLearning = false; hum = 0; for (int h = 0; h < nh; ++h) hum += cr[h] * oc[h] + ci[h] * os_[h]; } if (play) quiet = 0; else if (quiet < (int) (fs * 2)) ++quiet;
            const bool learn = (steady || quiet > (int) (fs * 0.12)); wasLearning = learn; const float mu = learn ? muFast : 0.0f; const float g = 2 * mu * e;
            for (int h = 0; h < nh; ++h) { cr[h] += g * oc[h]; ci[h] += g * os_[h]; const float c = oc[h] * rc[h] - os_[h] * rs[h]; os_[h] = oc[h] * rs[h] + os_[h] * rc[h]; oc[h] = c; }
            for (int b = 0; b < 2; ++b) for (int h = 0; h < 3; ++h) { dr[b][h] += (v * dc[b][h] - dr[b][h]) * detK; di[b][h] += (v * ds[b][h] - di[b][h]) * detK; const float c = dc[b][h] * dcr[b][h] - ds[b][h] * dsr[b][h]; ds[b][h] = dc[b][h] * dsr[b][h] + ds[b][h] * dcr[b][h]; dc[b][h] = c; }
            amt.next(); x[i] = v - hum * std::min (1.0f, amt.v); pw += v * v; if (++upd >= (int) (fs * 0.1)) { judge (pw / (float) upd); pw = 0; upd = 0; tune (learn); }
        }
    }
private:
    void setFreq() { nh = 0; for (int h = 0; h < H; ++h) { const double w = 2 * kPi * f0 * (h + 1) / fs; if (f0 * (h + 1) < fs * 0.45) nh = h + 1; rc[h] = (float) std::cos (w); rs[h] = (float) std::sin (w); } muFast = (float) (1 / (fs * 0.22)); muSlow = (float) (1 / (fs * 14.0)); detK = (float) (1 / (fs * 0.7)); riseK = (float) (1 / (fs * 6.0));
        for (int b = 0; b < 2; ++b) for (int h = 0; h < 3; ++h) { const double w = 2 * kPi * (b == 0 ? 60.0 : 50.0) * (h + 1) / fs; dcr[b][h] = (float) std::cos (w); dsr[b][h] = (float) std::sin (w); } }
    // A flat, unchanging level made mostly of mains harmonics is hum, however loud it is. Strings always decay.
    void judge (float p) { for (int i = 0; i < 5; ++i) hist[i] = hist[i + 1]; hist[5] = p; float lo = 1e9f, hi = 0; for (float h : hist) { lo = std::min (lo, h); hi = std::max (hi, h); } float m = 0; for (int b = 0; b < 2; ++b) { float q = 0; for (int h = 0; h < 3; ++h) q += dr[b][h] * dr[b][h] + di[b][h] * di[b][h]; m = std::max (m, 2 * q); } const bool was = steady; steady = p > 1e-9f && hi < lo * 1.35f && m > p * .12f; if (steady && ! was) refE = std::max (refE, envF); }
    void tune (bool learn) {
        for (int h = 0; h < nh; ++h) { const float m = 1.0f / std::sqrt (oc[h] * oc[h] + os_[h] * os_[h]); oc[h] *= m; os_[h] *= m; } for (int b = 0; b < 2; ++b) for (int h = 0; h < 3; ++h) { const float m = 1.0f / std::sqrt (dc[b][h] * dc[b][h] + ds[b][h] * ds[b][h]); dc[b][h] *= m; ds[b][h] *= m; }
        float P = 0; for (int h = 0; h < nh; ++h) P += cr[h] * cr[h] + ci[h] * ci[h]; rem = std::sqrt (P * 0.5f); if (! learn) { hasPrev = false; return; } std::memcpy (s2r, s1r, sizeof cr); std::memcpy (s2i, s1i, sizeof ci); s2f = s1f; std::memcpy (s1r, cr, sizeof cr); std::memcpy (s1i, ci, sizeof ci); s1f = f0;
        float e[2] {}; for (int b = 0; b < 2; ++b) for (int h = 0; h < 3; ++h) e[b] += dr[b][h] * dr[b][h] + di[b][h] * di[b][h];
        const int want = e[1] > e[0] * 3.0f ? 1 : e[0] > e[1] * 3.0f ? 0 : dsel; if (want != dsel && e[want] > 1e-10f) { dsel = want; f0 = want ? 50 : 60; setFreq(); for (int h = 0; h < H; ++h) cr[h] = ci[h] = 0; hasPrev = false; settle = 0; s1f = s2f = f0; std::memset (s1r, 0, sizeof cr); std::memset (s1i, 0, sizeof cr); std::memset (s2r, 0, sizeof cr); std::memset (s2i, 0, sizeof cr); return; }
        // follow small mains drift from the rotation of the learned phasors
        double num = 0, den = 0; for (int h = 0; h < std::min (nh, 12); ++h) { const double p2 = cr[h] * cr[h] + ci[h] * ci[h]; const double ph = std::atan2 (-ci[h], cr[h]); if (hasPrev && p2 > 1e-10) { double d = ph - pa[h]; while (d > kPi) d -= 2 * kPi; while (d < -kPi) d += 2 * kPi; num += p2 * (h + 1) * d; den += p2 * (h + 1) * (h + 1); } pa[h] = ph; }
        if (hasPrev && den > 0) { const double df = num / den / (2 * kPi * 0.1); if (std::abs (df) < 0.8) { f0 += 0.35 * df; const double c = dsel ? 50.0 : 60.0; f0 = std::min (c + 0.6, std::max (c - 0.6, f0)); setFreq(); } settle += (1.0f - settle) * 0.15f; }
        hasPrev = true;
    }
    double fs = 48000, f0 = 60, pa[H] {}; int nh = H, quiet = 0, upd = 0, dsel = 0; bool hasPrev = false; float cr[H] {}, ci[H] {}, oc[H] {}, os_[H] {}, rc[H] {}, rs[H] {}, muFast = 0, muSlow = 0, detK = 0, riseK = 0, envF = 0, envS = 0, floorEst = 0.001f, settle = 0, rem = 0, pw = 0, hist[6] {}; bool steady = false, wasLearning = false; float s1r[H] {}, s1i[H] {}, s2r[H] {}, s2i[H] {}, refE = -1; double s1f = 60, s2f = 60;
    float dr[2][3] {}, di[2][3] {}, dc[2][3] {}, ds[2][3] {}, dcr[2][3] {}, dsr[2][3] {}, dw[2][3] {}; Biquad hpDet; Smooth amt;
};

// One-knob gate. It listens to the clean guitar, then closes in two places (before and after the amp), so hiss made by the
// amp's own gain goes away too. Hysteresis + hold + a release that follows the note's own decay = no chatter, no chopped tails.
class Gate {
public:
    void prepare (double sr) { fs = sr; hp.hp (sr, 75, 0.7); lp.lp (sr, 5200, 0.7); env = slow = 0; g = 0; open = false; hold = 0; preG = 1; }
    void setKnob (float k) { off = k < 0.01f; thr = -84.0f + 56.0f * k; }
    // fills pre/post gain curves for this block from the clean input
    void detect (const float* key, float* pre, float* post, int n) {
        if (off) { for (int i = 0; i < n; ++i) { g += (1 - g) * 0.004f; pre[i] = post[i] = g; } open = true; return; }
        const float aA = (float) (1 - std::exp (-1 / (fs * 0.0004))), aR = (float) std::exp (-1 / (fs * 0.018)), sA = (float) (1 - std::exp (-1 / (fs * 0.06)));
        const float up = (float) (1 - std::exp (-1 / (fs * 0.0006)));
        for (int i = 0; i < n; ++i) {
            const float a = std::abs (lp (hp (key[i]))); env = a > env ? env + (a - env) * aA : env * aR; slow += (env - slow) * sA; const float d = todb (env);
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
