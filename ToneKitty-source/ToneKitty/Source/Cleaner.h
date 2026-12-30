#pragma once
#include "Net.h"
#include <juce_dsp/juce_dsp.h>
#include <atomic>
namespace tk {
// Hum Cancel: learns the exact level and phase of every mains harmonic during the gaps in your playing, then subtracts a
// mirror image. Unlike a comb or notch filter it removes only the hum, so note tone is left alone.
class HumCancel {
public:
    static constexpr int H = 40;
    void prepare (double sr) { fs = sr; reset(); hpDet.hp (sr, 40); for (int b = 0; b < 2; ++b) for (int h = 0; h < 3; ++h) { dw[b][h] = 0; } amt.rate (sr, 30); }
    void reset() { std::memset (cr, 0, sizeof cr); std::memset (ci, 0, sizeof ci); std::memset (pa, 0, sizeof pa); for (int h = 0; h < H; ++h) { oc[h] = 1; os_[h] = 0; } f0 = 60; envF = envS = 0; quiet = 0; upd = 0; std::memset (dr, 0, sizeof dr); std::memset (di, 0, sizeof di); std::memset (hist, 0, sizeof hist); steady = false; pw = 0; for (auto& b : dc) for (auto& c : b) c = 1; for (auto& b : ds) for (auto& c : b) c = 0; setFreq(); dsel = 0; settle = 0; }
    void setAmount (float a) { amt.t = a; } bool idle = false; // idle: set by NoiseGuard when only noise is coming in
    bool locked() const { return settle > 0.6f; } double mains() const { return f0; } float removed() const { return rem; }
    void process (float* x, int n) {
        if (amt.t < 0.001f && amt.v < 0.001f) return;
        const float kf = (float) (1 - std::exp (-1 / (fs * 0.02))), ks = (float) (1 - std::exp (-1 / (fs * 0.5)));
        for (int i = 0; i < n; ++i) {
            const float v = x[i]; float hum = 0; for (int h = 0; h < nh; ++h) hum += cr[h] * oc[h] + ci[h] * os_[h];
            const float e = v - hum;  const float ae = std::abs (e); envF += (ae - envF) * (ae > envF ? kf * 4 : kf); envS += (std::abs (v) - envS) * ks;
            const bool play = ! idle;
            if (play && wasLearning) { std::memcpy (cr, s2r, sizeof cr); std::memcpy (ci, s2i, sizeof ci); f0 = s2f; setFreq(); hasPrev = false; steady = false; for (float& q : hist) q = 0; wasLearning = false; hum = 0; for (int h = 0; h < nh; ++h) hum += cr[h] * oc[h] + ci[h] * os_[h]; } if (play) quiet = 0; else if (quiet < (int) (fs * 2)) ++quiet;
            const bool learn = (quiet > (int) (fs * 0.12)); wasLearning = learn; const float mu = learn ? muFast : 0.0f; const float g = 2 * mu * e;
            for (int h = 0; h < nh; ++h) { cr[h] += g * oc[h]; ci[h] += g * os_[h]; const float c = oc[h] * rc[h] - os_[h] * rs[h]; os_[h] = oc[h] * rs[h] + os_[h] * rc[h]; oc[h] = c; }
            for (int b = 0; b < 2; ++b) for (int h = 0; h < 3; ++h) { dr[b][h] += (v * dc[b][h] - dr[b][h]) * detK; di[b][h] += (v * ds[b][h] - di[b][h]) * detK; const float c = dc[b][h] * dcr[b][h] - ds[b][h] * dsr[b][h]; ds[b][h] = dc[b][h] * dsr[b][h] + ds[b][h] * dcr[b][h]; dc[b][h] = c; }
            amt.next(); x[i] = v - hum * std::min (1.0f, amt.v); pw += v * v; if (++upd >= (int) (fs * 0.1)) { judge (pw / (float) upd); pw = 0; upd = 0; tune (learn); }
        }
    }
private:
    void setFreq() { nh = 0; for (int h = 0; h < H; ++h) { const double w = 2 * kPi * f0 * (h + 1) / fs; if (f0 * (h + 1) < fs * 0.45) nh = h + 1; rc[h] = (float) std::cos (w); rs[h] = (float) std::sin (w); } muFast = (float) (1 / (fs * 0.22)); muSlow = (float) (1 / (fs * 14.0)); detK = (float) (1 / (fs * 0.7)); riseK = (float) (1 / (fs * 6.0));
        for (int b = 0; b < 2; ++b) for (int h = 0; h < 3; ++h) { const double w = 2 * kPi * (b == 0 ? 60.0 : 50.0) * (h + 1) / fs; dcr[b][h] = (float) std::cos (w); dsr[b][h] = (float) std::sin (w); } }
    // A flat, unchanging level made mostly of mains harmonics is hum, however loud it is. Strings always decay.
    void judge (float p) { for (int i = 0; i < 5; ++i) hist[i] = hist[i + 1]; hist[5] = p; float lo = 1e9f, hi = 0; for (float h : hist) { lo = std::min (lo, h); hi = std::max (hi, h); } float m = 0; for (int b = 0; b < 2; ++b) { float q = 0; for (int h = 0; h < 3; ++h) q += dr[b][h] * dr[b][h] + di[b][h] * di[b][h]; m = std::max (m, 2 * q); } const bool was = steady; steady = false; (void) was; (void) lo; (void) hi; (void) m; }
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

// Noise Guard: for interference that is not a tidy mains hum: USB whine, graphics card buzz, monitor hash, dimmer crackle.
// It keeps a picture of your noise (its exact spectrum, plus how much it jumps about). Everything coming in is compared
// with that picture sample by sample, through a filter that flattens the noise to nothing special, so even a soft note stands
// out from a loud buzz. Only noise there: total silence. Guitar there: open at once, and the noise between the notes'
// harmonics is turned down. All filters are minimum phase, so this adds no latency.
class NoiseGuard {
public:
    static constexpr int N = 512, B = N / 2 + 1, T = 256, Hop = 192;
    void prepare (double sr) { fs = sr; for (int i = 0; i < N; ++i) win[i] = 0.5f - 0.5f * (float) std::cos (2 * kPi * (i + .5) / N); std::fill (ring.begin(), ring.end(), 0.f); std::fill (hist.begin(), hist.end(), 0.f); std::fill (out.begin(), out.end(), 0.f); w = ow = 0; hop = 0; env = 0; g = 1; open = true; hold = 0; nh = 0; blk = 0; blkN = 0; frames = 0; std::memset (acc, 0, sizeof acc); std::memset (pk, 0, sizeof pk); flat (gA); flat (gB); flat (det); sinceOpen = 0; if (have) design(); }
    void setAmount (float a) { amt = a; }
    void relearn() { ask = true; } bool learned() const { return have; } bool learning() const { return manual > 0; } bool silent() const { return ! open; }
    // the noise picture can be stored, so the next session is clean from the first second
    std::vector<float> save() const { std::vector<float> v; if (have) { v.assign (nz, nz + B); v.push_back (ref); v.push_back ((float) fs); } return v; }
    void restore (const std::vector<float>& v) { if (v.size() == (size_t) B + 2) { std::copy (v.begin(), v.begin() + B, nz); ref = v[(size_t) B]; have = std::isfinite (ref) && ref > 0; } }
    std::atomic<int> version { 0 };
    // step 1, on the raw input: is this guitar or just noise?
    void listen (const float* x, float* gain, int n) {
        const bool on = amt > .001f; const float up = (float) (1 - std::exp (-1 / (fs * .0004))), dnG = (float) (1 - std::exp (-1 / (fs * .022))), eR = (float) std::exp (-1 / (fs * .020)); const float margin = 1.15f + .8f * amt;
        if (ask.exchange (false)) { manual = (int) (fs * 2.0); std::memset (mAcc, 0, sizeof mAcc); mN = 0; mPk = 0; }
        for (int i = 0; i < n; ++i) {
            w = (w + 1) & (R - 1); ring[(size_t) w] = ring[(size_t) (w + R)] = x[i]; float y = 0; if (have) { const float* p = &ring[(size_t) (w + R)]; y = dot (det, p); } const float a = std::abs (y); env = a > env ? env + (a - env) * .35f : env * eR; ePk = std::max (ePk, env); if (cal > 0) { --cal; if (! open && env < ref0 * 2.2f) ref = std::max (ref, env * 1.05f); }
            if (! on || ! have) { open = true; } else if (env > ref * margin) { dirty = true; if (! open) { open = true; sinceOpen = 0; flat (gA); flat (gB); } hold = (int) (fs * .045); } else if (env < ref * (margin * .80f)) { if (hold > 0) --hold; else open = false; }
            g += ((open ? 1.f : 0.f) - g) * (open ? up : dnG); if (! open && g < 1e-5f) g = 0; gain[i] = manual > 0 ? 0.f : g; if (manual > 0) --manual; if (sinceOpen < 1 << 28) ++sinceOpen;
            if (++hop >= Hop) { hop = 0; frame(); }
        }
    }
    // step 2, after the hum stage: turn the noise down between the notes, and off when nobody plays
    void clean (float* x, const float* gain, int n) {
        if (amt <= .001f || ! have) { for (int i = 0; i < n; ++i) { ow = (ow + 1) & (R - 1); out[(size_t) ow] = out[(size_t) (ow + R)] = x[i]; x[i] *= gain[i]; } return; }
        for (int i = 0; i < n; ++i) { ow = (ow + 1) & (R - 1); out[(size_t) ow] = out[(size_t) (ow + R)] = x[i]; if (gain[i] <= 0) { x[i] = 0; continue; } const float* p = &out[(size_t) (ow + R)]; float v; if (mix < 1) { const float a = dot (gA, p), b = dot (gB, p); v = a + (b - a) * mix; mix += 1.f / Hop; if (mix >= 1) std::memcpy (gA, gB, sizeof gA); } else v = dot (gB, p); x[i] = v * gain[i]; }
    }
private:
    static constexpr int R = 1024; double fs = 48000; float amt = 0; std::vector<float> ring = std::vector<float> (2 * R), out = std::vector<float> (2 * R), hist = std::vector<float> (32); int w = 0, ow = 0, hop = 0, hold = 0, sinceOpen = 0, nh = 0, blkN = 0, frames = 0; std::atomic<int> manual { 0 }; std::atomic<bool> ask { false }; int mN = 0, cal = 0, turn = 0;
    float win[N] {}, nz[B] {}, acc[B] {}, pk[B] {}, mAcc[B] {}, ref = 1, ref0 = 1, env = 0, ePk = 0, mPk = 0, g = 1, mix = 1, blk = 0; std::atomic<bool> have { false }; bool open = true, dirty = false; alignas (32) float det[T] {}, gA[T] {}, gB[T] {}; float lev[4][18] {}, bandAcc[4] {}, ps[B] {}; float fb[4] {}, fs_[4] {}, fLo[4] { 99, 99, 99, 99 }, fHi[4] { -999, -999, -999, -999 }, sLo[4][18] {}, sHi[4][18] {}; juce::dsp::FFT fft { 9 }; float buf[2 * N + 2] {};
    static void flat (float* h) { std::memset (h, 0, sizeof (float) * T); h[T - 1] = 1; } // stored back to front
    static float dot (const float* h, const float* newest) { const float* p = newest - (T - 1); V a = set1 (0), b = a, c = a, d = a; for (int i = 0; i < T; i += 32) { a = madd (load (h + i), load (p + i), a); b = madd (load (h + i + 8), load (p + i + 8), b); c = madd (load (h + i + 16), load (p + i + 16), c); d = madd (load (h + i + 24), load (p + i + 24), d); } alignas (32) float t[8]; store (t, add (add (a, b), add (c, d))); return t[0] + t[1] + t[2] + t[3] + t[4] + t[5] + t[6] + t[7]; }
    // magnitude curve -> shortest filter with that curve and no delay
    void minPhase (const float* mag, float* h) {
        std::memset (buf, 0, sizeof buf); for (int k = 0; k < B; ++k) { const float l = std::log (std::max (1e-6f, mag[k])); buf[2 * k] = l; if (k > 0 && k < N / 2) buf[2 * (N - k)] = l; }
        auto* c = reinterpret_cast<juce::dsp::Complex<float>*> (buf); juce::dsp::Complex<float> t[N]; fft.perform (c, t, true); for (int i = 1; i < N / 2; ++i) t[i] *= 2.f; for (int i = N / 2 + 1; i < N; ++i) t[i] = 0.f; for (auto& z : t) z.imag (0.f);
        fft.perform (t, c, false); for (int i = 0; i < N; ++i) { const float e = std::exp (c[i].real()); c[i] = { e * std::cos (c[i].imag()), e * std::sin (c[i].imag()) }; } fft.perform (c, t, true);
        for (int i = 0; i < T; ++i) { const float f = i < T / 2 ? 1.f : .5f + .5f * (float) std::cos (kPi * (i - T / 2) / (T / 2)); h[T - 1 - i] = t[i].real() * f; }
    }
    void design() { float m[B], top = 0; for (int k = 0; k < B; ++k) top = std::max (top, nz[k]); for (int k = 0; k < B; ++k) { const double f = k * fs / N; const float hi = f > 5000 ? (float) std::pow (5000 / f, 1.5) : 1.f; m[k] = hi * std::sqrt (top / (nz[k] + top * 1e-6f)); } float big = 0; for (float v : m) big = std::max (big, v); for (float& v : m) v /= big; minPhase (m, det); }
    void adopt (const float* mean, float peak, bool blend) { const float c = blend ? .35f : 1.f; for (int k = 0; k < B; ++k) nz[k] += (std::max (mean[k], 1e-13f) - nz[k]) * c; juce::ignoreUnused (peak); design(); // the detector changed: measure this noise through the new one
        float e = 0, mx = 0; for (int i = 0; i < R - T; ++i) { const float a = std::abs (dot (det, &ring[(size_t) (w + R)] - (R - T - 1) + i)); e = a > e ? e + (a - e) * .35f : e * (float) std::exp (-1 / (fs * .020)); if (i > 200) mx = std::max (mx, e); } ref = std::max (mx * 1.1f, 1e-9f); env = e; ePk = 0; have = true; cal = (int) (fs * .5); ref0 = ref; ++version; }
    void frame() {
        std::memset (buf, 0, sizeof buf); const float* p = &ring[(size_t) (w + R)] - (N - 1); for (int i = 0; i < N; ++i) buf[i] = p[i] * win[i]; fft.performRealOnlyForwardTransform (buf, true); float P[B]; for (int k = 0; k < B; ++k) P[k] = (buf[2 * k] * buf[2 * k] + buf[2 * k + 1] * buf[2 * k + 1]) / N;
        static const float edge[5] = { 60, 400, 1300, 4000, 12000 }; for (int b = 0; b < 4; ++b) for (int k = std::max (1, (int) (edge[b] * N / fs)); k < std::min (B, (int) (edge[b + 1] * N / fs) + 1); ++k) { bandAcc[b] += P[k]; fb[b] += P[k]; }
        for (int b = 0; b < 4; ++b) { fs_[b] += (fb[b] - fs_[b]) * .4f; fb[b] = 0; const float l = todb (std::sqrt (fs_[b]) + 1e-9f); fLo[b] = std::min (fLo[b], l); fHi[b] = std::max (fHi[b], l); } // picking makes these jump, noise does not
        for (int k = 0; k < B; ++k) acc[k] += P[k]; ++blkN;
        if (manual > 0) { for (int k = 0; k < B; ++k) mAcc[k] += P[k]; ++mN; if (manual <= Hop && mN > 20) { for (float& v : mAcc) v /= (float) mN; adopt (mAcc, 0, false); clearLev(); manual = 0; } return; }
        if (blkN * Hop >= (int) (fs * .1)) { // ten times a second: has everything been standing still?
            for (int b = 0; b < 4; ++b) { for (int i = 0; i < 17; ++i) lev[b][i] = lev[b][i + 1], sLo[b][i] = sLo[b][i + 1], sHi[b][i] = sHi[b][i + 1]; sLo[b][17] = fLo[b]; sHi[b][17] = fHi[b]; fLo[b] = 99; fHi[b] = -999; lev[b][17] = todb (std::sqrt (bandAcc[b] / (float) blkN) + 1e-9f); bandAcc[b] = 0; } ++nh; float mean[B], tot = 0; for (int k = 0; k < B; ++k) { mean[k] = acc[k] / (float) blkN; tot += mean[k]; acc[k] = 0; } blkN = 0;
            if (nh >= 18) { bool still = true; for (int b = 0; b < 4 && still; ++b) { float sx = 0, sy = 0, sxy = 0, sxx = 0; for (int i = 0; i < 18; ++i) { const float X = (i - 8.5f) * .1f; sx += X; sy += lev[b][i]; sxy += X * lev[b][i]; sxx += X * X; } const float sl = sxy / sxx, av = sy / 18; float rs = 0; for (int i = 0; i < 18; ++i) { const float d = lev[b][i] - av - sl * (i - 8.5f) * .1f; rs = std::max (rs, std::abs (d)); } float lo = 99, hi = -999; for (int i = 1; i < 18; ++i) { lo = std::min (lo, sLo[b][i]); hi = std::max (hi, sHi[b][i]); } if (av > -105 && (std::abs (sl) > 2.2f || rs > 5.0f || (b > 0 && hi - lo > 11.f))) still = false; } const float rms = 10 * std::log10 (tot * 2 / B + 1e-20f) - 0.f;
                if (still && rms > -105.f && rms < -28.f && (open || ! have)) { adopt (mean, 0, false); open = false; hold = 0; clearLev(); }
                else if (still && rms > -105.f && ! open) { adopt2 (mean); } }
            if (have && ! open && ! dirty) ref = std::max (ref * .985f, std::max (1e-9f, ePk)); dirty = open; ePk = 0; }
        // between the notes: per-frequency trim, only while something is ringing
        if (! have || amt <= .001f || ! open) return; for (int k = 0; k < B; ++k) ps[k] += (P[k] - ps[k]) * (P[k] > ps[k] ? .75f : .35f); if (mix < 1 || (++turn & 1) != 0) return; if (sinceOpen < (int) (fs * .025)) return;
        const float depth = db (-22.f * amt), over = 1.f + 1.6f * amt; float m[B]; for (int k = 0; k < B; ++k) { const int a = std::max (0, k - 1), b = std::min (B - 1, k + 1); const float pw = (ps[a] + 2 * ps[k] + ps[b]) * .25f, nn = (nz[a] + 2 * nz[k] + nz[b]) * .25f; m[k] = std::max (depth, std::sqrt (std::max (0.f, 1 - over * nn / (pw + 1e-15f)))); } minPhase (m, gB); mix = 0;
    }
    void adopt2 (const float* mean) { // still quiet: follow slow changes in the noise itself
        float d = 0; for (int k = 0; k < B; ++k) { const float v = std::max (mean[k], 1e-13f); d = std::max (d, std::abs (10 * std::log10 (v / nz[k]))); nz[k] += (v - nz[k]) * .08f; } if (++frames % 20 == 0) { design(); } juce::ignoreUnused (d); }
    void clearLev() { nh = 0; }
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
