#pragma once
// Core building blocks. No JUCE dependency so the calibration tools can use the exact same code.
#include <cmath>
#include <vector>
#include <array>
#include <algorithm>
#include <cstring>
namespace tk {
constexpr double kPi = 3.14159265358979323846;
inline float db (float d) { return std::pow (10.0f, d * 0.05f); }
inline float todb (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
inline float clamp01 (float v) { return std::min (1.0f, std::max (0.0f, v)); }
// smooth tanh, accurate rational form that meets +-1 with zero slope at +-3
inline float sat (float x) { x = std::min (3.0f, std::max (-3.0f, x)); const float x2 = x * x; return x * (27.0f + x2) / (27.0f + 9.0f * x2); }

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline float operator() (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2 + 1.0e-20; z2 = b2 * x - a2 * y; return (float) y; }
    void reset() { z1 = z2 = 0; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    static double fc (double f, double fs) { return 2.0 * kPi * std::min (f, fs * 0.47) / fs; }
    void hp (double fs, double f, double q = 0.7071) { const double w = fc (f, fs), c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void lp (double fs, double f, double q = 0.7071) { const double w = fc (f, fs), c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void bp (double fs, double f, double q) { const double w = fc (f, fs), c = std::cos (w), al = std::sin (w) / (2 * q); set (al, 0, -al, 1 + al, -2 * c, 1 - al); }
    void ap (double fs, double f, double q) { const double w = fc (f, fs), c = std::cos (w), al = std::sin (w) / (2 * q); set (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al); }
    void peak (double fs, double f, double q, double g) { const double A = std::pow (10.0, g / 40), w = fc (f, fs), c = std::cos (w), al = std::sin (w) / (2 * q); set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
    void ls (double fs, double f, double g, double s = 0.7) { const double A = std::pow (10.0, g / 40), w = fc (f, fs), c = std::cos (w), al = std::sin (w) / 2 * std::sqrt ((A + 1 / A) * (1 / s - 1) + 2), r = 2 * std::sqrt (A) * al; set (A * ((A + 1) - (A - 1) * c + r), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - r), (A + 1) + (A - 1) * c + r, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - r); }
    void hs (double fs, double f, double g, double s = 0.7) { const double A = std::pow (10.0, g / 40), w = fc (f, fs), c = std::cos (w), al = std::sin (w) / 2 * std::sqrt ((A + 1 / A) * (1 / s - 1) + 2), r = 2 * std::sqrt (A) * al; set (A * ((A + 1) + (A - 1) * c + r), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - r), (A + 1) - (A - 1) * c + r, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - r); }
    double mag (double f, double fs) const { const double w = 2 * kPi * f / fs, c = std::cos (w), s = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w); const double nr = b0 + b1 * c + b2 * c2, ni = -(b1 * s + b2 * s2), dr = 1 + a1 * c + a2 * c2, di = -(a1 * s + a2 * s2); return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di)); }
};
struct OnePole { // lp()/hp()
    float a = 0.0f, z = 0.0f;
    void set (double fs, double f) { a = (float) (1.0 - std::exp (-2.0 * kPi * std::min (f, fs * 0.49) / fs)); }
    inline float lp (float x) { z += a * (x - z) + 1.0e-20f; return z; }
    inline float hp (float x) { z += a * (x - z) + 1.0e-20f; return x - z; }
    void reset() { z = 0.0f; }
};
struct Smooth { float v = 0, t = 0, k = 0.002f; void rate (double fs, float ms) { k = (float) (1.0 - std::exp (-1.0 / (fs * ms * 0.001))); } inline float next() { v += k * (t - v); return v; } void snap (float x) { v = t = x; } };

