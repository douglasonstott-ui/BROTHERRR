#pragma once
#include "Dsp.h"
namespace tk {
// Low-delay polyphonic pitch shifter. Reads the guitar through a moving 32-tap sinc head; when the head drifts too far it hops by a
// whole number of cycles of whatever chord is ringing (found by correlation), blending with exact energy compensation, and it
// re-syncs to "now" on every pick attack so the pick stays single and tight. Nothing is resynthesised, so the string stays a string.
class Shifter {
public:
    void prepare (double sr) { fs = sr; int n = 1; while (n < (int) (sr * 0.16)) n <<= 1; buf.assign ((size_t) n, 0); mask = n - 1; dec.assign ((size_t) (n / 4), 0); dmask = n / 4 - 1; rates(); tables(); reset(); setMode (true); rs.rate (sr, 7.0f); }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); std::fill (dec.begin(), dec.end(), 0.0f); w = 0; dw = 0; D = 40; D2 = 0; xf = 0; e1 = e2 = 0; z1 = z2 = z3 = 0; wait = 0; since = 100000; }
    void setMode (bool chords) { hiMs = chords ? 40.f : 21.f; tplMs = chords ? 15.f : 5.5f; xMs = chords ? 11.f : 4.f; good = chords ? .965f : .80f; }
    void setSemis (float s) { rs.t = std::pow (2.0f, s / 12.0f); } void snap() { rs.v = rs.t; }
    float process (float x) {
        w = (w + 1) & mask; buf[(size_t) w] = x; z1 += .22f * (x - z1); z2 += .22f * (z1 - z2); z3 += .30f * (z2 - z3); if ((w & 3) == 0) { dw = (dw + 1) & dmask; dec[(size_t) dw] = z3; }
        const float r = rs.next(), hf = x - z1, a = std::abs (hf); e1 += (a - e1) * (a > e1 ? fA : fR); e2 += (e1 - e2) * (e1 > e2 ? fS : fS * .10f); ++since; const float drift = 1.0f - r; D += drift; if (xf > 0) D2 += drift;
        const float hi = hiMs * ms, lo = 20.0f, xs = xMs * ms;
        if (xf <= 0) {
            const bool hit = e1 > .0025f && e1 > e2 * 2.0f && since > (int) (fs * .055);
            if (hit) { since = 0; if (r < 1 && D > lo + 4 * ms) { float c; const float L = find (std::max (2 * ms, D - lo - 6 * ms), D - lo, -1, c); hop (D - L, 3.0f * ms, c); } }
            else if (drift > 1e-5f && D > lo + 11 * ms && --wait <= 0) { wait = (int) (2.7f * ms); float c; const float L = find (lo + 4 * ms, D - lo, -1, c); if (c > good || D > hi) hop (D - L, xs, c); }
            else if (drift < -1e-5f) { const float need = lo + (-drift) * xs + 6; if (--wait <= 0 && D < need + 10 * ms) { wait = (int) (1.5f * ms); float c; const float L = find (4 * ms, hi, 1, c); if (c > good || D < need) hop (D + L, xs, c); } if (D < lo) D = lo; }
            if (D > (float) mask - 80) D = hi;
        }
        const int ti = cut (r); float y = read (D, ti);
        if (xf > 0) { const float f0 = 1.0f - xf / xl, f = f0 * f0 * (3 - 2 * f0), g = 1 - f, n = 1.0f / std::sqrt (std::max (.2f, g * g + f * f + 2 * rho * g * f)); y = (g * y + f * read (D2, ti)) * n; xf -= 1; if (xf <= 0) { D = D2; xf = 0; } }
        return y;
    }
