// Building blocks for ROAR. Plain C++, no JUCE.
#pragma once
#include <cmath>
#include <vector>
#include <algorithm>
#include <complex>
#include <cstdint>
#include <atomic>
#if defined(__SSE2__) || defined(_M_X64)
 #include <xmmintrin.h>
#endif

namespace roar
{
constexpr float pi = 3.14159265358979f;
inline float clamp (float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float clamp01 (float v) { return clamp (v, 0.f, 1.f); }
inline float smooth (float a, float b, float v) { const float t = clamp01 ((v - a) / (b - a)); return t * t * (3.f - 2.f * t); }
inline float toGain (float db) { return std::exp (db * .1151292546f); }
inline float toDb (float g) { return 8.685889638f * std::log (std::max (g, 1e-7f)); }
inline float powDb (float p) { return 4.342944819f * std::log (std::max (p, 1e-14f)); }
inline float coef (float seconds, float rate) { return seconds <= 0.f ? 1.f : 1.f - std::exp (-1.f / (seconds * rate)); }   // one-pole step
inline float softTanh (float x) { x = clamp (x, -3.f, 3.f); const float q = x * x; return x * (27.f + q) / (27.f + 9.f * q); }

inline float dot (const float* a, const float* b, int n)
{
    float s = 0; int i = 0;
   #if defined(__SSE2__) || defined(_M_X64)
    __m128 v = _mm_setzero_ps(); for (; i + 4 <= n; i += 4) v = _mm_add_ps (v, _mm_mul_ps (_mm_loadu_ps (a + i), _mm_loadu_ps (b + i)));
    alignas (16) float t[4]; _mm_store_ps (t, v); s = t[0] + t[1] + t[2] + t[3];
   #endif
    for (; i < n; ++i) s += a[i] * b[i];
    return s;
}

struct Rng
{
    uint32_t s = 1;
    float uni() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float (s >> 8) / 16777216.f; }
    float bi() { return uni() * 2.f - 1.f; }
    float gauss() { return clamp ((uni() + uni() + uni() + uni() + uni() + uni() - 3.f) * 1.4142f, -2.2f, 2.2f); }
};

// Zero-delay state-variable filter: safe to sweep while audio runs through it
struct Svf
{
    enum Type { lp, hp, bell, loShelf, hiShelf, bp };
    float a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0, z1[2] {}, z2[2] {};
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    void set (Type t, float fs, float f, float q, float db = 0.f)
    {
        f = clamp (f, 10.f, fs * .47f);
        float g = std::tan (pi * f / fs), k = 1.f / q; const float A = toGain (db * .5f);
        switch (t)
        {
            case lp: m0 = 0; m1 = 0; m2 = 1; break;
            case hp: m0 = 1; m1 = -k; m2 = -1; break;
            case bp: m0 = 0; m1 = k; m2 = 0; break;
            case bell: k = 1.f / (q * A); m0 = 1; m1 = k * (A * A - 1.f); m2 = 0; break;
            case loShelf: g /= std::sqrt (A); m0 = 1; m1 = k * (A - 1.f); m2 = A * A - 1.f; break;
            case hiShelf: g *= std::sqrt (A); m0 = A * A; m1 = k * (1.f - A) * A; m2 = 1.f - A * A; break;
        }
        a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline float tick (float x, int c)
    {
        const float v3 = x - z2[c], v1 = a1 * z1[c] + a2 * v3, v2 = z2[c] + a2 * z1[c] + a3 * v3;
        z1[c] = 2.f * v1 - z1[c]; z2[c] = 2.f * v2 - z2[c];
        return m0 * x + m1 * v1 + m2 * v2;
    }
    inline void both (float* x)                                                 // left and right together
    {
       #if defined(__SSE2__) || defined(_M_X64)
        const __m128 o = _mm_setzero_ps(), in = _mm_loadl_pi (o, (const __m64*) x), s1 = _mm_loadl_pi (o, (const __m64*) z1), s2 = _mm_loadl_pi (o, (const __m64*) z2), A2 = _mm_set1_ps (a2);
        const __m128 v3 = _mm_sub_ps (in, s2), v1 = _mm_add_ps (_mm_mul_ps (_mm_set1_ps (a1), s1), _mm_mul_ps (A2, v3)), v2 = _mm_add_ps (s2, _mm_add_ps (_mm_mul_ps (A2, s1), _mm_mul_ps (_mm_set1_ps (a3), v3)));
        _mm_storel_pi ((__m64*) z1, _mm_sub_ps (_mm_add_ps (v1, v1), s1)); _mm_storel_pi ((__m64*) z2, _mm_sub_ps (_mm_add_ps (v2, v2), s2));
        _mm_storel_pi ((__m64*) x, _mm_add_ps (_mm_mul_ps (_mm_set1_ps (m0), in), _mm_add_ps (_mm_mul_ps (_mm_set1_ps (m1), v1), _mm_mul_ps (_mm_set1_ps (m2), v2))));
       #else
        x[0] = tick (x[0], 0); x[1] = tick (x[1], 1);
       #endif
    }
};

struct Delay
{
    std::vector<float> b; int mask = 0, w = 0;
    void prepare (int maxLen) { int n = 1; while (n < maxLen + 4) n <<= 1; b.assign ((size_t) n, 0.f); mask = n - 1; w = 0; }
    void clear() { std::fill (b.begin(), b.end(), 0.f); }
    inline void push (float x) { w = (w + 1) & mask; b[(size_t) w] = x; }
    inline float get (int d) const { return b[(size_t) ((w - d) & mask)]; }     // 0 = newest
};

// Linear-phase half-band pair, so the Mix knob never combs against the dry voice
struct HalfBand
{
    int half = 0;                                                               // group delay at the high rate, odd
    std::vector<float> h, up, dnE, dnO; int uw = 0, dw = 0, n = 0;
    void design (int groupDelay, float beta)
    {
        half = groupDelay; n = (half + 1);                                      // non-zero odd-offset taps
        h.assign ((size_t) n, 0.f);
        auto i0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        double sum = 0;
        for (int i = 0; i < n; ++i)
        {
            const double m = -half + 2 * i, r = m / (half + 1.0);
            const double v = std::sin (3.14159265358979 * m * .5) / (3.14159265358979 * m) * i0 (beta * std::sqrt (std::max (0.0, 1 - r * r))) / i0 (beta);
            h[(size_t) i] = (float) v; sum += v;
        }
        for (auto& v : h) v *= (float) (.5 / sum);
        reset();
    }
    void reset() { up.assign ((size_t) n * 2, 0.f); dnE = up; dnO = up; uw = dw = 0; }
    inline void upsample (float x, float& a, float& b)
    {
        uw = uw == 0 ? n - 1 : uw - 1; up[(size_t) uw] = up[(size_t) (uw + n)] = x;
        const float* p = up.data() + uw; const float s = dot (p, h.data(), n);
        a = 2.f * s; b = p[(half - 1) / 2];
    }
    inline float downsample (float a, float b)
    {
        dw = dw == 0 ? n - 1 : dw - 1; dnE[(size_t) dw] = dnE[(size_t) (dw + n)] = a; dnO[(size_t) dw] = dnO[(size_t) (dw + n)] = b;
        const float* p = dnE.data() + dw; const float s = dot (p, h.data(), n);
        return s + .5f * dnO[(size_t) (dw + (half + 1) / 2)];
    }
};

// Radix-2 FFT. Twiddles are laid out stage by stage, so two butterflies go through at once on any 64-bit PC.
struct Fft
{
    int n = 0; std::vector<int> rev; std::vector<float> wr, wi;                 // per butterfly: (cos, cos) and (-sin, sin)
    void prepare (int size)
    {
        n = size; rev.resize ((size_t) n);
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
        wr.clear(); wi.clear();
        for (int h = 2; h < n; h <<= 1)
            for (int j = 0; j < h; ++j)
            {
                const double a = -3.14159265358979323846 * j / h; const float c = (float) std::cos (a), s = (float) std::sin (a);
                wr.push_back (c); wr.push_back (c); wi.push_back (-s); wi.push_back (s);
            }
    }
    void run (std::complex<float>* x, bool inverse) const
    {
        for (int i = 0; i < n; ++i) if (rev[(size_t) i] > i) std::swap (x[i], x[rev[(size_t) i]]);
        float* f = reinterpret_cast<float*> (x);                                // std::complex is two floats, by the standard
        for (int i = 0; i < 2 * n; i += 4)                                      // first stage: no twiddle
        {
            const float ar = f[i], ai = f[i + 1], br = f[i + 2], bi = f[i + 3];
            f[i] = ar + br; f[i + 1] = ai + bi; f[i + 2] = ar - br; f[i + 3] = ai - bi;
        }
        const float sign = inverse ? -1.f : 1.f;
        for (int h = 2, at = 0; h < n; at += 2 * h, h <<= 1)
            for (int i = 0; i < n; i += 2 * h)
            {
                float* a = f + 2 * i; float* b = a + 2 * h; const float* c = wr.data() + at; const float* s = wi.data() + at;
               #if defined(__SSE2__) || defined(_M_X64)
                const __m128 g = _mm_set1_ps (sign);
                for (int j = 0; j < 2 * h; j += 4)
                {
                    const __m128 vb = _mm_loadu_ps (b + j), va = _mm_loadu_ps (a + j);
                    const __m128 t = _mm_add_ps (_mm_mul_ps (vb, _mm_loadu_ps (c + j)), _mm_mul_ps (_mm_shuffle_ps (vb, vb, _MM_SHUFFLE (2, 3, 0, 1)), _mm_mul_ps (g, _mm_loadu_ps (s + j))));
                    _mm_storeu_ps (a + j, _mm_add_ps (va, t)); _mm_storeu_ps (b + j, _mm_sub_ps (va, t));
                }
               #else
                for (int j = 0; j < 2 * h; j += 2)
                {
                    const float re = b[j] * c[j] + b[j + 1] * sign * s[j], im = b[j + 1] * c[j + 1] + b[j] * sign * s[j + 1], ar = a[j], ai = a[j + 1];
                    a[j] = ar + re; a[j + 1] = ai + im; b[j] = ar - re; b[j + 1] = ai - im;
                }
               #endif
            }
    }
};
}