// Passive treble/mid/bass network used in nearly every guitar amp (third-order, exact component values).
// Coefficients follow D. Yeh & J. Smith, "Discretization of the '59 Fender Bassman tone stack", DAFx-06.
struct ToneStack {
    double b[4] { 1, 0, 0, 0 }, a[4] { 1, 0, 0, 0 }, z[3] { 0, 0, 0 };
    struct Parts { double R1, R2, R3, R4, C1, C2, C3; };
    void set (double fs, const Parts& p, double bass, double mid, double treb) {
        const double l = std::exp ((bass - 1.0) * 3.4), m = std::max (0.002, mid), t = std::min (0.999, std::max (0.001, treb));
        const double R1 = p.R1, R2 = p.R2, R3 = p.R3, R4 = p.R4, C1 = p.C1, C2 = p.C2, C3 = p.C3;
        const double b1 = t * C1 * R1 + m * C3 * R3 + l * (C1 * R2 + C2 * R2) + (C1 * R3 + C2 * R3);
        const double b2 = t * (C1 * C2 * R1 * R4 + C1 * C3 * R1 * R4) - m * m * (C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3) + m * (C1 * C3 * R1 * R3 + C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3) + l * (C1 * C2 * R1 * R2 + C1 * C2 * R2 * R4 + C1 * C3 * R2 * R4) + l * m * (C1 * C3 * R2 * R3 + C2 * C3 * R2 * R3) + (C1 * C2 * R1 * R3 + C1 * C2 * R3 * R4 + C1 * C3 * R3 * R4);
        const double b3 = l * m * (C1 * C2 * C3 * R1 * R2 * R3 + C1 * C2 * C3 * R2 * R3 * R4) - m * m * (C1 * C2 * C3 * R1 * R3 * R3 + C1 * C2 * C3 * R3 * R3 * R4) + m * (C1 * C2 * C3 * R1 * R3 * R3 + C1 * C2 * C3 * R3 * R3 * R4) + t * C1 * C2 * C3 * R1 * R3 * R4 - t * m * C1 * C2 * C3 * R1 * R3 * R4 + t * l * C1 * C2 * C3 * R1 * R2 * R4;
        const double a1 = (C1 * R1 + C1 * R3 + C2 * R3 + C2 * R4 + C3 * R4) + m * C3 * R3 + l * (C1 * R2 + C2 * R2);
        const double a2 = m * (C1 * C3 * R1 * R3 - C2 * C3 * R3 * R4 + C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3) + l * m * (C1 * C3 * R2 * R3 + C2 * C3 * R2 * R3) - m * m * (C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3) + l * (C1 * C2 * R2 * R4 + C1 * C2 * R1 * R2 + C1 * C3 * R2 * R4 + C2 * C3 * R2 * R4) + (C1 * C2 * R1 * R4 + C1 * C3 * R1 * R4 + C1 * C2 * R3 * R4 + C1 * C2 * R1 * R3 + C1 * C3 * R3 * R4 + C2 * C3 * R3 * R4);
        const double a3 = l * m * (C1 * C2 * C3 * R1 * R2 * R3 + C1 * C2 * C3 * R2 * R3 * R4) - m * m * (C1 * C2 * C3 * R1 * R3 * R3 + C1 * C2 * C3 * R3 * R3 * R4) + m * (C1 * C2 * C3 * R3 * R3 * R4 + C1 * C2 * C3 * R1 * R3 * R3 - C1 * C2 * C3 * R1 * R3 * R4) + l * C1 * C2 * C3 * R1 * R2 * R4 + C1 * C2 * C3 * R1 * R3 * R4;
        const double c = 2 * fs, c2 = c * c, c3 = c2 * c;
        const double B0 = -b1 * c - b2 * c2 - b3 * c3, B1 = -b1 * c + b2 * c2 + 3 * b3 * c3, B2 = b1 * c + b2 * c2 - 3 * b3 * c3, B3 = b1 * c - b2 * c2 + b3 * c3;
        const double A0 = -1 - a1 * c - a2 * c2 - a3 * c3, A1 = -3 - a1 * c + a2 * c2 + 3 * a3 * c3, A2 = -3 + a1 * c + a2 * c2 - 3 * a3 * c3, A3 = -1 + a1 * c - a2 * c2 + a3 * c3;
        b[0] = B0 / A0; b[1] = B1 / A0; b[2] = B2 / A0; b[3] = B3 / A0; a[1] = A1 / A0; a[2] = A2 / A0; a[3] = A3 / A0;
    }
    inline float operator() (float x) { const double y = b[0] * x + z[0]; z[0] = b[1] * x - a[1] * y + z[1] + 1.0e-20; z[1] = b[2] * x - a[2] * y + z[2]; z[2] = b[3] * x - a[3] * y; return (float) y; }
    void reset() { z[0] = z[1] = z[2] = 0; }
};

