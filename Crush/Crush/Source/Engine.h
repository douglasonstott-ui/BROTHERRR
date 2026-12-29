// Brother - audio engine. Plain C++17 (no JUCE) so it can be tested on its own.
// The "models" are original approximations inspired by the character of classic
// hardware. They are not measured emulations.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#if defined(_M_X64) || defined(__x86_64__)
 #include <emmintrin.h>
 #define CRUSH_SSE2 1
#endif

namespace brother {

constexpr double kPi = 3.14159265358979323846;
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double gainToDb(double g)  { return 20.0 * std::log10(std::max(g, 1.0e-9)); }
inline double timeCoef(double ms, double sr) { return std::exp(-1.0 / (std::max(ms, 0.001) * 0.001 * sr)); }

// Windowed-sinc low-pass prototype used by the oversampler and true-peak detector.
inline double blackman(double x) { return 0.42 - 0.5 * std::cos(2 * kPi * x) + 0.08 * std::cos(4 * kPi * x); }
inline double sinc(double x) { return std::abs(x) < 1e-12 ? 1.0 : std::sin(kPi * x) / (kPi * x); }

// Filter sum, several taps at once (n is a multiple of 8).
inline double dot(const double* a, const double* b, int n) {
#if CRUSH_SSE2
    __m128d s0 = _mm_setzero_pd(), s1 = s0, s2 = s0, s3 = s0;
    for (int i = 0; i < n; i += 8) {
        s0 = _mm_add_pd(s0, _mm_mul_pd(_mm_loadu_pd(a + i),     _mm_loadu_pd(b + i)));
        s1 = _mm_add_pd(s1, _mm_mul_pd(_mm_loadu_pd(a + i + 2), _mm_loadu_pd(b + i + 2)));
        s2 = _mm_add_pd(s2, _mm_mul_pd(_mm_loadu_pd(a + i + 4), _mm_loadu_pd(b + i + 4)));
        s3 = _mm_add_pd(s3, _mm_mul_pd(_mm_loadu_pd(a + i + 6), _mm_loadu_pd(b + i + 6)));
    }
    const __m128d s = _mm_add_pd(_mm_add_pd(s0, s1), _mm_add_pd(s2, s3));
    return _mm_cvtsd_f64(_mm_add_sd(s, _mm_unpackhi_pd(s, s)));
#else
    double s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    for (int i = 0; i < n; i += 4) { s0 += a[i] * b[i]; s1 += a[i+1] * b[i+1]; s2 += a[i+2] * b[i+2]; s3 += a[i+3] * b[i+3]; }
    return (s0 + s1) + (s2 + s3);
#endif
}

// 10 * log10(x) for x > 0, within a thousandth of a dB, at a fraction of the cost.
inline double fastDb(double x) {
    std::uint64_t bits; std::memcpy(&bits, &x, sizeof bits);
    const int e = (int) ((bits >> 52) & 0x7ff) - 1023;
    bits = (bits & 0x000fffffffffffffULL) | 0x3ff0000000000000ULL;
    double m; std::memcpy(&m, &bits, sizeof m);
    const double t = (m - 1.0) / (m + 1.0), t2 = t * t;
    return 3.0102999566398120 * e + 8.6858896380650366 * t * (1.0 + t2 * (1.0 / 3.0 + t2 * (0.2 + t2 / 7.0)));
}

// dB to gain that only recalculates when the number actually changes.
struct DbGain {
    double db = 0, gain = 1;
    double operator()(double d) { if (d != db) { db = d; gain = std::exp(d * 0.11512925464970228); } return gain; }
};

// ---------------------------------------------------------------- state variable filter (Cytomic form)
enum class FilterType { Bell = 0, LowShelf, HighShelf, LowCut, HighCut, Notch };

struct SvfCoefs {
    double g = 0.1, k = 1, m0 = 1, m1 = 0, m2 = 0, a1 = 0, a2 = 0, a3 = 0;
    static SvfCoefs make(FilterType t, double freq, double q, double db, double sr) {
        SvfCoefs c;
        const double A = std::pow(10.0, db / 40.0);
        const double w = std::tan(kPi * std::clamp(freq, 10.0, sr * 0.49) / sr);
        q = std::max(q, 0.05);
        c.g = w; c.k = 1.0 / q;
        switch (t) {
            case FilterType::Bell:      c.k = 1.0 / (q * A); c.m1 = c.k * (A * A - 1); break;
            case FilterType::LowShelf:  c.g = w / std::sqrt(A); c.m1 = c.k * (A - 1); c.m2 = A * A - 1; break;
            case FilterType::HighShelf: c.g = w * std::sqrt(A); c.m0 = A * A; c.m1 = c.k * (1 - A) * A; c.m2 = 1 - A * A; break;
            case FilterType::LowCut:    c.m1 = -c.k; c.m2 = -1; break;
            case FilterType::HighCut:   c.m0 = 0; c.m2 = 1; break;
            case FilterType::Notch:     c.m1 = -c.k; break;
        }
        c.a1 = 1.0 / (1.0 + c.g * (c.g + c.k)); c.a2 = c.g * c.a1; c.a3 = c.g * c.a2;
        return c;
    }
    // Magnitude in dB, used to draw the EQ curve.
    double magnitudeDb(double freq, double sr) const {
        const double s = std::tan(kPi * std::min(freq, sr * 0.499) / sr) / g; // imag axis
        const double dr = 1 - s * s, di = k * s;
        const double nr = m0 * dr + m2, ni = m0 * di + m1 * s;
        return 10.0 * std::log10(std::max((nr * nr + ni * ni) / (dr * dr + di * di), 1e-12));
    }
};

struct Svf {
    double ic1 = 0, ic2 = 0;
    void reset() { ic1 = ic2 = 0; }
    double process(double x, const SvfCoefs& c) {
        const double v3 = x - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }
};

// Two channels through the same filter at once: about half the work of doing them one after the other.
struct Svf2 {
#if CRUSH_SSE2
    __m128d ic1 = _mm_setzero_pd(), ic2 = _mm_setzero_pd();
    void reset() { ic1 = ic2 = _mm_setzero_pd(); }
    void process(double& l, double& r, const SvfCoefs& c) {
        const __m128d x = _mm_set_pd(r, l);
        const __m128d a2 = _mm_set1_pd(c.a2);
        const __m128d v3 = _mm_sub_pd(x, ic2);
        const __m128d v1 = _mm_add_pd(_mm_mul_pd(_mm_set1_pd(c.a1), ic1), _mm_mul_pd(a2, v3));
        const __m128d v2 = _mm_add_pd(ic2, _mm_add_pd(_mm_mul_pd(a2, ic1), _mm_mul_pd(_mm_set1_pd(c.a3), v3)));
        ic1 = _mm_sub_pd(_mm_add_pd(v1, v1), ic1); ic2 = _mm_sub_pd(_mm_add_pd(v2, v2), ic2);
        const __m128d y = _mm_add_pd(_mm_mul_pd(_mm_set1_pd(c.m0), x),
                                     _mm_add_pd(_mm_mul_pd(_mm_set1_pd(c.m1), v1), _mm_mul_pd(_mm_set1_pd(c.m2), v2)));
        l = _mm_cvtsd_f64(y); r = _mm_cvtsd_f64(_mm_unpackhi_pd(y, y));
    }
#else
    Svf a, b;
    void reset() { a.reset(); b.reset(); }
    void process(double& l, double& r, const SvfCoefs& c) { l = a.process(l, c); r = b.process(r, c); }
#endif
};

// ---------------------------------------------------------------- soft saturation curve
// z / sqrt(1 + a z^2) bends like tanh (a = 2/3 matches it closely) but needs only a square root, and
// the average between two points has an exact form, (z0 + z1) / (r0 + r1), which keeps aliasing down.
constexpr double kSoft = 2.0 / 3.0;
inline double softR(double z, double a = kSoft) { return std::sqrt(1.0 + a * z * z); }
inline double softCurve(double z, double a = kSoft) { return z / softR(z, a); }
inline double softSlope(double z, double a = kSoft) { const double r = softR(z, a); return 1.0 / (r * r * r); }

// ---------------------------------------------------------------- 2x oversampled saturation
// Half-band filters: half the taps are zero, so this is cheap. Delay is exactly kLatency samples.
class Saturator {
public:
    static constexpr int kLatency = 32;

    Saturator() {
        auto bessel = [](double x) { double s = 1, t = 1; for (int k = 1; k < 24; ++k) { t *= x / (2 * k); s += t * t; } return s; };
        double sum = 0;
        for (int i = 0; i < kHalf; ++i) {
            const double t = 2 * i + 1 - kHalf;               // odd offsets from the centre
            const double e = t / kLatency;
            h[(size_t) i] = sinc(t * 0.5) * bessel(6.0 * std::sqrt(std::max(0.0, 1.0 - e * e))) / bessel(6.0);
            sum += h[(size_t) i];
        }
        for (auto& v : h) v /= sum;
        reset();
    }
    void reset() { in.fill(0); odd.fill(0); even.fill(0); clean.fill(0); soft.reset(); cross = power = 0; pos = 0; dcX = dcY = last = adaa = 0; zLast = 0; rLast = 1; cAmount = -1; }

    // amount 0..1, asym adds even harmonics (tube-like). ref is the level that keeps its volume
    // as drive goes up: 1.0 gets louder (good before a limiter), lower values stay level-matched.
    template <class Shape>
    double processWith(double x, Shape shape) {
        in[(size_t) pos] = in[(size_t) (pos + kHalf)] = x;
        const double* w = in.data() + pos + 1;                 // oldest .. newest
        const double mid = dot(h.data(), w, kHalf);
        const double a = shape(w[kHalf / 2 - 1]);              // the two 2x-rate samples, in time order
        const double b = shape(mid);
        even[(size_t) pos] = a;                                // delayed to meet the filtered branch
        odd[(size_t) pos] = odd[(size_t) (pos + kHalf)] = b;
        const double* o = odd.data() + pos + 1;
        const double f = dot(h.data(), o, kHalf);
        const double now = 0.5 * (even[(size_t) ((pos + kHalf - (kHalf / 2 - 1)) % kHalf)] + f);
        const double out = last; last = now;                   // pad to a whole number of samples
        pos = (pos + 1) % kHalf;
        return out;
    }

    // Keeps the history current without filtering, for a saturator whose output is not being used.
    void idle(double x) {
        in[(size_t) pos] = in[(size_t) (pos + kHalf)] = x;
        even[(size_t) pos] = x;
        odd[(size_t) pos] = odd[(size_t) (pos + kHalf)] = x;
        last = adaa = x;
        pos = (pos + 1) % kHalf;
    }