private:
    void hop (float to, float len, float c) { D2 = to; xl = xf = std::max (8.0f, len); rho = std::max (0.0f, c); }
    static constexpr int T = 32, P = 128, C = 9; std::vector<float> tab;
    void tables() { static const float cf[C] = { .985f, .84f, .71f, .60f, .50f, .42f, .35f, .30f, .25f }; tab.assign ((size_t) (C * (P + 1) * T), 0); for (int c = 0; c < C; ++c) for (int p = 0; p <= P; ++p) { double s = 0; for (int i = 0; i < T; ++i) { const double x = (i - 15) - (double) p / P, wn = x / 16.0, k = std::abs (wn) >= 1 ? 0 : .42 + .5 * std::cos (kPi * wn) + .08 * std::cos (2 * kPi * wn), v = (std::abs (x) < 1e-9 ? 1.0 : std::sin (kPi * x * cf[c]) / (kPi * x * cf[c])) * cf[c] * k; tab[(size_t) ((c * (P + 1) + p) * T + i)] = (float) v; s += v; } for (int i = 0; i < T; ++i) tab[(size_t) ((c * (P + 1) + p) * T + i)] /= (float) s; } }
    static int cut (float r) { return r <= 1.02f ? 0 : std::min (C - 1, (int) std::ceil (4 * std::log2 (r) - .02f)); }
    inline float read (float d, int c) const { const int i = (int) d; const float fp = (d - (float) i) * P; const int p = (int) fp; const float a = fp - (float) p; const float* t0 = &tab[(size_t) ((c * (P + 1) + p) * T)]; const float* t1 = t0 + T; float s0 = 0, s1 = 0; const int b = w - i + 15; for (int k = 0; k < T; ++k) { const float v = buf[(size_t) ((b - k) & mask)]; s0 += v * t0[k]; s1 += v * t1[k]; } return s0 + a * (s1 - s0); }
    // best hop length: normalised correlation, coarse at quarter rate then refined to a fraction of a sample
    float find (float mn, float mx, int dir, float& best) const {
        const int n = (int) (tplMs * ms / 4), a = std::max (2, (int) (mn / 4)), b = std::min ((int) (mx / 4), dmask - n - (int) (D / 4) - 4), base = (int) (D / 4); best = -1; int bl = a; if (b <= a) { return mn; } const auto g = [&] (int k) { return dec[(size_t) ((dw - k) & dmask)]; };
        double e0 = 1e-12; for (int i = 0; i < n; ++i) { const float v = g (base + i); e0 += v * v; } double eL = 1e-12; const auto at = [&] (int L, int i) { return base + dir * L + i; }; for (int i = 0; i < n; ++i) { const int k = at (a, i); const float v = k >= 0 ? g (k) : 0; eL += v * v; }
        std::array<float, 640> cs; for (int L = a; L <= b && L - a < 640; ++L) { double c = 0; for (int i = 0; i < n; ++i) { const int k = at (L, i); c += (k >= 0 ? g (k) : 0.0f) * g (base + i); } const float q = (float) (c / std::sqrt (e0 * eL)); cs[(size_t) (L - a)] = q; const float score = q + .012f * (float) (L - a) / (float) (b - a + 1); if (score > best) { best = score; bl = L; } if (dir > 0) { const float o = g (at (L, 0)), nn = g (at (L, n)); eL += nn * nn - o * o; } else { const int ni = at (L + 1, 0), oi = at (L, n - 1); const float nn = ni >= 0 ? g (ni) : 0, o = oi >= 0 ? g (oi) : 0; eL += nn * nn - o * o; } eL = std::max (eL, 1e-12); }
        best = cs[(size_t) std::min (639, bl - a)]; const int N = (int) (tplMs * ms * .7f), db_ = (int) D; float rb = -9; int rl = bl * 4; const auto h = [&] (int k) { return buf[(size_t) ((w - k) & mask)]; }; for (int L = std::max ((int) mn, bl * 4 - 5); L <= bl * 4 + 5; ++L) { double c = 0, e = 1e-12; for (int i = 0; i < N; i += 2) { const int k = db_ + dir * L + i; const float v = k >= 0 ? h (k) : 0; c += v * h (db_ + i); e += v * v; } const float q = (float) (c / std::sqrt (e)); if (q > rb) { rb = q; rl = L; } } return (float) std::min ((int) mx, rl); }
    double fs = 48000; float ms = 48; std::vector<float> buf, dec; int mask = 0, dmask = 0, w = 0, dw = 0, wait = 0, since = 0; float D = 40, D2 = 0, xf = 0, xl = 1, rho = 0, e1 = 0, e2 = 0, z1 = 0, z2 = 0, z3 = 0, hiMs = 40, tplMs = 15, xMs = 11, good = .96f, fA = .05f, fR = .0016f, fS = .0011f; Smooth rs;
public: void rates() { ms = (float) (fs * .001); fA = (float) (1 - std::exp (-1 / (fs * .0006))); fR = (float) (1 - std::exp (-1 / (fs * .010))); fS = (float) (1 - std::exp (-1 / (fs * .014))); }
};
struct WhamMode { const char* name; float heel, toe; bool dry; };
inline const WhamMode* whamModes() { static const WhamMode m[21] = { { "2 OCT UP", 0, 24, false }, { "OCT UP", 0, 12, false }, { "5TH UP", 0, 7, false }, { "4TH UP", 0, 5, false }, { "2ND DN", 0, -2, false }, { "4TH DN", 0, -5, false }, { "5TH DN", 0, -7, false }, { "OCT DN", 0, -12, false }, { "2 OCT DN", 0, -24, false }, { "DIVE BOMB", 0, -36, false },
    { "OCT DN / OCT UP", -12, 12, true }, { "5TH DN / 4TH DN", -7, -5, true }, { "4TH DN / 3RD DN", -5, -3, true }, { "5TH UP / 7TH UP", 7, 10, true }, { "5TH UP / 6TH UP", 7, 9, true }, { "4TH UP / 5TH UP", 5, 7, true }, { "3RD UP / 4TH UP", 4, 5, true }, { "MIN 3RD / 3RD UP", 3, 4, true }, { "2ND UP / 3RD UP", 2, 4, true }, { "DETUNE SHALLOW", 0, -.12f, true }, { "DETUNE DEEP", 0, -.30f, true } }; return m; }
inline int whamIndex (float k) { return std::min (20, (int) (k * 20.0f + .5f)); }
}