// 2x half-band resampler built from two polyphase allpass chains (elliptic design, after R. Valenzuela & A. Constantinides):
// very steep, almost no delay, no pre-ringing.
struct HalfBand {
    int n = 12; double c[12] {}, x1[12] {}, y1[12] {};
    void design (int num, double tbw) {
        n = num; double k = std::tan ((1 - tbw * 2) * kPi / 4); k *= k; const double kk = std::pow (1 - k * k, 0.25), e = 0.5 * (1 - kk) / (1 + kk), e4 = e * e * e * e, q = e * (1 + e4 * (2 + e4 * (15 + 150 * e4)));
        const int order = num * 2 + 1;
        for (int ix = 0; ix < num; ++ix) {
            const int cc = ix + 1; double an = 0, ad = 0, t; int i = 0, j = 1;
            do { t = std::pow (q, i * (i + 1)) * std::sin ((i * 2 + 1) * cc * kPi / order) * j; an += t; j = -j; ++i; } while (i < 12);
            i = 1; j = -1; do { t = std::pow (q, i * i) * std::cos (i * 2 * cc * kPi / order) * j; ad += t; j = -j; ++i; } while (i < 12);
            const double ww = an * std::pow (q, 0.25) / (ad + 0.5), w2 = ww * ww, x = std::sqrt ((1 - w2 * k) * (1 - w2 / k)) / (1 + w2); c[ix] = (1 - x) / (1 + x);
        }
    }
    void reset() { std::memset (x1, 0, sizeof x1); std::memset (y1, 0, sizeof y1); }
    inline double branch (double x, int b) { for (int k = b; k < n; k += 2) { const double y = c[k] * (x - y1[k]) + x1[k]; x1[k] = x + 1.0e-20; y1[k] = y; x = y; } return x; }
    inline void up (float x, float& o0, float& o1) { o0 = (float) branch (x, 0); o1 = (float) branch (x, 1); }
    inline float down (float i0, float i1) { return (float) (0.5 * (branch (i1, 0) + branch (i0, 1))); }
};
template <int MAX = 3> struct OverSampler { // factor 1, 2, 4 or 8, sample by sample
    HalfBand u[MAX], d[MAX]; int stages = 2;
    OverSampler() { for (int i = 0; i < MAX; ++i) { const int n = i == 0 ? 12 : i == 1 ? 6 : 4; const double t = i == 0 ? 0.012 : i == 1 ? 0.10 : 0.16; u[i].design (n, t); d[i].design (n, t); } }
    void reset() { for (auto& h : u) h.reset(); for (auto& h : d) h.reset(); }
    template <class F> inline float run (float x, F&& f) {
        float a[1 << MAX], t[1 << MAX]; a[0] = x; int n = 1;
        for (int s = 0; s < stages; ++s) { for (int i = 0; i < n; ++i) u[s].up (a[i], t[2 * i], t[2 * i + 1]); n *= 2; std::memcpy (a, t, sizeof (float) * (size_t) n); }
        for (int i = 0; i < n; ++i) a[i] = f (a[i]);
        for (int s = stages - 1; s >= 0; --s) { n /= 2; for (int i = 0; i < n; ++i) a[i] = d[s].down (a[2 * i], a[2 * i + 1]); }
        return a[0];
    }
};
}