    double process(double x, double amount, double asym, double ref = 1.0) {
        const double dry = clean[(size_t) pos];                // the input, exactly kLatency samples ago
        clean[(size_t) pos] = x;
        const bool active = amount > 1.0e-4;
        if (active && (amount != cAmount || asym != cAsym || ref != cRef)) {
            cAmount = amount; cAsym = asym; cRef = ref;
            cDrive = 5.5 * std::pow(amount, 1.3); cBias = asym * amount * 0.45; cTb = softCurve(cBias); cSlope = softSlope(cBias);
            cNorm = ref / std::max(softCurve(cDrive * ref + cBias) - cTb, 1.0e-9);
        }
        const double drive = active ? cDrive : 0.0, bias = active ? cBias : 0.0, tb = active ? cTb : 0.0, norm = active ? cNorm : 1.0;
        const double slope = active ? cSlope : 1.0, lin = norm * drive * slope;
        const double out = processWith(x, [&](double s) {
            const double prev = adaa; adaa = s;
            if (!active) { zLast = 0; rLast = 1; return s; }
            const double z = drive * s + bias, rz = softR(z);
            const double avg = ((z + zLast) / (rz + rLast) - tb) * norm;
            zLast = z; rLast = rz;
            return lin * s + (avg - lin * 0.5 * (s + prev));   // only the harmonics are averaged: no dulling
        });
        // Like transformer iron: whatever the drive adds is rolled off at the top, so it blurs instead of fizzing.
        // g is how loud the clean note is inside the output; what is left over is the distortion.
        const double base = active ? lin : 1.0;
        cross += track * (out * dry - cross); power += track * (dry * dry - power);
        const double g = (cross + 1.0e-7 * base) / (power + 1.0e-7);
        const double warm = g * dry + soft.process(out - g * dry, softC);
        const double dc = warm - dcX + 0.9995 * dcY;           // remove offset from asymmetry
        dcX = warm; dcY = dc;
        return asym != 0.0 ? dc : warm;
    }
    void prepare(double sr) { track = 1.0 - std::exp(-1.0 / (0.02 * sr)); softC = SvfCoefs::make(FilterType::HighShelf, 6500, 0.6, -10.0, sr); reset(); }
private:
    static constexpr int kHalf = kLatency;
    Svf soft;
    double cross = 0, power = 0, track = 0.001;
    SvfCoefs softC = SvfCoefs::make(FilterType::HighShelf, 6500, 0.6, -10.0, 48000);
    std::array<double, kHalf> h {}, even {}, clean {};
    std::array<double, 2 * kHalf> in {}, odd {};
    int pos = 0;
    double dcX = 0, dcY = 0, last = 0, adaa = 0;
    double cAmount = -1, cAsym = 0, cRef = 0, cDrive = 0, cBias = 0, cTb = 0, cSlope = 1, cNorm = 1, zLast = 0, rLast = 1;
};

// Remembers the last exp() so steady settings cost nothing.
struct Coef {
    double ms = -1, value = 0;
    double operator()(double m, double sr) { if (m != ms) { ms = m; value = timeCoef(m, sr); } return value; }
};
// Glides a control to its new value to avoid zipper noise.
struct Glide {
    double v = 0; bool set = false;
    double operator()(double target) { if (!set) { v = target; set = true; } if (std::abs(target - v) < 1.0e-7) v = target; else v += 0.002 * (target - v); return v; }
};

// ---------------------------------------------------------------- compressor
enum class CompModel { Manly = 0, Hard, Chad };

// Generic controls. The plugin translates each model's own front panel into these.
struct CompParams {
    bool on = true;
    CompModel model = CompModel::Manly;
    double inDb = 0, threshold = -18, ratio = 2, attackMs = 30, releaseMs = 400, outDb = 0;
    double scFreq = 20;  int scType = 0;        // 0 high-pass, 1 low-pass, 2 band-pass, 3 presence bump
    double drive = 0.2, mix = 1, width = 1, pump = 0.5;
    bool limitMode = false, feedForward = true, autoAttack = false, autoRelease = false;
    double tiltDb = 0, tiltHz = 700;            // niveau filter
    int tone = 0;                               // +1 air and bass, -1 tape roll-off
    double clipDb = 24;                         // soft clip level, 24 = off
    bool transformer = false;
};

class Compressor {
public:
    void prepare(double s) { sr = s; for (auto& x : sat) x.prepare(s); reset(); }
    void reset() {
        for (auto& f : sc) f.reset();
        for (auto& ch : eq) for (auto& f : ch) f.reset();
        for (auto& s : sat) s.reset();
        for (auto& d : dry) d.fill(0);
        env = gr = slow = meter = fbL = fbR = smoothed = average = 0; pos = 0; count = 0;
        cWin = cSlow = cAtt = cRel = cRound = cAvg = {}; gPump = {}; gIn = gOut = gDrive = gMix = gWidth = {}; designed = false;
    }
    double gainReductionDb() const { return meter; }

    void process(double& l, double& r, const CompParams& p) {
        if (count == 0) design(p);
        count = (count + 1) % 32;
        const double rawL = l, rawR = r, in = inGain(gIn(p.inDb));
        const double xl = l * in, xr = r * in;

        const bool ff = p.feedForward;
        const double sl = sc[0].process(ff ? xl : fbL, scC), sR = sc[1].process(ff ? xr : fbR, scC);

        double knee, ratio = p.ratio, att = p.attackMs, rel = p.releaseMs, asym, power, window;
        switch (p.model) {
            case CompModel::Manly:
                knee = p.limitMode ? 8 : 18; asym = 1.0; window = 12; power = std::max(sl * sl, sR * sR);
                ratio = p.limitMode ? (gr > 12 ? 20.0 : 4.0) : 1.5 + 2.0 * std::min(gr / 9.0, 1.0);   // vari-mu: the deeper, the harder
                break;
            case CompModel::Hard:
                ratio += 1.5 * std::min(gr / 9.0, 1.0);
                knee = 8; asym = 0.6; window = 6; power = 0.5 * std::max(sl * sl, sR * sR) + 0.25 * (sl * sl + sR * sR);
                break;
            default:
                knee = 3; asym = 0.15; window = 2; power = std::max(sl * sl, sR * sR);
                break;
        }
        const double wc = cWin(window, sr);
        env = wc * env + (1 - wc) * power;
        const double over = fastDb(env + 1e-12) + 3.0 - p.threshold;

        double want = 0;
        const double slope = 1.0 - 1.0 / std::max(ratio, 1.0);
        if (over > knee / 2) want = slope * over;
        else if (over > -knee / 2) want = slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
        if (!ff) want = std::min(want * 1.6, 30.0);        // feedback loop sees its own reduction
        if (p.model == CompModel::Manly) want *= std::clamp(0.7 + over / 30.0, 0.7, 1.25);

        const double sc2 = cSlow(800, sr);
        slow = sc2 * slow + (1 - sc2) * want;
        if (p.model != CompModel::Chad) rel *= 1.0 + std::min(slow / 12.0, 0.4);
        if (p.autoAttack && want - gr > 2) att = std::max(att * 0.15, 0.3);
        if (p.autoRelease && gr - want > 2) rel *= 0.3;
        rel *= p.pump > 0.5 ? 1.0 - 0.8 * (p.pump - 0.5) : 1.0 + 1.8 * (0.5 - p.pump);     // PUMP also sets how fast it lets go
        const double c = want > gr ? cAtt(att, sr) : cRel(std::round(rel), sr);
        gr = c * gr + (1 - c) * want;
        const double round = cRound(std::min(p.attackMs * 0.5, p.model == CompModel::Chad ? 3.0 : 8.0), sr);
        smoothed = round * smoothed + (1 - round) * gr;     // no sharp corners in the gain, so heavy pumping stays smooth
        // PUMP stretches or flattens the movement around the average reduction. Halfway leaves the hardware as it is.
        average = cAvg(p.pump < 0.5 ? 400 + 2000 * (0.5 - p.pump) : 400, sr) * (average - smoothed) + smoothed;
        const double swing = p.pump <= 0.5 ? 2.0 * p.pump : 1.0 + 3.6 * (p.pump - 0.5);       // 0 .. 1 .. 2.8
        const double pumped = std::clamp(average + (smoothed - average) * gPump(swing), 0.0, 36.0);
        meter = p.on ? pumped : 0;

        const double g = std::exp(-0.11512925464970228 * pumped);
        fbL = xl * g; fbR = xr * g;
        const double drive = gDrive(p.on ? std::min(1.0, p.drive + (p.transformer ? 0.12 : 0.0)) : 0.0);
        double w[2] = { sat[0].process(fbL, drive, asym, 0.2), sat[1].process(fbR, drive, asym, 0.2) };

        const double out = outGain(gOut(p.outDb)), clip = clipGain(p.clipDb);
        for (int ch = 0; ch < 2; ++ch) {
            double v = w[ch];
            for (int i = 0; i < 4; ++i) if (use[i]) v = eq[(size_t) ch][(size_t) i].process(v, eqC[(size_t) i]);
            v *= out;
            if (p.clipDb < 23.9 && std::abs(v) > 0.6 * clip)
                v = std::copysign(clip * (0.6 + 0.4 * std::tanh((std::abs(v) / clip - 0.6) / 0.4)), v);
            w[ch] = v;
        }

        const double dl = dry[0][(size_t) pos], dr = dry[1][(size_t) pos];
        dry[0][(size_t) pos] = rawL; dry[1][(size_t) pos] = rawR;
        pos = (pos + 1) % Saturator::kLatency;

        const double mix = gMix(p.mix), width = gWidth(p.width);
        if (!p.on) { l = dl; r = dr; return; }
        l = dl + mix * (w[0] - dl);
        r = dr + mix * (w[1] - dr);
        const double m = 0.5 * (l + r), s = 0.5 * (l - r) * width;
        l = m + s; r = m - s;
    }
private:
    void design(const CompParams& p) {
        const std::array<double, 5> key { (double) p.scType, p.scFreq, p.tiltDb, p.tiltHz, (double) p.tone };
        if (designed && key == made) return;
        designed = true; made = key;
        const FilterType t = p.scType == 1 ? FilterType::HighCut : p.scType == 3 ? FilterType::Bell : FilterType::LowCut;
        scC = SvfCoefs::make(p.scType == 2 ? FilterType::Bell : t, p.scFreq, p.scType == 2 ? 0.7 : 0.707,
                             p.scType == 2 ? 12.0 : p.scType == 3 ? 6.0 : 0.0, sr);
        eqC[0] = SvfCoefs::make(FilterType::LowShelf,  p.tiltHz, 0.5, -p.tiltDb, sr);
        eqC[1] = SvfCoefs::make(FilterType::HighShelf, p.tiltHz, 0.5,  p.tiltDb, sr);
        eqC[2] = SvfCoefs::make(FilterType::LowShelf, 90, 0.6, p.tone > 0 ? 2.5 : 0.0, sr);
        eqC[3] = SvfCoefs::make(FilterType::HighShelf, p.tone < 0 ? 9000 : 12000, 0.6, p.tone > 0 ? 3.0 : -3.5, sr);
        use[0] = use[1] = std::abs(p.tiltDb) > 0.01; use[2] = p.tone > 0; use[3] = p.tone != 0;
    }
    double sr = 48000, env = 0, gr = 0, slow = 0, meter = 0, fbL = 0, fbR = 0;
    int pos = 0, count = 0;
    std::array<Svf, 2> sc;
    SvfCoefs scC;
    std::array<SvfCoefs, 4> eqC;
    std::array<bool, 4> use {};
    std::array<std::array<Svf, 4>, 2> eq;
    Coef cWin, cSlow, cAtt, cRel, cRound;
    double smoothed = 0, average = 0;
    Coef cAvg;
    DbGain inGain, outGain, clipGain;
    std::array<double, 5> made {};
    bool designed = false;
    Glide gPump;
    Glide gIn, gOut, gDrive, gMix, gWidth;
    std::array<Saturator, 2> sat;
    std::array<std::array<double, Saturator::kLatency>, 2> dry {};
};

// ---------------------------------------------------------------- 16 band EQ + tilt
constexpr int kBands = 16;
struct BandParams { bool on = false; FilterType type = FilterType::Bell; double freq = 1000, gain = 0, q = 1; };

class Equaliser {
public:
    void prepare(double s) { sr = s; reset(); }
    void reset() { for (auto& f : st) f.reset(); made = {}; count = 0; primed = false; }

