#pragma once
// ToneKitty's own runner for Neural Amp Modeler networks. Same maths as NAM's "A1" WaveNet (two stacks of dilated convolutions, tanh, 1x1 mixes, summed
// skip outputs) but laid out for one job: short blocks, no allocation, everything in vector-width rows. Also runs the GuitarML LSTM captures, including
// the ones that learned their gain knob, and keeps those correct at 48 kHz by reading the recurrent state a fractional sample back.
#include "Dsp.h"
#include <cstdint>
#include <memory>
#include <string>
#if defined(__AVX2__)
 #include <immintrin.h>
#endif
namespace tk {
#if defined(__GNUC__) || defined(__clang__)
 #define TK_IVDEP _Pragma("GCC ivdep")
 #define TK_INLINE inline __attribute__((always_inline))
#else
 #define TK_IVDEP __pragma(loop(ivdep))
 #define TK_INLINE __forceinline
#endif
TK_INLINE float tanhA (float x) { x = std::min (7.9f, std::max (-7.9f, x)); const float x2 = x * x; const float p = x * (0.00489352455891786f + x2 * (0.000637261928875436f + x2 * (1.48572235717979e-5f + x2 * (5.12229709037114e-8f + x2 * (-8.60467152213735e-11f + x2 * (2.00018790482477e-13f + x2 * -2.76076847742355e-16f)))))); const float q = 0.00489352518554385f + x2 * (0.00226843463243900f + x2 * (0.000118534705686654f + x2 * 1.19825839466702e-6f)); return p / q; }
// eight floats at a time
#if defined(__AVX2__)
using V = __m256; TK_INLINE V load (const float* p) { return _mm256_loadu_ps (p); } TK_INLINE void store (float* p, V v) { _mm256_storeu_ps (p, v); } TK_INLINE V set1 (float x) { return _mm256_set1_ps (x); } TK_INLINE V add (V a, V b) { return _mm256_add_ps (a, b); } TK_INLINE V madd (V a, V b, V c) { return _mm256_fmadd_ps (a, b, c); }
TK_INLINE V tanhV (V x) { x = _mm256_min_ps (set1 (7.9f), _mm256_max_ps (set1 (-7.9f), x)); const V y = _mm256_mul_ps (x, x); V p = set1 (-2.76076847742355e-16f); for (float c : { 2.00018790482477e-13f, -8.60467152213735e-11f, 5.12229709037114e-8f, 1.48572235717979e-5f, 6.37261928875436e-4f, 4.89352455891786e-3f }) p = madd (p, y, set1 (c)); V q = set1 (1.19825839466702e-6f); for (float c : { 1.18534705686654e-4f, 2.26843463243900e-3f, 4.89352518554385e-3f }) q = madd (q, y, set1 (c)); return _mm256_div_ps (_mm256_mul_ps (x, p), q); }
#else
struct V { float v[8]; }; TK_INLINE V load (const float* p) { V r; std::memcpy (r.v, p, 32); return r; } TK_INLINE void store (float* p, V v) { std::memcpy (p, v.v, 32); } TK_INLINE V set1 (float x) { V r; for (auto& q : r.v) q = x; return r; } TK_INLINE V add (V a, V b) { for (int i = 0; i < 8; ++i) a.v[i] += b.v[i]; return a; } TK_INLINE V madd (V a, V b, V c) { for (int i = 0; i < 8; ++i) c.v[i] += a.v[i] * b.v[i]; return c; } TK_INLINE V tanhV (V x) { for (auto& q : x.v) q = tanhA (q); return x; }
#endif
struct Net { virtual ~Net() = default; virtual void reset() = 0; virtual void run (const float* in, float* out, int n) = 0; virtual void knob (float) {} virtual int memory() const { return 4096; } };

template <int C> class WaveStack { // one array of layers, C channels (padded up to a multiple of 8)
public:
    static constexpr int B = 32;
    struct Layer { int dil = 1, ks = 3, len = 0, w = 0; std::vector<float> conv, bias, mix, one, oneB, hist; };
    std::vector<Layer> L; std::vector<float> re; int inCh = 1, headOut = 1; std::vector<float> hw, hb; alignas (64) float x[B * C], z[B * C], head[B * C];
    void read (const float*& p, int ch, int in, int hOut, bool hBias, int ks, const std::vector<int>& dil) {
        inCh = in; headOut = hOut; re.assign ((size_t) (in * C), 0); for (int o = 0; o < ch; ++o) for (int i = 0; i < in; ++i) re[(size_t) (i * C + o)] = *p++;
        for (int d : dil) { Layer l; l.dil = d; l.ks = ks; l.conv.assign ((size_t) (ks * C * C), 0); l.bias.assign (C, 0); l.mix.assign (C, 0); l.one.assign (C * C, 0); l.oneB.assign (C, 0); for (int o = 0; o < ch; ++o) for (int i = 0; i < ch; ++i) for (int k = 0; k < ks; ++k) l.conv[(size_t) ((k * C + i) * C + o)] = *p++; for (int o = 0; o < ch; ++o) l.bias[(size_t) o] = *p++; for (int o = 0; o < ch; ++o) l.mix[(size_t) o] = *p++; for (int o = 0; o < ch; ++o) for (int i = 0; i < ch; ++i) l.one[(size_t) (i * C + o)] = *p++; for (int o = 0; o < ch; ++o) l.oneB[(size_t) o] = *p++;
            const int need = (ks - 1) * d + B; l.len = 64; while (l.len < need * 2 + B) l.len *= 2; l.hist.assign ((size_t) (l.len * C), 0); l.w = (ks - 1) * d; L.push_back (std::move (l)); }
        hw.assign ((size_t) (hOut * C), 0); hb.assign ((size_t) hOut, 0); for (int o = 0; o < hOut; ++o) for (int i = 0; i < ch; ++i) hw[(size_t) (o * C + i)] = *p++; if (hBias) for (int o = 0; o < hOut; ++o) hb[(size_t) o] = *p++; }
    void reset() { for (auto& l : L) { std::fill (l.hist.begin(), l.hist.end(), 0.0f); l.w = (l.ks - 1) * l.dil; } }
    // in: n rows of `stride` channels; cond: the dry signal; headIn: skip sum handed over by the stack before (or null)
    void run (const float* in, int stride, const float* cond, const float* headIn, int hStride, int n) {
        for (int t = 0; t < n; ++t) { float* o = x + t * C; TK_IVDEP for (int c = 0; c < C; ++c) o[c] = 0; for (int i = 0; i < inCh; ++i) { const float v = in[t * stride + i]; const float* r = &re[(size_t) (i * C)]; TK_IVDEP for (int c = 0; c < C; ++c) o[c] += v * r[c]; } float* h = head + t * C; if (headIn) { TK_IVDEP for (int c = 0; c < C; ++c) h[c] = c < hStride ? headIn[t * hStride + c] : 0.0f; } else TK_IVDEP for (int c = 0; c < C; ++c) h[c] = 0; }
        for (auto& l : L) {
            const int back = (l.ks - 1) * l.dil; if (l.w + n > l.len) { std::memmove (l.hist.data(), l.hist.data() + (size_t) ((l.w - back) * C), sizeof (float) * (size_t) (back * C)); l.w = back; }
            float* const h0 = l.hist.data() + (size_t) (l.w * C); std::memcpy (h0, x, sizeof (float) * (size_t) (n * C)); const float* W = l.conv.data(); const float* O = l.one.data();
            alignas (64) float a[B * C]; int t = 0; constexpr int F = C == 8 ? 8 : C == 16 ? 4 : 2;
            for (; t + F <= n; t += F) conv<F> (l, h0, cond, a, t, W); for (; t < n; ++t) conv<1> (l, h0, cond, a, t, W);
            for (int q = 0; q < n * C; q += 8) { const V v = tanhV (load (a + q)); store (a + q, v); store (head + q, add (load (head + q), v)); }
            for (t = 0; t + F <= n; t += F) one<F> (l, a, t, O); for (; t < n; ++t) one<1> (l, a, t, O);
            l.w += n; } }
    template <int F> TK_INLINE void conv (const Layer& l, const float* h0, const float* cond, float* a, int t, const float* W) {
        V acc[F][C / 8]; for (int f = 0; f < F; ++f) for (int r = 0; r < C / 8; ++r) acc[f][r] = madd (set1 (cond[t + f]), load (&l.mix[(size_t) (r * 8)]), load (&l.bias[(size_t) (r * 8)]));
        for (int k = 0; k < l.ks; ++k) { const float* s = h0 + (t - (l.ks - 1 - k) * l.dil) * C; const float* w = W + k * C * C; for (int i = 0; i < C; ++i, w += C) { V ww[C / 8]; for (int r = 0; r < C / 8; ++r) ww[r] = load (w + r * 8); for (int f = 0; f < F; ++f) { const V v = set1 (s[f * C + i]); for (int r = 0; r < C / 8; ++r) acc[f][r] = madd (v, ww[r], acc[f][r]); } } }
        for (int f = 0; f < F; ++f) for (int r = 0; r < C / 8; ++r) store (a + (t + f) * C + r * 8, acc[f][r]); }
    template <int F> TK_INLINE void one (const Layer& l, const float* a, int t, const float* w) {
        V acc[F][C / 8]; for (int f = 0; f < F; ++f) for (int r = 0; r < C / 8; ++r) acc[f][r] = add (load (x + (t + f) * C + r * 8), load (&l.oneB[(size_t) (r * 8)]));
        for (int i = 0; i < C; ++i, w += C) { V ww[C / 8]; for (int r = 0; r < C / 8; ++r) ww[r] = load (w + r * 8); for (int f = 0; f < F; ++f) { const V v = set1 (a[(t + f) * C + i]); for (int r = 0; r < C / 8; ++r) acc[f][r] = madd (v, ww[r], acc[f][r]); } }
        for (int f = 0; f < F; ++f) for (int r = 0; r < C / 8; ++r) store (x + (t + f) * C + r * 8, acc[f][r]); }
    void heads (float* out, int stride, int n) const { for (int t = 0; t < n; ++t) for (int o = 0; o < headOut; ++o) { float s = hb[(size_t) o]; const float* w = &hw[(size_t) (o * C)]; const float* h = head + t * C; for (int c = 0; c < C; ++c) s += h[c] * w[c]; out[t * stride + o] = s; } }
};
template <int C1, int C2> class WaveA1 : public Net { // both stacks
public:
    WaveStack<C1> a; WaveStack<C2> b; float scale = .02f; int mem = 4096; alignas (64) float mid[32 * 64];
    void reset() override { a.reset(); b.reset(); } int memory() const override { return mem; }
    void run (const float* in, float* out, int n) override { for (int p = 0; p < n;) { const int m = std::min (32, n - p); a.run (in + p, 1, in + p, nullptr, 0, m); a.heads (mid, a.headOut, m); b.run (a.x, C1, in + p, mid, a.headOut, m); float o[32]; b.heads (o, 1, m); for (int i = 0; i < m; ++i) out[p + i] = o[i] * scale; p += m; } }
};
template <int H> class Lstm : public Net { // single layer, optional knob input, optional dry skip
public:
    std::vector<float> wi, wk, wh, b, lin; float linB = 0, kv = .5f; bool skip = true, hasK = false; float ratio = 48000.0f / 44100.0f; alignas (32) float h1[H] {}, h2[H] {}, c1[H] {}, c2[H] {}; int W = 0;
    void reset() override { for (auto* v : { h1, h2, c1, c2 }) std::fill (v, v + H, 0.0f); } void knob (float k) override { kv = k; } int memory() const override { return 6000; }
    static TK_INLINE float sg (float x) { return .5f + .5f * tanhA (.5f * x); }
    void run (const float* in, float* out, int n) override { const float f = ratio - 1; // state from 1.088 samples ago at 48k is where the network expects its last step
        for (int t = 0; t < n; ++t) { alignas (32) float g[4 * H], hp[H], cp[H]; TK_IVDEP for (int i = 0; i < H; ++i) { hp[i] = h1[i] + f * (h2[i] - h1[i]); cp[i] = c1[i] + f * (c2[i] - c1[i]); } const float x = in[t]; if (hasK) { const float k = kv; TK_IVDEP for (int i = 0; i < 4 * H; ++i) g[i] = b[(size_t) i] + x * wi[(size_t) i] + k * wk[(size_t) i]; } else TK_IVDEP for (int i = 0; i < 4 * H; ++i) g[i] = b[(size_t) i] + x * wi[(size_t) i];
            { constexpr int R = 4 * H / 8; V acc[R]; for (int r = 0; r < R; ++r) acc[r] = load (g + r * 8); for (int j = 0; j < H; ++j) { const V v = set1 (hp[j]); const float* w = &wh[(size_t) (j * 4 * H)]; for (int r = 0; r < R; ++r) acc[r] = madd (v, load (w + r * 8), acc[r]); } for (int r = 0; r < R; ++r) store (g + r * 8, acc[r]); }
            float y = linB; TK_IVDEP for (int i = 0; i < H; ++i) { h2[i] = h1[i]; c2[i] = c1[i]; c1[i] = sg (g[H + i]) * cp[i] + sg (g[i]) * tanhA (g[2 * H + i]); h1[i] = sg (g[3 * H + i]) * tanhA (c1[i]); } for (int i = 0; i < H; ++i) y += h1[i] * lin[(size_t) i]; out[t] = y + (skip ? x : 0.0f); } }
};
// Blob: magic, kind, then ints and half-precision weights as written by tools/nets.py (half the size, still ~70 dB below anything you could hear)
inline float half (uint16_t h) { const uint32_t s = (uint32_t) (h & 0x8000) << 16; uint32_t e = (h >> 10) & 31, m = h & 1023; uint32_t o; if (e == 0) { if (m == 0) o = s; else { e = 113; while (! (m & 1024)) { m <<= 1; --e; } o = s | (e << 23) | ((m & 1023) << 13); } } else if (e == 31) o = s | 0x7f800000 | (m << 13); else o = s | ((e + 112) << 23) | (m << 13); float f; std::memcpy (&f, &o, 4); return f; }
inline std::vector<float> halves (const void* p, size_t bytes) { std::vector<float> v (bytes / 2); const auto* q = (const char*) p; for (size_t i = 0; i < v.size(); ++i) { uint16_t h; std::memcpy (&h, q + 2 * i, 2); v[i] = half (h); } v.resize (v.size() + 64, 0.0f); return v; }
inline std::unique_ptr<Net> makeNet (const void* data, size_t bytes) {
    const auto* i = (const int32_t*) data; if (bytes < 32 || i[0] != 0x544b4e31) return {};
    if (i[1] == 1) { const int c1 = i[2], c2 = i[3], n1 = i[4], n2 = i[5], ks = i[6], h1 = i[7]; const int b1 = i[8], b2 = i[9]; const int32_t* q = i + 10; std::vector<int> d1 (q, q + n1), d2 (q + n1, q + n1 + n2); const auto wts = halves (q + n1 + n2, bytes - (size_t) (10 + n1 + n2) * 4); const float* p = wts.data();
        const auto go = [&] (auto net) -> std::unique_ptr<Net> { net->a.read (p, c1, 1, h1, b1 != 0, ks, d1); net->b.read (p, c2, c1, 1, b2 != 0, ks, d2); net->scale = *p; int m = 1; for (int d : d1) m += (ks - 1) * d; for (int d : d2) m += (ks - 1) * d; net->mem = m; return net; };
        const int p1 = (c1 + 7) / 8 * 8, p2 = (c2 + 7) / 8 * 8; if (p2 > 8) { if (p1 <= 32) return go (std::make_unique<WaveA1<32, 16>>()); return {}; } if (p1 == 8) return go (std::make_unique<WaveA1<8, 8>>()); if (p1 == 16) return go (std::make_unique<WaveA1<16, 8>>()); if (p1 == 24) return go (std::make_unique<WaveA1<24, 8>>()); if (p1 == 32) return go (std::make_unique<WaveA1<32, 8>>()); return {}; }
    if (i[1] == 2) { const int H = i[2], in = i[3], sk = i[4]; const auto wts = halves (i + 8, bytes - 32); const float* p = wts.data(); const auto go = [&] (auto net) -> std::unique_ptr<Net> { const size_t h = (size_t) H; net->hasK = in == 2; net->skip = sk != 0; net->wi.assign (p, p + 4 * h); p += 4 * h; if (in == 2) { net->wk.assign (p, p + 4 * h); p += 4 * h; } net->wh.assign (p, p + 4 * h * h); p += 4 * h * h; net->b.assign (p, p + 4 * h); p += 4 * h; net->lin.assign (p, p + h); p += h; net->linB = *p; return net; };
        if (H == 40) return go (std::make_unique<Lstm<40>>()); if (H == 20) return go (std::make_unique<Lstm<20>>()); if (H == 32) return go (std::make_unique<Lstm<32>>()); if (H == 16) return go (std::make_unique<Lstm<16>>()); return {}; }
    return {};
}
}