    void process(double& l, double& r, const std::array<BandParams, kBands>& bands, double tiltDb) {
        if (count == 0) update(bands, tiltDb);
        count = (count + 1) % 16;
        for (int i = 0; i < kBands + 2; ++i) {
            if (!active[i]) continue;
            st[(size_t) i].process(l, r, co[(size_t) i]);
        }
    }
private:
    void update(const std::array<BandParams, kBands>& bands, double tiltDb) {
        const double a = primed ? 1.0 - timeCoef(10, sr / 16) : 1.0;
        for (int i = 0; i < kBands; ++i) {
            const auto& b = bands[(size_t) i];
            auto& s = sm[(size_t) i];
            s.freq = primed ? s.freq * std::pow(b.freq / s.freq, a) : b.freq;
            s.gain += a * (b.gain - s.gain);
            s.q += a * (b.q - s.q);
            if (b.on && !active[i]) st[i].reset();
            active[i] = b.on;
            const std::array<double, 4> key { (double) b.type, s.freq, s.q, s.gain };
            if (b.on && key != made[(size_t) i]) { made[(size_t) i] = key; co[i] = SvfCoefs::make(b.type, s.freq, s.q, s.gain, sr); }
        }
        tilt += a * (tiltDb - tilt);
        if (!primed || tilt != madeTilt) {
            madeTilt = tilt;
            co[kBands]     = SvfCoefs::make(FilterType::LowShelf,  900, 0.4, -tilt, sr);
            co[kBands + 1] = SvfCoefs::make(FilterType::HighShelf, 900, 0.4,  tilt, sr);
        }
        active[kBands] = active[kBands + 1] = true;
        primed = true;
    }
    double sr = 48000, tilt = 0;
    int count = 0;
    bool primed = false;
    std::array<SvfCoefs, kBands + 2> co {};
    std::array<Svf2, kBands + 2> st {};
    std::array<bool, kBands + 2> active {};
    std::array<BandParams, kBands> sm {};
    std::array<std::array<double, 4>, kBands> made {};
    double madeTilt = 0;
};

// ---------------------------------------------------------------- SMOOTH: resonance suppressor
// Every few milliseconds it compares each frequency of the recent audio with the average of its
// neighbourhood, finds what sticks out, and pulls each of those peaks down with its own narrow or wide
// bell filter. The audio itself only goes through the filters, so SMOOTH adds no delay at all.
class Smoother {
public:
    static constexpr int kBells = 20;

    void prepare(double s) {
        sr = s;
        N = sr <= 50000 ? 1024 : sr <= 100000 ? 2048 : 4096;
        hop = N / 4;
        win.resize((size_t) N); rev.resize((size_t) N); re.resize((size_t) N); im.resize((size_t) N);
        twr.clear(); twi.clear();                                     // twiddles, stage after stage
        for (int half = 1; half < N; half <<= 1)
            for (int j = 0; j < half; ++j) { twr.push_back(std::cos(kPi * j / half)); twi.push_back(-std::sin(kPi * j / half)); }
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5 - 0.5 * std::cos(2 * kPi * i / N);
        for (int i = 0, j = 0; i < N; ++i) {
            rev[(size_t) i] = j;
            int bit = N >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j |= bit;
        }
        for (auto* v : { &inL, &inR }) v->assign((size_t) N, 0.0);
        const size_t bins = (size_t) N / 2 + 1;
        for (auto* v : { &pw, &db, &want }) v->assign(bins, 0.0);
        sum.assign(bins + 1, 0.0);
        weight.assign(bins, 0.0); invSpan.assign(bins, 1.0); pileOf.assign(bins, 0.0); loOf.assign(bins, 0); hiOf.assign(bins, 0);
        found.reserve(bins);
        for (size_t k = 0; k < bins; ++k) {
            const double f = k * sr / N;
            weight[k] = std::clamp((f - 120.0) / 380.0, 0.0, 1.0) * std::clamp((20000.0 - f) / 3000.0, 0.0, 1.0);
            // A little extra attention where harshness piles up: around 4k, 8k and 16k.
            if (f > 3000.0) for (double c : { 4000.0, 8000.0, 16000.0 }) { const double d = std::log2(f / c) / 0.22; pileOf[k] += std::exp(-d * d); }
        }
        shapedFor = -1;
        att = std::exp(-hop / (0.006 * sr)); rel = std::exp(-hop / (0.110 * sr));
        up = std::exp(-hop / (0.012 * sr));  down = std::exp(-hop / (0.120 * sr));
        reset();
    }
    void reset() {
        for (auto* v : { &inL, &inR, &pw }) std::fill(v->begin(), v->end(), 0.0);
        for (auto& b : bells) b = {};
        pos = since = filled = tick = 0; active = false; ++frames;
    }
    static int latency() { return 0; }

    // Current cut at a given frequency in dB (positive = turned down), for the display.
    double reductionAt(double freq) const {
        double total = 0;
        for (const auto& b : bells)
            if (b.on) { const double d = 2.0 * (freq - b.freq) / b.width; total += b.cut / (1.0 + d * d); }
        return total;
    }
    unsigned frameCount() const { return frames; }
    // Deepest cut anywhere between two frequencies, so the display never misses a narrow one.
    double deepestBetween(double lo, double hi) const {
        double most = reductionAt(std::sqrt(lo * hi));
        for (const auto& b : bells) if (b.on && b.freq >= lo && b.freq < hi) most = std::max(most, reductionAt(b.freq));
        return most;
    }

    void process(double& l, double& r, double amount, double focus = 0.5) {
        if (!active) {
            if (amount <= 0) return;
            active = true; filled = since = tick = 0;
            std::fill(pw.begin(), pw.end(), 0.0);
        }
        inL[(size_t) pos] = l; inR[(size_t) pos] = r;
        pos = (pos + 1) & (N - 1);
        if (filled < N) ++filled;
        if (++since >= hop) {
            since = 0;
            if (filled >= N) frame(amount, std::clamp(focus, 0.0, 1.0));
        }
        if (tick == 0) glide();
        tick = (tick + 1) & 31;
        for (auto& b : bells) if (b.on) b.filter.process(l, r, b.c);
    }
private:
    struct Bell {
        Svf2 filter;
        SvfCoefs c;
        double freq = 1000, width = 200, q = 5, cut = 0, aim = 0, step = 0, target = 0, g = 0.1;
        bool on = false, claimed = false;
    };
    // Cut depths move in small steps between analysis frames, so there is never a click.
    void glide() {
        for (auto& b : bells) {
            if (!b.on) continue;
            if (b.cut != b.aim) {
                b.cut += b.step;
                if ((b.step > 0 && b.cut > b.aim) || (b.step < 0 && b.cut < b.aim) || b.step == 0) b.cut = b.aim;
                set(b);
            }
            if (b.cut < 0.01 && b.aim < 0.01) { b.on = false; b.cut = b.aim = 0; b.filter.reset(); }
        }
    }
    static void set(Bell& b) {
        const double A = std::exp(-0.05756462732485114 * b.cut);      // 10^(-cut / 40)
        auto& c = b.c;
        c.g = b.g; c.k = 1.0 / (b.q * A);
        c.m0 = 1; c.m1 = c.k * (A * A - 1); c.m2 = 0;
        c.a1 = 1.0 / (1.0 + c.g * (c.g + c.k)); c.a2 = c.g * c.a1; c.a3 = c.g * c.a2;
    }
    // Radix-2 FFT on separate real and imaginary arrays, two butterflies at a time.
    void fft() {
        double* r = re.data(); double* m = im.data();
        for (int i = 0; i < N; ++i) { const int j = rev[(size_t) i]; if (i < j) { std::swap(r[i], r[j]); std::swap(m[i], m[j]); } }
        for (int i = 0; i < N; i += 2) {
            const double ar = r[i], ai = m[i], br = r[i + 1], bi = m[i + 1];
            r[i] = ar + br; m[i] = ai + bi; r[i + 1] = ar - br; m[i + 1] = ai - bi;
        }
        for (int half = 2; half < N; half <<= 1) {
            const double* wr = twr.data() + half - 1; const double* wi = twi.data() + half - 1;
            for (int i = 0; i < N; i += half << 1) {
                double* ar = r + i; double* ai = m + i; double* br = ar + half; double* bi = ai + half;
#if CRUSH_SSE2
                for (int j = 0; j < half; j += 2) {
                    const __m128d xr = _mm_loadu_pd(br + j), xi = _mm_loadu_pd(bi + j), cr = _mm_loadu_pd(wr + j), ci = _mm_loadu_pd(wi + j);
                    const __m128d tr = _mm_sub_pd(_mm_mul_pd(xr, cr), _mm_mul_pd(xi, ci)), ti = _mm_add_pd(_mm_mul_pd(xr, ci), _mm_mul_pd(xi, cr));
                    const __m128d yr = _mm_loadu_pd(ar + j), yi = _mm_loadu_pd(ai + j);
                    _mm_storeu_pd(br + j, _mm_sub_pd(yr, tr)); _mm_storeu_pd(bi + j, _mm_sub_pd(yi, ti));
                    _mm_storeu_pd(ar + j, _mm_add_pd(yr, tr)); _mm_storeu_pd(ai + j, _mm_add_pd(yi, ti));
                }
#else
                for (int j = 0; j < half; ++j) {
                    const double tr = br[j] * wr[j] - bi[j] * wi[j], ti = br[j] * wi[j] + bi[j] * wr[j];
                    br[j] = ar[j] - tr; bi[j] = ai[j] - ti; ar[j] += tr; ai[j] += ti;
                }
#endif
            }
        }
    }
    // FOCUS sets how wide a neighbourhood each bin is compared with, and how wide each cut is.
    void shape(double focus) {
        shapedFor = focus;
        const int H = N / 2;
        for (int k = 0; k <= H; ++k) {
            loOf[(size_t) k] = std::max(0, k - std::max(6, (int) (k * (0.42 - 0.24 * focus))));
            hiOf[(size_t) k] = std::min(H, k + std::max(6, (int) (k * (0.55 - 0.30 * focus))));
            invSpan[(size_t) k] = 1.0 / (hiOf[(size_t) k] - loOf[(size_t) k] + 1);
        }
    }
    void frame(double amount, double focus) {
        for (int i = 0; i < N; ++i) {
            const size_t j = (size_t) ((pos + i) & (N - 1));
            re[(size_t) i] = inL[j] * win[(size_t) i]; im[(size_t) i] = inR[j] * win[(size_t) i];
        }
        fft();
        const int H = N / 2;
        const double norm = 1.0 / (double(N) * N);
        sum[0] = 0;
        for (int k = 0; k <= H; ++k) {
            const size_t n = (size_t) ((N - k) & (N - 1));
            const double p = (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k] + re[n] * re[n] + im[n] * im[n]) * norm;
            auto& s = pw[(size_t) k];
            s = p + (p > s ? att : rel) * (s - p);
            db[(size_t) k] = fastDb(s + 1e-14);
            sum[(size_t) k + 1] = sum[(size_t) k] + db[(size_t) k];
        }
        const double thresh = 8.0 - 5.0 * amount, depth = 0.75 + 0.85 * amount, limit = 18.0 * amount;
        if (focus != shapedFor) shape(focus);
        for (size_t k = 0; k <= (size_t) H; ++k) {
            const double env = (sum[(size_t) hiOf[k] + 1] - sum[(size_t) loOf[k]]) * invSpan[k];
            const double pile = pileOf[k];
            const double excess = db[k] - env - (thresh - 1.2 * pile);
            want[k] = db[k] > -100 ? std::min(std::max(excess, 0.0) * depth * (1 + 0.2 * pile), limit * (1 + 0.2 * pile)) * weight[k] : 0.0;
        }
        // The peaks, strongest first.
        found.clear();
        for (int k = 2; k < H - 1; ++k)
            if (want[(size_t) k] > 0.1 && db[(size_t) k] >= db[(size_t) k - 1] && db[(size_t) k] > db[(size_t) k + 1]) found.push_back(k);
        std::sort(found.begin(), found.end(), [this](int a, int b) { return want[(size_t) a] > want[(size_t) b]; });

        const double q = 5.0 * std::pow(10.0, focus), bin = sr / N;
        struct Pick { double freq, cut; };
        std::array<Pick, kBells> picks {};
        int count = 0;
        for (int k : found) {
            if (count == kBells) break;
            const double l = db[(size_t) k - 1], c = db[(size_t) k], r = db[(size_t) k + 1];
            const double bend = l - 2 * c + r;
            const double freq = (k + (bend < -1.0e-9 ? std::clamp(0.5 * (l - r) / bend, -0.5, 0.5) : 0.0)) * bin;
            // What the bells already chosen take off here counts, so neighbouring cuts do not pile up.
            double left = want[(size_t) k];
            for (int i = 0; i < count; ++i) { const double d = 2.0 * (freq - picks[(size_t) i].freq) / (picks[(size_t) i].freq / q); left -= picks[(size_t) i].cut / (1.0 + d * d); }
            if (left > 0.1) picks[(size_t) count++] = { freq, left };
        }
        // Hand each peak to the bell already sitting on it, or to a free one.
        for (auto& b : bells) { b.claimed = false; b.target = 0; }
        std::array<bool, kBells> placed {};
        for (int i = 0; i < count; ++i) {
            Bell* best = nullptr;
            double near = std::max(1.5 * bin, picks[(size_t) i].freq * 0.06);
            for (auto& b : bells)
                if (b.on && !b.claimed && std::abs(b.freq - picks[(size_t) i].freq) < near) { near = std::abs(b.freq - picks[(size_t) i].freq); best = &b; }
            if (best) { take(*best, picks[(size_t) i].freq, picks[(size_t) i].cut, q, false); placed[(size_t) i] = true; }
        }
        for (int i = 0; i < count; ++i) {
            if (placed[(size_t) i]) continue;
            for (auto& b : bells)
                if (!b.on) { take(b, picks[(size_t) i].freq, picks[(size_t) i].cut, q, true); break; }
        }
        const int steps = std::max(1, hop / 32);
        for (auto& b : bells) {
            if (!b.on) continue;
            if (!b.claimed && b.q != q) { b.q = q; b.width = b.freq / q; set(b); }
            b.aim = b.target + (b.target > b.aim ? up : down) * (b.aim - b.target);
            if (b.aim < 0.008) b.aim = 0;
            b.step = (b.aim - b.cut) / steps;
        }
        if ((++analysed & 2) == 0) ++frames;                       // the display only needs about 60 a second
        if (amount <= 0) {
            bool any = false; for (auto& b : bells) any = any || b.on;
            if (!any) { active = false; ++frames; }
        }
    }
    void take(Bell& b, double freq, double cut, double q, bool fresh) {
        if (fresh) { b.on = true; b.cut = b.aim = 0; b.filter.reset(); }
        const double moved = fresh ? freq : b.freq + 0.5 * (freq - b.freq);
        b.claimed = true; b.target = cut; b.freq = moved; b.q = q; b.width = moved / q;
        b.g = std::tan(kPi * std::min(moved, sr * 0.47) / sr);
        set(b);
    }
    double sr = 48000;
    int N = 1024, hop = 256, pos = 0, since = 0, filled = 0, tick = 0;
    bool active = false;
    unsigned frames = 0, analysed = 0;
    std::vector<double> win, inL, inR, pw, db, want, sum, weight, pileOf, invSpan, re, im, twr, twi;
    std::vector<int> loOf, hiOf, found;
    double att = 0, rel = 0, up = 0, down = 0, shapedFor = -1;
    std::vector<int> rev;
    std::array<Bell, kBells> bells;
};

// ---------------------------------------------------------------- limiter
enum class LimModel { Full = 0, Slam, Future };

struct LimParams {
    bool on = true;
    LimModel model = LimModel::Full;
    double input = 0, output = 0, releaseMs = 100, ceilingDb = -1.0, color = 0.0, asym = 0.0;
    bool clip = false;                       // soft clipper before the limiter
    double optoDb = 0, optoRatio = 3;        // Slam: how far below the ceiling the optical stage starts
    bool optoAutoHf = false;
    int optoSc = 0;                          // 0 flat, 1 = 100 Hz, 2 = 200 Hz
    double fetDb = 0, fetAttackMs = 1;       // Slam: how far below the ceiling the FET stage starts
    double lookMs = 1.5;                     // look-ahead of the final stage; latency stays the same
    double attackMs = 0.5;                   // Future: how fast its first gain stage grabs (slow lets transients through)
    double kneeDb = 0;                       // Future: soft knee
    double enhance = 0;                      // Future: 0..1.25, loudness and density before the limiter
    bool autoGain = false;                   // Future: a slower second stage that rides sustained level
    double thresholdDb = 0;                  // Full and Future: 0 or below. Lower drives into the limiter,
};                                           // which keeps the output at the ceiling

// Look-ahead true-peak limiter. It always runs: switching the limiter section off
// removes its drive and colour but keeps the clip protection.
class Limiter {
public:
    static constexpr int kDet = 32;            // half length of the true-peak interpolator

    void prepare(double s) {
        sr = s;
        for (auto& x : sat) x.prepare(s);
        maxLook = std::max(16, (int) std::lround(0.0015 * sr));
        look = maxLook;
        for (int ph = 0; ph < 3; ++ph) {
            const double frac = (ph + 1) / 4.0;
            for (int k = 0; k < 2 * kDet; ++k) {
                const double t = (k - (kDet - 1)) - frac;   // position relative to the wanted point
                fir[(size_t) ph][(size_t) k] = sinc(t) * blackman((t + kDet) / (2.0 * kDet));
            }
        }
        for (auto& d : delay) d.assign((size_t) latency() + 1, 0.0);
        for (auto* v : { &needRing, &relRing, &gainRing }) v->assign((size_t) maxLook, 1.0);
        dqV.assign((size_t) maxLook + 1, 1.0);
        dqI.assign((size_t) maxLook + 1, 0);
        softK = 1.0 - std::exp(-2 * kPi * 9000 / sr);
        reset();
    }
    int latency() const { return maxLook - 1 + kDet + Saturator::kLatency; }

    void reset() {
        for (auto& s : sat) s.reset();
        for (auto& h : hist) h.fill(0);
        for (auto& d : delay) std::fill(d.begin(), d.end(), 0.0);
        for (auto* v : { &needRing, &relRing, &gainRing }) std::fill(v->begin(), v->end(), 1.0);
        stage = ride = top = 0; topFor = wait = 0;
        cHoldA = cHoldR = cAtk = cStage = {};
        rsum = look; rel = 1; opto = 0; lastInter = 0; n = 0; head = tail = 0; pos = 0; dpos = 0; meter = 0;
        cOptoA = cOptoR = cRel = cFetA = cFetR = {}; gIn = gColor = gCeil = gOut = gMake = gEnh = gTh = {};
        for (auto& f : scF) f.reset();
        fet = 0; count = 0; softer = {};
    }
    double gainReductionDb() const { return meter; }
    double optoReductionDb() const { return opto; }
    double fetReductionDb() const { return fet; }

    void process(double& l, double& r, const LimParams& p) {
        const bool on = p.on;
        const int wanted = std::clamp((int) std::lround(p.lookMs * 0.001 * sr), 2, maxLook);
        if (wanted != look) setLook(wanted);
        const double in = inGain(gIn(on ? p.input : 0.0));
        const double ceilingDb = gCeil(p.ceilingDb);
        const double color = on ? p.color : 0.0, releaseMs = p.releaseMs;
        const double ceil = ceilGain(ceilingDb);
        const double target = ceil * 0.973;                  // 0.24 dB safety margin for true peak
        double a = l * in, b = r * in;
        // THRESHOLD: pulling it down is the same as turning the signal up into the limiter.
        const double lift = thGain(gTh(on && p.model != LimModel::Slam ? -p.thresholdDb : 0.0));
        const bool future = on && p.model == LimModel::Future;
        if (future) { a *= lift; b *= lift; }                 // ahead of everything, so ENHANCE feels it too

        if (on && p.model == LimModel::Slam) {
            // optical stage
            if (count == 0) scC = SvfCoefs::make(p.optoAutoHf ? FilterType::Bell : FilterType::LowCut,
                                                 p.optoAutoHf ? 7000 : p.optoSc == 2 ? 200 : p.optoSc == 1 ? 100 : 10,
                                                 0.707, p.optoAutoHf ? 8 : 0, sr);
            count = (count + 1) % 32;
            const double det = std::max(std::abs(scF[0].process(a, scC)), std::abs(scF[1].process(b, scC)));
            const double wantO = p.optoDb > 0.01 ? std::max(0.0, gainToDb(det) - (ceilingDb - p.optoDb)) * (1 - 1 / p.optoRatio) : 0.0;
            const double co = wantO > opto ? cOptoA(10.0, sr) : cOptoR(400.0, sr);
            opto = co * opto + (1 - co) * wantO;
            const double go = dbToGain(-opto); a *= go; b *= go;
            // FET peak stage
            const double pk = std::max(std::abs(a), std::abs(b));
            const double wantF = p.fetDb > 0.01 ? std::max(0.0, gainToDb(pk) - (ceilingDb - p.fetDb)) : 0.0;
            const double cf = wantF > fet ? cFetA(p.fetAttackMs, sr) : cFetR(releaseMs, sr);
            fet = cf * fet + (1 - cf) * wantF;
            const double gf = dbToGain(-fet); a *= gf; b *= gf;
            // Give back part of what the thresholds take, so turning them down gets denser rather than just quieter.
            const double up = dbToGain(gMake(0.30 * p.optoDb * (1 - 1 / p.optoRatio) + 0.45 * p.fetDb)); a *= up; b *= up;
        } else {
            opto = fet = 0;
        }

        double pre = 0;                                       // Future's first stage: attack, release, knee, auto gain
        if (on && p.model == LimModel::Future) {
            const double pk = std::max(std::abs(a), std::abs(b)), knee = p.kneeDb;
            double want = 0;
            if (pk > target * kneeLo(-0.5 * knee)) {
                const double over = gainToDb(pk / target), k = over + 0.5 * knee;
                want = knee > 0.05 && over < 0.5 * knee ? k * k / (2.0 * knee) : over;
            }
            // Hold the deepest recent reduction for up to 12 ms, so bass is not reshaped cycle by cycle.
            if (want >= top * 0.97) { top = std::max(top, want); topFor = (int) (std::min(p.releaseMs, 12.0) * 0.001 * sr); }
            else if (topFor > 0) --topFor;
            else top = want;
            const double aim = std::max(want, top);
            const double c = aim > stage ? cAtk(p.attackMs, sr) : cStage(p.releaseMs, sr);
            stage = aim + c * (stage - aim);
            pre = stage;
            if (p.autoGain) {                                 // a slower gain ride under it, so long loud parts don't pump
                const double ch = stage > ride ? cHoldA(150.0, sr) : cHoldR(900.0, sr);
                ride = stage + ch * (ride - stage);
                pre = std::max(stage, ride);
            } else ride = 0;
            if (pre > 0.001) { const double g = dbToGain(-pre); a *= g; b *= g; }
        } else { stage = ride = top = 0; topFor = 0; }

        std::array<double, 2> x {};
        const double enh = gEnh(on && p.model == LimModel::Future ? p.enhance : 0.0);
        if (enh > 1.0e-4) {
            // ENHANCE: push into a soft ceiling before the limiter, so it gets louder and denser
            // while the limiter has less to do. What the clipper adds is rolled off above 9 kHz.
            const double push = 1.0 + 0.45 * enh, knee = (0.82 - 0.22 * enh) * target, room = target - knee;
            const double blend = std::min(1.0, 1.1 * enh);    // eases in, so low settings stay clean
            const double in2[2] = { a, b };
            for (int c = 0; c < 2; ++c) {
                const double y = sat[(size_t) c].processWith(in2[c], [&](double s) {
                    const double v = s * push, m = std::abs(v);
                    return m <= knee ? v : std::copysign(knee + room * softCurve((m - knee) / room), v);
                });
                // the same delay as the oversampled path, so the added part can be separated and smoothed
                auto& s = softer[(size_t) c];
                const double clean = s.line[(size_t) s.at] * push;
                s.line[(size_t) s.at] = in2[c]; s.at = (s.at + 1) % Saturator::kLatency;
                s.low += softK * ((y - clean) - s.low);
                x[(size_t) c] = clean + blend * s.low;
            }
        } else {
            x = { sat[0].process(a, gColor(color), p.asym), sat[1].process(b, gColor.v, p.asym) };
            for (int c = 0; c < 2; ++c) {                      // keeps ENHANCE ready to fade in
                auto& s = softer[(size_t) c];
                s.line[(size_t) s.at] = c == 0 ? a : b; s.at = (s.at + 1) % Saturator::kLatency; s.low = 0;
            }
        }
        const double outGain = outDbGain(gOut(on ? p.output : 0.0));
        const double clipAt = clipDbGain(ceilingDb + 1.0);
        // Future's output fader turns down after the limiter (below); the other two push into it.
        for (auto& v : x) {
            if (!future) v *= outGain * lift;                 // after COLOR, so the threshold doesn't change the tone
            if (on && p.clip && std::abs(v) > 0.7 * clipAt)
                v = std::copysign(clipAt * (0.7 + 0.3 * std::tanh((std::abs(v) / clipAt - 0.7) / 0.3)), v);
        }

        // True-peak estimate around the sample kDet positions back.
        double inter = 0, centre = 0;
        for (int ch = 0; ch < 2; ++ch) {
            auto& h = hist[(size_t) ch];
            h[(size_t) pos] = h[(size_t) (pos + 2 * kDet)] = x[(size_t) ch];
            const double* w = h.data() + pos + 1;            // oldest .. newest
            centre = std::max(centre, std::abs(w[kDet - 1]));
            for (const auto& ph : fir) inter = std::max(inter, std::abs(dot(ph.data(), w, 2 * kDet)));
        }
        pos = (pos + 1) % (2 * kDet);
        const double peak = std::max({ centre, inter, lastInter });
        lastInter = inter;

        const double need = peak > target ? target / peak : 1.0;

        // Sliding minimum over the look-ahead window.
        const size_t slot = (size_t) (n % maxLook);
        needRing[slot] = need;
        push(need, n);
        while (dqI[(size_t) head] <= n - look) head = (head + 1) % (maxLook + 1);
        const double held = dqV[(size_t) head];

        const double rc = cRel(on && p.model == LimModel::Future ? 60.0 : releaseMs, sr);     // Future's RELEASE belongs to its first stage
        const int holdFor = (int) (std::min(releaseMs, 12.0) * 0.001 * sr);
        if (held <= rel) { rel = held; wait = holdFor; }
        else if (held <= rel * 1.004) wait = holdFor;        // a peak as big as the last keeps the hold alive: clean bass
        else if (wait > 0) --wait;
        else rel = std::min(held, 1.0 + (rel - 1.0) * rc);
        const double use = rel;
        rsum += use - relRing[(size_t) ((n - look + maxLook) % maxLook)];
        relRing[slot] = use;
        gainRing[slot] = std::min(1.0, rsum / look);
        // A shorter window is delayed to match, so the latency never changes.
        const double gain = gainRing[(size_t) ((n - (maxLook - look) + maxLook) % maxLook)];
        ++n;
        meter = (gain < 1.0 ? -gainToDb(gain) : 0.0) + opto + fet + pre;

        const int size = (int) delay[0].size();
        const int lag = maxLook - 1 + kDet;
        const double after = future ? std::min(1.0, outGain) : 1.0;   // Future's output fader turns down last
        std::array<double, 2> y;
        for (int ch = 0; ch < 2; ++ch) {
            delay[(size_t) ch][(size_t) dpos] = x[(size_t) ch];
            y[(size_t) ch] = delay[(size_t) ch][(size_t) ((dpos + size - lag) % size)] * gain;
            // Last line of defence: nothing may leave above the ceiling.
            y[(size_t) ch] = std::clamp(y[(size_t) ch], -ceil, ceil) * after;
        }
        dpos = (dpos + 1) % size;
        l = y[0]; r = y[1];
    }
private:
    void push(double need, long long at) {
        const int cap = maxLook + 1;
        while (head != tail && dqV[(size_t) ((tail + cap - 1) % cap)] >= need) tail = (tail + cap - 1) % cap;
        dqV[(size_t) tail] = need; dqI[(size_t) tail] = at; tail = (tail + 1) % cap;
    }
    void setLook(int samples) {
        look = samples;
        head = tail = 0;
        rsum = 0;
        for (int i = look; i > 0; --i) {
            const long long at = n - i;
            const size_t slot = (size_t) ((at + maxLook) % maxLook);
            if (at >= 0) push(needRing[slot], at);
            rsum += relRing[slot];
        }
    }
    struct Soften { std::array<double, Saturator::kLatency> line {}; int at = 0; double low = 0; };
    double sr = 48000, rsum = 1, rel = 1, opto = 0, lastInter = 0, meter = 0, softK = 0.5;
    int look = 72, pos = 0, dpos = 0, head = 0, tail = 0;
    long long n = 0;
    std::array<Saturator, 2> sat;
    std::array<Soften, 2> softer;
    Coef cOptoA, cOptoR, cRel, cFetA, cFetR;
    Glide gIn, gColor, gCeil, gOut, gMake, gEnh, gTh;
    std::array<Svf, 2> scF;
    SvfCoefs scC;
    double fet = 0;
    int count = 0;
    std::array<std::array<double, 2 * kDet>, 3> fir {};
    std::array<std::array<double, 4 * kDet>, 2> hist {};
    std::array<std::vector<double>, 2> delay;
    std::vector<double> needRing, relRing, gainRing, dqV;
    int maxLook = 72;
    double stage = 0, ride = 0, top = 0;
    int wait = 0, topFor = 0;
    Coef cHoldA, cHoldR, cAtk, cStage;
    DbGain inGain, outDbGain, clipDbGain, ceilGain, kneeLo, thGain;
    std::vector<long long> dqI;
};

// ---------------------------------------------------------------- DREAMCATCHER
// Gentle pre-compression cleanup: two dynamic shelves that ease the lows (under 150 Hz) and the top
// (over 4 kHz) only when they stick out from the rest of the mix. Never more than 6 dB, letting go in about 0.4 s.
class Dreamcatcher {
public:
    static constexpr double kMaxDb = 6.0;
    void prepare(double s) {
        sr = s;
        lpC = SvfCoefs::make(FilterType::HighCut, 150, 0.707, 0, sr);
        hpC = SvfCoefs::make(FilterType::LowCut, 4000, 0.707, 0, sr);
        atkLo = timeCoef(30, sr); relLo = timeCoef(45, sr); atkHi = timeCoef(5, sr); relHi = timeCoef(35, sr);
        gAtkLo = timeCoef(25, sr / 8); gRelLo = timeCoef(90, sr / 8); gAtkHi = timeCoef(8, sr / 8); gRelHi = timeCoef(95, sr / 8);
        reset();
    }
    void reset() {
        for (auto* a : { &lp, &hp, &lo, &hi }) for (auto& f : *a) f.reset();
        envLo = envHi = allLo = allHi = grLo = grHi = amt = 0; count = 0; on = false;
    }
    double lowReductionDb() const { return grLo; }
    double highReductionDb() const { return grHi; }

    void process(double& l, double& r, double amount) {
        if (amount <= 0 && !on) return;
        on = true;
        amt += 0.002 * (amount - amt);
        const double a = lp[0].process(l, lpC), b = lp[1].process(r, lpC);
        const double c = hp[0].process(l, hpC), d = hp[1].process(r, hpC);
        const double low = a * a + b * b, high = c * c + d * d, all = l * l + r * r;
        // Each band is compared with the whole signal measured the same way, so level does not matter.
        const double kl = low > envLo ? atkLo : relLo, kh = high > envHi ? atkHi : relHi;
        envLo = low + kl * (envLo - low);    allLo = all + kl * (allLo - all);
        envHi = high + kh * (envHi - high);  allHi = all + kh * (allHi - all);
        if (count == 0) {
            auto target = [this](double band, double whole, double margin) {
                if (whole < 1.0e-6) return 0.0;                              // leave near silence alone
                const double over = 10.0 * std::log10((band + 1.0e-12) / whole) - margin;
                const double soft = over <= -3 ? 0.0 : over >= 3 ? over : (over + 3) * (over + 3) / 12.0;
                return std::min(soft * 0.7, kMaxDb) * amt;
            };
            const double wl = target(envLo, allLo, -2.0 - 4.0 * amt), wh = target(envHi, allHi, -8.0 - 6.0 * amt);
            grLo = wl + (wl > grLo ? gAtkLo : gRelLo) * (grLo - wl);
            grHi = wh + (wh > grHi ? gAtkHi : gRelHi) * (grHi - wh);
            loC = SvfCoefs::make(FilterType::LowShelf, 150, 0.707, -grLo, sr);
            hiC = SvfCoefs::make(FilterType::HighShelf, 4500, 0.707, -grHi, sr);
            if (amount <= 0 && amt < 0.001) { reset(); return; }
        }
        count = (count + 1) % 8;
        l = hi[0].process(lo[0].process(l, loC), hiC);
        r = hi[1].process(lo[1].process(r, loC), hiC);
    }
private:
    double sr = 48000, atkLo = 0, relLo = 0, atkHi = 0, relHi = 0, gAtkLo = 0, gRelLo = 0, gAtkHi = 0, gRelHi = 0;
    double envLo = 0, envHi = 0, allLo = 0, allHi = 0, grLo = 0, grHi = 0, amt = 0;
    int count = 0;
    bool on = false;
    SvfCoefs lpC, hpC, loC, hiC;
    std::array<Svf, 2> lp, hp, lo, hi;
};

// ---------------------------------------------------------------- BUFFS: saturation, WUMBO, warmth, air
// The saturation half (process drive) runs before the EQ and compressor; warmth and air come after them.
enum class SatStyle { Area51 = 0, Analog, Tube };
struct BuffParams {
    bool on = false;
    SatStyle style = SatStyle::Area51;
    double sat = 0, color = 0.5, hpHz = 20, warmth = 0, air = 0;     // sat, color, warmth, air are 0..1
    double mix = 1;                                                  // how much of the saturation is blended in
    bool wumbo = false;                                              // the one-button "make it bigger"
};

// One switch that does what a small mastering chain would: console and tape style saturation,
// mid/side shaping (mono weight in the bass, a wider top) and extra harmonics off the low end.
// Levels are measured as it goes, so it behaves the same on a quiet mix and a loud one.
class Wumbo {
public:
    void prepare(double s) {
        sr = s;
        kSub = 1.0 - std::exp(-2 * kPi * 110 / sr);
        kTop = 1.0 - std::exp(-2 * kPi * 6000 / sr);
        kRms = 1.0 - std::exp(-1.0 / (0.3 * sr));
        sideCut = SvfCoefs::make(FilterType::LowCut, 130, 0.707, 0, sr);
        sideAir = SvfCoefs::make(FilterType::HighShelf, 5500, 0.6, 3.0, sr);
        bump    = SvfCoefs::make(FilterType::Bell, 68, 0.9, 1.6, sr);
        box     = SvfCoefs::make(FilterType::Bell, 360, 0.8, -1.3, sr);
        bite    = SvfCoefs::make(FilterType::Bell, 2400, 0.7, 0.7, sr);
        subHp   = SvfCoefs::make(FilterType::LowCut, 45, 0.707, 0, sr);
        reset();
    }
    void reset() {
        for (auto* f : { &fCut, &fAir, &fBump, &fBox, &fBite, &fSub }) f->reset();
        low = {}; top = {}; zLast = {}; rLast = { 1, 1 }; xLast = {}; hz = 0; hr = 1; power = 0; amt = 0; running = false;
    }
    void process(double& l, double& r, bool wanted) {
        if (!wanted && !running) return;
        running = true;
        amt += 0.002 * ((wanted ? 1.0 : 0.0) - amt);
        const double dryL = l, dryR = r;
        double m = 0.5 * (l + r), s = 0.5 * (l - r);
        power += kRms * (0.5 * (l * l + r * r) - power);
        const double level = std::max(std::sqrt(power), 0.01);

        // Low-end harmonics: take the bass, bend it, keep only what bending added.
        low[0] += kSub * (m - low[0]); low[1] += kSub * (low[0] - low[1]);
        const double unit = 1.6 * level, u = low[1] / unit, zs = u + 0.45, rs = softR(zs);
        const double added = ((zs + hz) / (rs + hr) - kBias) / kBiasSlope - u;
        hz = zs; hr = rs;
        double harm = added * unit, dummy = harm;
        fSub.process(harm, dummy, subHp);
        m += 0.9 * harm;

        // Mid/side shaping
        fBump.process(m, dummy = m, bump); fBox.process(m, dummy = m, box); fBite.process(m, dummy = m, bite);
        fCut.process(s, dummy = s, sideCut); fAir.process(s, dummy = s, sideAir);
        double v[2] = { m + 1.12 * s, m - 1.12 * s };

        // Console and tape: soft saturation on the lows and mids only, so the top stays clean.
        const double ceil = std::max(3.2 * level, 0.2), inv = 1.0 / ceil;
        for (size_t c = 0; c < 2; ++c) {
            top[c] += kTop * (v[c] - top[c]);
            const double body = top[c], sheen = v[c] - top[c];
            const double z = body * inv, rz = softR(z);
            // anti-aliased average of the curve; the straight part is not averaged, so nothing gets dull
            const double bent = (z + zLast[c]) / (rz + rLast[c]) - 0.5 * (z + xLast[c]);
            zLast[c] = z; rLast[c] = rz; xLast[c] = z;
            v[c] = (body + bent * ceil) * 1.04 + sheen;
        }
        l = dryL + amt * (v[0] * 0.97 - dryL);
        r = dryR + amt * (v[1] * 0.97 - dryR);
        if (!wanted && amt < 0.001) reset();
    }
private:
    static constexpr double kBias = 0.4223909;                      // softCurve(0.45)
    static constexpr double kBiasSlope = 0.8270013;                 // and its slope there
    double sr = 48000, kSub = 0, kTop = 0, kRms = 0, hz = 0, hr = 1, power = 0, amt = 0;
    bool running = false;
    std::array<double, 2> low {}, top {}, zLast {}, rLast { 1, 1 }, xLast {};
    Svf2 fCut, fAir, fBump, fBox, fBite, fSub;
    SvfCoefs sideCut, sideAir, bump, box, bite, subHp;
};

// AIR, in the manner of a dynamic "fresh air" exciter: two high shelves (presence and air) that lift
// quiet detail the most and back off as the top end gets loud, so it opens up without turning harsh.
class Air {
public:
    void prepare(double s) {
        sr = s;
        kMid = 1.0 - std::exp(-2 * kPi * 3500 / sr);
        kHigh = 1.0 - std::exp(-2 * kPi * std::min(10000.0, sr * 0.3) / sr);
        atk = 1.0 - std::exp(-1.0 / (0.0015 * sr)); rel = 1.0 - std::exp(-1.0 / (0.070 * sr));
        kRef = 1.0 - std::exp(-1.0 / (0.4 * sr));
        reset();
    }
    void reset() { mid.reset(); high.reset(); dip.reset(); lpM = lpH = envM = envH = ref = 0; count = 0; on = false; lifted = { 0, 0 }; }
    double liftDb(int band) const { return lifted[(size_t) band]; }
    void process(double& l, double& r, double amount) {
        if (amount < 1.0e-4) { if (on) reset(); return; }
        on = true;
        const double m = 0.5 * (l + r);
        lpM += kMid * (m - lpM); lpH += kHigh * (m - lpH);
        const double hm = std::abs(m - lpM), hh = std::abs(m - lpH);
        envM += (hm > envM ? atk : rel) * (hm - envM);
        envH += (hh > envH ? atk : rel) * (hh - envH);
        ref += kRef * (m * m - ref);
        if (count == 0) {
            const double base = std::sqrt(ref) + 1.0e-4;
            auto lift = [](double env, double limit) { if (env <= limit) return 1.0; const double q = std::sqrt(limit / env); return 0.3 + 0.7 * q * std::sqrt(q); };
            lifted[0] = 6.5 * amount * lift(envM, 0.16 * base);
            lifted[1] = 9.5 * amount * lift(envH, 0.07 * base);
            cMid = SvfCoefs::make(FilterType::HighShelf, 4200, 0.55, lifted[0], sr);
            cHigh = SvfCoefs::make(FilterType::HighShelf, 11500, 0.8, lifted[1], sr);
            cDip = SvfCoefs::make(FilterType::Bell, 8000, 1.1, -1.5 * amount, sr);      // keeps the harsh zone down
        }
        count = (count + 1) % 16;
        mid.process(l, r, cMid); high.process(l, r, cHigh); dip.process(l, r, cDip);
    }
private:
    double sr = 48000, kMid = 0, kHigh = 0, atk = 0, rel = 0, kRef = 0, lpM = 0, lpH = 0, envM = 0, envH = 0, ref = 0;
    int count = 0;
    bool on = false;
    std::array<double, 2> lifted {};
    Svf2 mid, high, dip;
    SvfCoefs cMid, cHigh, cDip;
};

class Buffs {
public:
    void prepare(double s) { sr = s; wumbo.prepare(s); air.prepare(s); reset(); }
    void reset() {
        for (auto& c : ch) c = {};
        hp.reset(); tiltHi.reset(); tiltLo.reset(); postLoF.reset(); postHiF.reset(); soften.reset(); warm.reset();
        wumbo.reset(); air.reset();
        satG = colG = warmG = airG = mixG = {}; count = 0; toneCount = 0; awake = 0; designed = false; levelFor = -1; warmFor = -1;
    }
    // Saturation and WUMBO. Delays by kLatency whether or not it is doing anything.
    void drive(double& l, double& r, const BuffParams& p) {
        const double sat = satG(p.on ? p.sat : 0.0), color = colG(p.color);
        if (count == 0) {
            const std::array<double, 2> key { color, p.hpHz };
            if (! designed || key != made) { design(p, color); made = key; designed = true; }
            if (sat != levelFor || p.style != styleFor) { levelFor = sat; styleFor = p.style; makeup = Shaper::level(sat, p.style); }
            for (auto& c : ch) c.sat.makeup = makeup;
        }
        count = (count + 1) % 32;
        const bool idle = sat < 1.0e-5;
        awake = idle ? 0 : std::min(awake + 1, 256);
        const double blend = mixG(p.mix) * std::min(1.0, sat * 12.0) * std::clamp((awake - 128) / 128.0, 0.0, 1.0);
        double diff[2] = { 0, 0 };
        if (idle) {
            for (int i = 0; i < 2; ++i) { auto& c = ch[(size_t) i]; const double v = i == 0 ? l : r; c.sat.os.idle(v); c.delayDry(v); }
        } else {
            // Only the change made by the saturator is filtered by COLOR and added back.
            double in[2] = { l, r };
            hp.process(in[0], in[1], hpC);
            tiltHi.process(in[0], in[1], preHi);
            tiltLo.process(in[0], in[1], preLo);
            for (int i = 0; i < 2; ++i) {
                auto& c = ch[(size_t) i];
                diff[i] = c.sat.run(in[i], sat, p.style) - c.delayDry(in[i]);     // harmonics and compression only
            }
            postLoF.process(diff[0], diff[1], postLo);
            postHiF.process(diff[0], diff[1], postHi);
            soften.process(diff[0], diff[1], softC);
        }
        l = ch[0].delayMain(l) + diff[0] * blend;
        r = ch[1].delayMain(r) + diff[1] * blend;
        wumbo.process(l, r, p.on && p.wumbo);
    }
    // WARMTH and AIR, after the EQ and compressor.
    void tone(double& l, double& r, const BuffParams& p) {
        const double w = warmG(p.on ? p.warmth : 0.0), a = airG(p.on ? p.air : 0.0);
        if (toneCount == 0 && w != warmFor) { warmFor = w; warmC = SvfCoefs::make(FilterType::LowShelf, 90, 0.75, 6.0 * w, sr); }   // 20 to about 140 Hz
        toneCount = (toneCount + 1) % 32;
        if (w > 1.0e-5) warm.process(l, r, warmC);
        air.process(l, r, a);
    }
    static constexpr int kLatency = Saturator::kLatency;
    Air air;
private:
    struct Shaper {                                                   // 2x oversampled, anti-aliased valve stages
        Saturator os;
        // One anti-aliased valve stage (soft curve with bias). It returns x plus the smoothed curved part,
        // remembering the last point so each sample costs one square root and one divide.
        struct Valve {
            double last = 0, z0 = 0, r0 = 1, k = -1, b = 0, a = kSoft, shift = 0, scale = 1;
            void set(double newK, double newB, double newA) {
                if (newK == k && newB == b && newA == a) return;
                k = newK; b = newB; a = newA;
                shift = softCurve(b, a); scale = 1.0 / (k * softSlope(b, a));
                z0 = k * last + b; r0 = softR(z0, a);
            }
            double operator()(double x) {
                const double z = k * x + b, rz = softR(z, a);
                const double y = ((z + z0) / (rz + r0) - shift) * scale - 0.5 * (x + last);
                z0 = z; r0 = rz; last = x;
                return x + y;
            }
        };
        Valve v1, v2, v3;
        // Gain that keeps a -12 dB note at the same level, from the valve curves themselves.
        static double level(double amount, SatStyle style) {
            if (amount < 1.0e-4) return 1.0;
            const double drive = 0.05 + 6.0 * amount * amount;
            auto v = [](double u, double k, double b, double a) { return (softCurve(k * u + b, a) - softCurve(b, a)) / (k * softSlope(b, a)); };
            auto curve = [&](double s) {
                if (style == SatStyle::Area51) return v(v(s, drive * 0.75, 0.08, kSoft), drive * 0.55, 0.35, kSoft) + 0.25 * amount * (v(s, drive * 1.6, 0.2, kSoft) - s);
                if (style == SatStyle::Analog) return v(v(s, drive * 0.6, 0.55, kSoft), drive * 0.5, 0.0, kSoft);
                return v(s, drive * 1.15, 0.7, 1.0);
            };
            const double ref = 0.25, out = 0.5 * (curve(ref) - curve(-ref));
            return std::pow(ref / std::max(out, 1.0e-6), 0.9);
        }
        double makeup = 1;
        double run(double x, double amount, SatStyle style) {
            const double drive = 0.05 + 6.0 * amount * amount;
            if (style == SatStyle::Area51)      { v1.set(drive * 0.75, 0.08, kSoft); v2.set(drive * 0.55, 0.35, kSoft); v3.set(drive * 1.6, 0.2, kSoft); }
            else if (style == SatStyle::Analog) { v1.set(drive * 0.6, 0.55, kSoft);  v2.set(drive * 0.5, 0.0, kSoft); }
            else                                { v1.set(drive * 1.15, 0.7, 1.0); }
            return os.processWith(x, [&](double s) {
                double y = s;
                if (style == SatStyle::Area51)          // pentode into triode, plus a parallel valve
                    y = v2(v1(s)) + 0.25 * amount * (v3(s) - s);
                else if (style == SatStyle::Analog)     // class A preamp into iron
                    y = v2(v1(s));
                else                                    // tube: earlier, rounder knee, rich in 2nd harmonic
                    y = v1(s);
                return y * makeup;
            });
        }
    };
    struct Channel {
        Shaper sat;
        std::array<double, kLatency> a {}, b {};
        int i = 0, j = 0;
        double delayDry(double x)  { const double y = a[(size_t) i]; a[(size_t) i] = x; i = (i + 1) % kLatency; return y; }
        double delayMain(double x) { const double y = b[(size_t) j]; b[(size_t) j] = x; j = (j + 1) % kLatency; return y; }
    };
    void design(const BuffParams& p, double color) {
        const double dark = std::max(0.0, 0.5 - color) * 2, bright = std::max(0.0, color - 0.5) * 2;
        hpC     = SvfCoefs::make(FilterType::LowCut, p.hpHz, 0.707, 0, sr);
        preLo   = SvfCoefs::make(FilterType::LowShelf, 350, 0.6, 5.0 * dark - 4.0 * bright, sr);
        preHi   = SvfCoefs::make(FilterType::HighShelf, 3500, 0.6, 5.0 * bright - 4.0 * dark, sr);
        postLo  = SvfCoefs::make(FilterType::LowShelf, 450, 0.5, 4.0 * dark - 8.0 * bright, sr);
        postHi  = SvfCoefs::make(FilterType::HighShelf, 5000, 0.5, 5.0 * bright - 10.0 * dark, sr);
        softC   = SvfCoefs::make(FilterType::HighCut, 17000 + 3000 * bright, 0.6, 0, sr);
    }
    double sr = 48000;
    int count = 0, toneCount = 0, awake = 0;
    Glide satG, colG, warmG, airG, mixG;
    std::array<double, 2> made {};
    double makeup = 1, levelFor = -1, warmFor = -1;
    SatStyle styleFor = SatStyle::Area51;
    bool designed = false;
    std::array<Channel, 2> ch;
    Wumbo wumbo;
    Svf2 hp, tiltHi, tiltLo, postLoF, postHiF, soften, warm;
    SvfCoefs hpC, preLo, preHi, postLo, postHi, softC, warmC;
};

// ---------------------------------------------------------------- SPARKLE: one slider of mix-bus polish
// Three gently split bands: level-independent glue compression, soft low/mid saturation, a light tone
// lift and width that opens the top while keeping the bass centred. The bands add back to the input exactly.
class Sparkle {
public:
    void prepare(double s) {
        sr = s;
        kLo = 1.0 - std::exp(-2 * kPi * 140 / sr);
        kHi = 1.0 - std::exp(-2 * kPi * 3500 / sr);
        const double at[3] = { 30, 15, 4 }, rl[3] = { 170, 130, 90 };
        for (int b = 0; b < 3; ++b) { atk[(size_t) b] = timeCoef(at[b], sr); rel[(size_t) b] = timeCoef(rl[b], sr); }
        ref = timeCoef(600, sr); makeK = timeCoef(900, sr / 16);
        reset();
    }
    void reset() {
        lo = {}; hiLp = {}; env = {}; slow = {}; gr = {}; make = {}; gain = { 1, 1, 1 }; count = 0; amt = 0; on = false; blend = {};
        for (auto* a : { &low, &mud, &air }) for (auto& f : *a) f.reset();
    }
    double reductionDb(int band) const { return gr[(size_t) band]; }
    void process(double& l, double& r, double amount, double mix = 1.0) {
        if (amount <= 0 && !on) return;
        on = true;
        amt += 0.002 * (amount - amt);
        const double wet = blend(mix), dryL = l, dryR = r;      // no delay in here, so dry and wet line up
        double band[2][3];
        const double in[2] = { l, r };
        for (int c = 0; c < 2; ++c) {
            auto i = (size_t) c;
            lo[i] += kLo * (in[c] - lo[i]);
            hiLp[i] += kHi * (in[c] - hiLp[i]);
            band[c][0] = lo[i]; band[c][2] = in[c] - hiLp[i]; band[c][1] = in[c] - band[c][0] - band[c][2];
        }
        for (size_t b = 0; b < 3; ++b) {
            const double pw = std::max(band[0][b] * band[0][b], band[1][b] * band[1][b]);
            env[b] = pw + (pw > env[b] ? atk[b] : rel[b]) * (env[b] - pw);
            slow[b] = pw + ref * (slow[b] - pw);
        }
        if (count == 0) {
            for (size_t b = 0; b < 3; ++b) {
                // How far the band is above its own recent average, so input level does not matter.
                const double over = slow[b] > 1.0e-7 ? 10.0 * std::log10((env[b] + 1.0e-12) / slow[b]) + 1.5 : 0.0;
                gr[b] = std::min(std::max(over, 0.0) * 0.75, 6.0) * amt;
                make[b] = gr[b] + makeK * (make[b] - gr[b]);
                gain[b] = dbToGain(make[b] * 1.15 - gr[b]);          // what is taken off the peaks comes back as density
            }
            lowC = SvfCoefs::make(FilterType::LowShelf, 90, 0.7, 1.8 * amt, sr);
            mudC = SvfCoefs::make(FilterType::Bell, 380, 0.8, -1.4 * amt, sr);
            airC = SvfCoefs::make(FilterType::HighShelf, 8500, 0.6, 2.0 * amt, sr);
            if (amount <= 0 && amt < 0.001) { reset(); return; }
        }
        count = (count + 1) % 16;
        const double drive = 1.1 * amt, trim = 1.0 - 0.06 * amt;
        for (int c = 0; c < 2; ++c) {
            for (int b = 0; b < 3; ++b) band[c][b] *= gain[(size_t) b];
            // Saturation only below 3.5 kHz: its harmonics stay well clear of aliasing and fizz.
            if (drive > 1.0e-4)
                for (int b = 0; b < 2; ++b) band[c][b] = softCurve(drive * band[c][b]) / drive;
        }
        const double width[3] = { 1.0 - 0.3 * amt, 1.0 + 0.1 * amt, 1.0 + 0.28 * amt };
        l = r = 0;
        for (int b = 0; b < 3; ++b) {
            const double m = 0.5 * (band[0][b] + band[1][b]), sd = 0.5 * (band[0][b] - band[1][b]) * width[b];
            l += m + sd; r += m - sd;
        }
        l = air[0].process(mud[0].process(low[0].process(l, lowC), mudC), airC) * trim;
        r = air[1].process(mud[1].process(low[1].process(r, lowC), mudC), airC) * trim;
        l = dryL + wet * (l - dryL);
        r = dryR + wet * (r - dryR);
    }
private:
    double sr = 48000, kLo = 0, kHi = 0, ref = 0, makeK = 0, amt = 0;
    std::array<double, 2> lo {}, hiLp {};
    std::array<double, 3> env {}, slow {}, gr {}, make {}, gain { 1, 1, 1 }, atk {}, rel {};
    std::array<Svf, 2> low, mud, air;
    SvfCoefs lowC, mudC, airC;
    Glide blend;
    int count = 0;
    bool on = false;
};

// ---------------------------------------------------------------- loudness meter (ITU-R BS.1770 style)
class Loudness {
public:
    void prepare(double s) {
        sr = s;
        const double k1 = std::tan(kPi * 1681.974450955533 / sr), Q1 = 0.7071752369554196;
        const double Vh = std::pow(10.0, 3.999843853973347 / 20.0), Vb = std::pow(Vh, 0.4996667741545416);
        double a0 = 1 + k1 / Q1 + k1 * k1;
        s1 = { (Vh + Vb * k1 / Q1 + k1 * k1) / a0, 2 * (k1 * k1 - Vh) / a0, (Vh - Vb * k1 / Q1 + k1 * k1) / a0,
               2 * (k1 * k1 - 1) / a0, (1 - k1 / Q1 + k1 * k1) / a0 };
        const double k2 = std::tan(kPi * 38.13547087602444 / sr), Q2 = 0.5003270373238773;
        a0 = 1 + k2 / Q2 + k2 * k2;
        s2 = { 1, -2, 1, 2 * (k2 * k2 - 1) / a0, (1 - k2 / Q2 + k2 * k2) / a0 };
        block = (int) std::lround(sr * 0.025);       // 25 ms steps keep the meters live
        reset();
    }
    void reset() {
        z = {}; sumK = sumR = 0; n = 0; idx = 0; filled = 0; ringK.fill(0); ringR.fill(0); hist.fill(0); quarter = 0;
        momentary = shortTerm = integrated = rmsDb = peakDb = -100; peak = 0;
    }
    void add(double l, double r) {
        const double v[2] = { l, r };
        for (int c = 0; c < 2; ++c) {
            const double y = run(s2, z[(size_t) c][1], run(s1, z[(size_t) c][0], v[c]));
            sumK += y * y; sumR += 0.5 * v[c] * v[c];
            peak = std::max(peak, std::abs(v[c]));
        }
        if (++n >= block) finish();
    }
    double momentary = -100, shortTerm = -100, integrated = -100, rmsDb = -100, peakDb = -100;
private:
    struct Bq { double b0, b1, b2, a1, a2; };
    static double run(const Bq& q, std::array<double, 2>& s, double x) {
        const double y = q.b0 * x + s[0];
        s[0] = q.b1 * x - q.a1 * y + s[1];
        s[1] = q.b2 * x - q.a2 * y;
        return y;
    }
    static double lufs(double p) { return p > 1e-12 ? -0.691 + 10 * std::log10(p) : -100.0; }
    void finish() {
        ringK[(size_t) idx] = sumK / block; ringR[(size_t) idx] = sumR / block;
        idx = (idx + 1) % kRing; filled = std::min(filled + 1, kRing);
        sumK = sumR = 0; n = 0;
        auto mean = [this](const std::array<double, kRing>& ring, int count) {
            count = std::min(count, filled);
            double s = 0;
            for (int i = 1; i <= count; ++i) s += ring[(size_t) ((idx - i + kRing) % kRing)];
            return count ? s / count : 0.0;
        };
        const double m = mean(ringK, 16);                          // 400 ms
        momentary = lufs(m); shortTerm = lufs(mean(ringK, kRing));  // 3 s
        const double rp = mean(ringR, 12);
        rmsDb = rp > 1e-12 ? 10 * std::log10(rp) : -100.0;
        peakDb = gainToDb(peak);
        if (++quarter < 4) return;                                  // gating still works on 100 ms steps
        quarter = 0;
        if (filled >= 16 && momentary > -70) hist[(size_t) std::clamp((int) ((momentary + 70) * 10), 0, 799)]++;
        // gated programme loudness from a histogram, so memory never grows
        auto gated = [this](int from) {
            double s = 0; double c = 0;
            for (int i = from; i < 800; ++i) if (hist[(size_t) i]) { s += hist[(size_t) i] * std::pow(10.0, (-70 + (i + 0.5) * 0.1 + 0.691) / 10); c += hist[(size_t) i]; }
            return c > 0 ? lufs(s / c) : -100.0;
        };
        const double rough = gated(0);
        integrated = rough > -100 ? gated(std::clamp((int) ((rough - 10 + 70) * 10), 0, 799)) : -100;
    }
    double sr = 48000, sumK = 0, sumR = 0, peak = 0;
    int block = 4800, n = 0, idx = 0, filled = 0;
    Bq s1 {}, s2 {};
    std::array<std::array<std::array<double, 2>, 2>, 2> z {};
    static constexpr int kRing = 120;
    int quarter = 0;
    std::array<double, kRing> ringK {}, ringR {};
    std::array<unsigned, 800> hist {};
};

// ---------------------------------------------------------------- whole chain
struct Params {
    CompParams comp;
    std::array<BandParams, kBands> bands;
    double tilt = 0, smooth = 0, dream = 0, focus = 0.5, spark = 0, sparkMix = 1;
    bool eqPost = true;
    BuffParams buffs;
    LimParams lim;
};

class Engine {
public:
    void prepare(double sr) { dream.prepare(sr); buffs.prepare(sr); spark.prepare(sr); comp.prepare(sr); eq.prepare(sr); smoother.prepare(sr); limiter.prepare(sr); }
    void reset() { dream.reset(); buffs.reset(); spark.reset(); comp.reset(); eq.reset(); smoother.reset(); limiter.reset(); }
    int latency() const { return Saturator::kLatency + Buffs::kLatency + smoother.latency() + limiter.latency(); }

    void process(double& l, double& r, const Params& p) {
        if (!std::isfinite(l)) l = 0;    // a broken plugin upstream must not poison the filters
        if (!std::isfinite(r)) r = 0;
        l = std::clamp(l, -64.0, 64.0);
        r = std::clamp(r, -64.0, 64.0);
        dream.process(l, r, p.dream);
        buffs.drive(l, r, p.buffs);                                   // saturation and WUMBO, ahead of EQ and compression
        spark.process(l, r, p.buffs.on ? p.spark : 0.0, p.sparkMix);
        if (!p.eqPost) eq.process(l, r, p.bands, p.tilt);
        comp.process(l, r, p.comp);
        if (p.eqPost) eq.process(l, r, p.bands, p.tilt);
        buffs.tone(l, r, p.buffs);                                    // warmth and air
        smoother.process(l, r, p.smooth, p.focus);
        limiter.process(l, r, p.lim);
    }
    Dreamcatcher dream;
    Buffs buffs;
    Sparkle spark;
    Compressor comp;
    Equaliser eq;
    Smoother smoother;
    Limiter limiter;
};

} // namespace brother
