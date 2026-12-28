// Brother - audio engine. Plain C++17 (no JUCE) so it can be tested on its own.
// The "models" are original approximations inspired by the character of classic
// hardware. They are not measured emulations.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace brother {

constexpr double kPi = 3.14159265358979323846;
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double gainToDb(double g)  { return 20.0 * std::log10(std::max(g, 1.0e-9)); }
inline double timeCoef(double ms, double sr) { return std::exp(-1.0 / (std::max(ms, 0.001) * 0.001 * sr)); }

// Windowed-sinc low-pass prototype used by the oversampler and true-peak detector.
inline double blackman(double x) { return 0.42 - 0.5 * std::cos(2 * kPi * x) + 0.08 * std::cos(4 * kPi * x); }
inline double sinc(double x) { return std::abs(x) < 1e-12 ? 1.0 : std::sin(kPi * x) / (kPi * x); }

// Filter sum with four running totals, so the processor can work on several taps at once (n is a multiple of 4).
inline double dot(const double* a, const double* b, int n) {
    double s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    for (int i = 0; i < n; i += 4) { s0 += a[i] * b[i]; s1 += a[i+1] * b[i+1]; s2 += a[i+2] * b[i+2]; s3 += a[i+3] * b[i+3]; }
    return (s0 + s1) + (s2 + s3);
}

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

// ---------------------------------------------------------------- 2x oversampled saturation
// Half-band filters: half the taps are zero, so this is cheap. Delay is exactly kLatency samples.
class Saturator {
public:
    static constexpr int kLatency = 64;

    Saturator() {
        double sum = 0;
        for (int i = 0; i < kHalf; ++i) {
            const double t = 2 * i + 1 - kHalf;               // odd offsets from the centre
            h[(size_t) i] = sinc(t * 0.5) * blackman((t + kLatency + 0.5) / (2 * kLatency + 1.0));
            sum += h[(size_t) i];
        }
        for (auto& v : h) v /= sum;
        reset();
    }
    void reset() { in.fill(0); odd.fill(0); even.fill(0); clean.fill(0); soft.reset(); cross = power = 0; pos = 0; dcX = dcY = last = adaa = 0; }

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
        const double out = last; last = now;                   // pad to a whole 64 samples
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
        double drive = 0, bias = 0, tb = 0, norm = 1;
        const bool active = amount > 1.0e-4;
        if (active) {
            drive = 5.5 * std::pow(amount, 1.3); bias = asym * amount * 0.45; tb = std::tanh(bias);
            norm = ref / std::max(std::tanh(drive * ref + bias) - tb, 1.0e-9);
        }
        const double out = processWith(x, [&](double s) {
            const double prev = adaa; adaa = s;
            if (!active) return s;
            auto F = [&](double u) { const double z = std::abs(drive * u + bias); return (z + std::log1p(std::exp(-2 * z)) - 0.6931471805599453) / drive - tb * u; };
            const double d = s - prev, m = 0.5 * (s + prev), lin = norm * drive * (1 - tb * tb);
            const double avg = std::abs(d) > 1.0e-5 ? (F(s) - F(prev)) / d * norm : (std::tanh(drive * m + bias) - tb) * norm;
            return lin * s + (avg - lin * m);                  // only the harmonics are averaged: no dulling
        });
        // Like transformer iron: whatever the drive adds is rolled off at the top, so it blurs instead of fizzing.
        // g is how loud the clean note is inside the output; what is left over is the distortion.
        const double lin = active ? norm * drive * (1 - tb * tb) : 1.0;
        cross += track * (out * dry - cross); power += track * (dry * dry - power);
        const double g = (cross + 1.0e-7 * lin) / (power + 1.0e-7);
        const double warm = g * dry + soft.process(out - g * dry, softC);
        const double dc = warm - dcX + 0.9995 * dcY;           // remove offset from asymmetry
        dcX = warm; dcY = dc;
        return asym != 0.0 ? dc : warm;
    }
private:
public:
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
};

// Remembers the last exp() so steady settings cost nothing.
struct Coef {
    double ms = -1, value = 0;
    double operator()(double m, double sr) { if (m != ms) { ms = m; value = timeCoef(m, sr); } return value; }
};
// Glides a control to its new value to avoid zipper noise.
struct Glide {
    double v = 0; bool set = false;
    double operator()(double target) { if (!set) { v = target; set = true; } v += 0.002 * (target - v); return v; }
};

// ---------------------------------------------------------------- compressor
enum class CompModel { Manly = 0, Hard, Chad };

// Generic controls. The plugin translates each model's own front panel into these.
struct CompParams {
    bool on = true;
    CompModel model = CompModel::Manly;
    double inDb = 0, threshold = -18, ratio = 2, attackMs = 30, releaseMs = 400, outDb = 0;
    double scFreq = 20;  int scType = 0;        // 0 high-pass, 1 low-pass, 2 band-pass, 3 presence bump
    double drive = 0.2, mix = 1, width = 1;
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
        env = gr = slow = meter = fbL = fbR = 0; pos = 0; count = 0;
        cWin = cSlow = cAtt = cRel = {}; gIn = gOut = gDrive = gMix = gWidth = {};
    }
    double gainReductionDb() const { return meter; }

    void process(double& l, double& r, const CompParams& p) {
        if (count == 0) design(p);
        count = (count + 1) % 32;
        const double rawL = l, rawR = r, in = dbToGain(gIn(p.inDb));
        const double xl = l * in, xr = r * in;

        const bool ff = p.feedForward;
        const double sl = sc[0].process(ff ? xl : fbL, scC), sR = sc[1].process(ff ? xr : fbR, scC);

        double knee, ratio = p.ratio, att = p.attackMs, rel = p.releaseMs, asym, power, window;
        switch (p.model) {
            case CompModel::Manly:
                knee = p.limitMode ? 8 : 18; asym = 1.0; window = 12; power = std::max(sl * sl, sR * sR);
                ratio = p.limitMode ? (gr > 12 ? 20.0 : 4.0) : 1.5;
                break;
            case CompModel::Hard:
                knee = 8; asym = 0.6; window = 6; power = 0.5 * std::max(sl * sl, sR * sR) + 0.25 * (sl * sl + sR * sR);
                break;
            default:
                knee = 3; asym = 0.15; window = 2; power = std::max(sl * sl, sR * sR);
                break;
        }
        const double wc = cWin(window, sr);
        env = wc * env + (1 - wc) * power;
        const double over = 10.0 * std::log10(env + 1e-12) + 3.0 - p.threshold;

        double want = 0;
        const double slope = 1.0 - 1.0 / std::max(ratio, 1.0);
        if (over > knee / 2) want = slope * over;
        else if (over > -knee / 2) want = slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
        if (!ff) want = std::min(want * 1.6, 30.0);        // feedback loop sees its own reduction
        if (p.model == CompModel::Manly) want *= std::clamp(0.7 + over / 30.0, 0.7, 1.25);

        const double sc2 = cSlow(800, sr);
        slow = sc2 * slow + (1 - sc2) * want;
        if (p.model != CompModel::Chad) rel *= 1.0 + std::min(slow / 8.0, 0.75);
        if (p.autoAttack && want - gr > 2) att = std::max(att * 0.15, 0.3);
        if (p.autoRelease && gr - want > 2) rel *= 0.3;
        const double c = want > gr ? cAtt(att, sr) : cRel(std::round(rel), sr);
        gr = c * gr + (1 - c) * want;
        meter = p.on ? gr : 0;

        const double g = dbToGain(-gr);
        fbL = xl * g; fbR = xr * g;
        const double drive = gDrive(p.on ? std::min(1.0, p.drive + (p.transformer ? 0.12 : 0.0)) : 0.0);
        double w[2] = { sat[0].process(fbL, drive, asym, 0.2), sat[1].process(fbR, drive, asym, 0.2) };

        const double out = dbToGain(gOut(p.outDb)), clip = dbToGain(p.clipDb);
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
    Coef cWin, cSlow, cAtt, cRel;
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
    void reset() { for (auto& b : st) for (auto& f : b) f.reset(); made = {}; count = 0; primed = false; }

    void process(double& l, double& r, const std::array<BandParams, kBands>& bands, double tiltDb) {
        if (count == 0) update(bands, tiltDb);
        count = (count + 1) % 16;
        for (int i = 0; i < kBands + 2; ++i) {
            if (!active[i]) continue;
            l = st[i][0].process(l, co[i]);
            r = st[i][1].process(r, co[i]);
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
            if (b.on && !active[i]) { st[i][0].reset(); st[i][1].reset(); }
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
    std::array<std::array<Svf, 2>, kBands + 2> st {};
    std::array<bool, kBands + 2> active {};
    std::array<BandParams, kBands> sm {};
    std::array<std::array<double, 4>, kBands> made {};
    double madeTilt = 0;
};

// ---------------------------------------------------------------- SMOOTH: spectral resonance suppressor
// Every few milliseconds it compares each frequency with the average of its neighbourhood
// and turns down whatever sticks out. Left and right share one complex FFT, so it stays light.
class Smoother {
public:
    void prepare(double s) {
        sr = s;
        N = sr <= 50000 ? 2048 : sr <= 100000 ? 4096 : 8192;
        hop = N / 4;
        win.resize((size_t) N); tw.resize((size_t) N / 2); rev.resize((size_t) N); z.resize((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = std::sin(kPi * i / N);
        for (int i = 0; i < N / 2; ++i) tw[(size_t) i] = std::polar(1.0, -2 * kPi * i / N);
        for (int i = 0, j = 0; i < N; ++i) {
            rev[(size_t) i] = j;
            int bit = N >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j |= bit;
        }
        for (auto* v : { &inL, &inR, &accL, &accR }) v->assign((size_t) N, 0.0);
        for (auto* v : { &pw, &db, &red, &target }) v->assign((size_t) N / 2 + 1, 0.0);
        sum.assign((size_t) N / 2 + 2, 0.0);
        reset();
    }
    void reset() {
        for (auto* v : { &inL, &inR, &accL, &accR, &pw, &red }) std::fill(v->begin(), v->end(), 0.0);
        pos = since = warm = 0; fade = 0; active = false; ++frames;
    }
    int latency() const { return N; }

    // Current cut at a given frequency in dB (positive = turned down), for the display.
    double reductionAt(double freq) const {
        const int k = std::clamp((int) std::lround(freq * N / sr), 0, N / 2);
        return red[(size_t) k];
    }
    unsigned frameCount() const { return frames; }
    // Deepest cut anywhere between two frequencies, so the display never misses a narrow one.
    double deepestBetween(double lo, double hi) const {
        const int a = std::clamp((int) std::lround(lo * N / sr), 0, N / 2), b = std::clamp((int) std::lround(hi * N / sr), a, N / 2);
        double most = 0;
        for (int k = a; k <= b; ++k) most = std::max(most, red[(size_t) k]);
        return most;
    }

    void process(double& l, double& r, double amount, double focus = 0.5) {
        const double dryL = inL[(size_t) pos], dryR = inR[(size_t) pos];   // exactly N samples old
        inL[(size_t) pos] = l; inR[(size_t) pos] = r;
        const double wetL = accL[(size_t) pos], wetR = accR[(size_t) pos];
        accL[(size_t) pos] = accR[(size_t) pos] = 0;
        pos = (pos + 1) & (N - 1);

        if (amount > 0 && !active) { active = true; warm = 0; since = 0; }
        if (active) {
            if (++since >= hop) { since = 0; frame(amount, std::clamp(focus, 0.0, 1.0)); }
            if (warm < N + hop) ++warm;
        }
        const double goal = active && warm >= N ? 1.0 : 0.0;       // fade in once the buffers are full
        fade += std::clamp(goal - fade, -1.0 / 512, 1.0 / 512);
        l = dryL + fade * (wetL - dryL);
        r = dryR + fade * (wetR - dryR);
    }
private:
    void fft(bool inverse) {
        for (int i = 0; i < N; ++i) if (i < rev[(size_t) i]) std::swap(z[(size_t) i], z[(size_t) rev[(size_t) i]]);
        for (int len = 2; len <= N; len <<= 1) {
            const int half = len >> 1, step = N / len;
            for (int i = 0; i < N; i += len)
                for (int j = 0; j < half; ++j) {
                    const auto w = tw[(size_t) (j * step)];
                    const double wr = w.real(), wi = inverse ? -w.imag() : w.imag();
                    auto& a = z[(size_t) (i + j)];
                    auto& b = z[(size_t) (i + j + half)];
                    const std::complex<double> t(b.real() * wr - b.imag() * wi, b.real() * wi + b.imag() * wr);
                    b = a - t; a += t;
                }
        }
    }
    void frame(double amount, double focus) {
        for (int i = 0; i < N; ++i) {
            const size_t j = (size_t) ((pos + i) & (N - 1));
            z[(size_t) i] = { inL[j] * win[(size_t) i], inR[j] * win[(size_t) i] };
        }
        fft(false);
        const int H = N / 2;
        const double att = std::exp(-hop / (0.006 * sr)), rel = std::exp(-hop / (0.110 * sr));
        const double norm = 1.0 / (double(N) * N);
        sum[0] = 0;
        for (int k = 0; k <= H; ++k) {
            const double p = (std::norm(z[(size_t) k]) + std::norm(z[(size_t) ((N - k) & (N - 1))])) * norm;
            auto& s = pw[(size_t) k];
            s = p + (p > s ? att : rel) * (s - p);
            db[(size_t) k] = 10 * std::log10(s + 1e-14);
            sum[(size_t) k + 1] = sum[(size_t) k] + db[(size_t) k];
        }
        const double thresh = 10.0 - 4.0 * amount, depth = 0.45 + 0.4 * amount, limit = 10.0 * amount;
        for (int k = 0; k <= H; ++k) {
            const double f = k * sr / N;
            // FOCUS narrows the neighbourhood too, so only the peaks themselves count as sticking out.
            const int lo = std::max(0, k - std::max(6, (int) (k * (0.42 - 0.24 * focus)))), hi = std::min(H, k + std::max(6, (int) (k * (0.55 - 0.30 * focus))));
            const double env = (sum[(size_t) hi + 1] - sum[(size_t) lo]) / (hi - lo + 1);
            const double weight = std::clamp((f - 120.0) / 380.0, 0.0, 1.0) * std::clamp((20000.0 - f) / 3000.0, 0.0, 1.0);
            // A little extra attention where harshness piles up: around 4k, 8k and 16k.
            double pile = 0;
            if (f > 3000.0) for (double c : { 4000.0, 8000.0, 16000.0 }) { const double d = std::log2(f / c) / 0.22; pile += std::exp(-d * d); }
            const double excess = db[(size_t) k] - env - (thresh - 1.2 * pile);
            target[(size_t) k] = db[(size_t) k] > -100 ? std::min(std::max(excess, 0.0) * depth * (1 + 0.2 * pile), limit * (1 + 0.2 * pile)) * weight : 0.0;
        }
        // Width of each cut: broad skirts at FOCUS 0, just the offending frequency at 100.
        const double spread = 0.12 * (1 - focus) * (1 - focus) + 0.002;
        for (int pass = 0; pass < 2; ++pass) {
            double carry = 0;
            for (int i = 0; i <= H; ++i) {
                const int k = pass == 0 ? i : H - i;
                if (carry > 0.01) carry *= std::exp(-1.0 / (spread * k + 0.35)); else carry = 0;
                carry = std::max(carry, target[(size_t) k]);
                target[(size_t) k] = carry;
            }
        }
        const double up = std::exp(-hop / (0.015 * sr)), down = std::exp(-hop / (0.120 * sr));
        double most = 0;
        for (int k = 0; k <= H; ++k) {
            const double t = target[(size_t) k];
            auto& v = red[(size_t) k];
            v = t + (t > v ? up : down) * (v - t);
            most = std::max(most, v);
            const double g = std::pow(10.0, -v / 20.0);
            z[(size_t) k] *= g;
            if (k > 0 && k < H) z[(size_t) (N - k)] *= g;
        }
        fft(true);
        const double scale = 0.5 / N;                              // inverse FFT and 4x overlap
        for (int i = 0; i < N; ++i) {
            const size_t j = (size_t) ((pos + i) & (N - 1));
            accL[j] += z[(size_t) i].real() * win[(size_t) i] * scale;
            accR[j] += z[(size_t) i].imag() * win[(size_t) i] * scale;
        }
        ++frames;
        if (amount <= 0 && most < 0.05) { active = false; std::fill(red.begin(), red.end(), 0.0); }
    }
    double sr = 48000, fade = 0;
    int N = 2048, hop = 512, pos = 0, since = 0, warm = 0;
    bool active = false;
    unsigned frames = 0;
    std::vector<double> win, inL, inR, accL, accR, pw, db, red, target, sum;
    std::vector<std::complex<double>> tw, z;
    std::vector<int> rev;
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
    double transient = 0, width = 1;         // Future
    double lookMs = 4;                       // look-ahead, up to 8 ms; latency stays the same
};

// Look-ahead true-peak limiter. It always runs: switching the limiter section off
// removes its drive and colour but keeps the clip protection.
class Limiter {
public:
    static constexpr int kDet = 32;            // half length of the true-peak interpolator

    void prepare(double s) {
        sr = s;
        for (auto& x : sat) x.prepare(s);
        maxLook = std::max(16, (int) std::lround(0.008 * sr));
        look = std::clamp((int) std::lround(0.004 * sr), 8, maxLook);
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
        reset();
    }
    int latency() const { return maxLook - 1 + kDet + Saturator::kLatency; }

    void reset() {
        for (auto& s : sat) s.reset();
        for (auto& h : hist) h.fill(0);
        for (auto& d : delay) std::fill(d.begin(), d.end(), 0.0);
        for (auto* v : { &needRing, &relRing, &gainRing }) std::fill(v->begin(), v->end(), 1.0);
        hold = 1; lift = 0;
        cHoldA = cHoldR = cLiftA = cLiftR = {};
        rsum = look; rel = 1; opto = 0; lastInter = 0; n = 0; head = tail = 0; pos = 0; dpos = 0; meter = 0;
        cOptoA = cOptoR = cRel = cFetA = cFetR = cFast = cSlowT = {}; gIn = gColor = gCeil = gOut = gWidth = gMake = {};
        for (auto& f : scF) f.reset();
        fet = fast = slowEnv = 0; inPk = 0; count = 0;
    }
    double gainReductionDb() const { return meter; }
    double optoReductionDb() const { return opto; }
    double fetReductionDb() const { return fet; }

    void process(double& l, double& r, const LimParams& p) {
        const bool on = p.on;
        const int wanted = std::clamp((int) std::lround(p.lookMs * 0.001 * sr), 8, maxLook);
        if (wanted != look) setLook(wanted);
        double in = dbToGain(gIn(on ? p.input : 0.0));
        const double ceilingDb = gCeil(p.ceilingDb);
        double color = on ? p.color : 0.0, releaseMs = p.releaseMs;
        double a = l * in, b = r * in;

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
        if (on && p.model == LimModel::Future) {
            const double pk = std::max(std::abs(a), std::abs(b));
            const double cf = cFast(8.0, sr), cs = cSlowT(120.0, sr);
            fast = std::max(pk, cf * fast + (1 - cf) * pk);
            slowEnv = cs * slowEnv + (1 - cs) * pk;
            double goal = 0;                              // lift onsets back up, smoothly
            if (p.transient > 0 && slowEnv > 1e-4) goal = 3.0 * p.transient * std::clamp((fast / (slowEnv * 2.5)) - 1.0, 0.0, 1.0);
            const double cl = goal > lift ? cLiftA(3.0, sr) : cLiftR(60.0, sr);
            lift = goal + cl * (lift - goal);
            if (lift > 0.001) { const double gl = dbToGain(lift); a *= gl; b *= gl; }
            const double width = gWidth(p.width), m = 0.5 * (a + b), s = 0.5 * (a - b) * width;
            a = m + s; b = m - s;
        }

        std::array<double, 2> x { sat[0].process(a, gColor(color), p.asym), sat[1].process(b, gColor.v, p.asym) };
        const double outGain = dbToGain(gOut(on ? p.output : 0.0));
        const double clipAt = dbToGain(ceilingDb + 1.0);
        for (auto& v : x) {
            v *= outGain;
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
            for (const auto& ph : fir) {
                const double s = dot(ph.data(), w, 2 * kDet);
                inter = std::max(inter, std::abs(s));
            }
        }
        pos = (pos + 1) % (2 * kDet);
        const double peak = std::max({ centre, inter, lastInter });
        lastInter = inter;

        const double ceil = dbToGain(ceilingDb);
        const double target = ceil * 0.973;                  // 0.24 dB safety margin for true peak
        const double need = peak > target ? target / peak : 1.0;

        // Sliding minimum over the look-ahead window.
        const size_t slot = (size_t) (n % maxLook);
        needRing[slot] = need;
        push(need, n);
        while (dqI[(size_t) head] <= n - look) head = (head + 1) % (maxLook + 1);
        const double held = dqV[(size_t) head];

        const double rc = cRel(releaseMs, sr);
        rel = std::min(held, 1.0 + (rel - 1.0) * rc);
        double use = rel;
        if (on && p.model == LimModel::Future) {      // a second, slower stage rides sustained level to stop pumping
            const double ch = held < hold ? cHoldA(60.0, sr) : cHoldR(500.0, sr);
            hold = held + ch * (hold - held);
            use = std::min(rel, hold);
        } else hold = 1.0;
        rsum += use - relRing[(size_t) ((n - look + maxLook) % maxLook)];
        relRing[slot] = use;
        gainRing[slot] = std::min(1.0, rsum / look);
        // A shorter window is delayed to match, so the latency never changes.
        const double gain = gainRing[(size_t) ((n - (maxLook - look) + maxLook) % maxLook)];
        ++n;
        meter = -gainToDb(gain) + opto + fet;

        const int size = (int) delay[0].size();
        const int lag = maxLook - 1 + kDet;
        std::array<double, 2> y;
        for (int ch = 0; ch < 2; ++ch) {
            delay[(size_t) ch][(size_t) dpos] = x[(size_t) ch];
            y[(size_t) ch] = delay[(size_t) ch][(size_t) ((dpos + size - lag) % size)] * gain;
            // Last line of defence: nothing may leave above the ceiling.
            y[(size_t) ch] = std::clamp(y[(size_t) ch], -ceil, ceil);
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
    double sr = 48000, rsum = 1, rel = 1, opto = 0, lastInter = 0, meter = 0;
    int look = 192, pos = 0, dpos = 0, head = 0, tail = 0;
    long long n = 0;
    std::array<Saturator, 2> sat;
    Coef cOptoA, cOptoR, cRel, cFetA, cFetR, cFast, cSlowT;
    Glide gIn, gColor, gCeil, gOut, gWidth, gMake;
    std::array<Svf, 2> scF;
    SvfCoefs scC;
    double fet = 0, fast = 0, slowEnv = 0, inPk = 0;
    int count = 0;
    std::array<std::array<double, 2 * kDet>, 3> fir {};
    std::array<std::array<double, 4 * kDet>, 2> hist {};
    std::array<std::vector<double>, 2> delay;
    std::vector<double> needRing, relRing, gainRing, dqV;
    int maxLook = 384;
    double hold = 1, lift = 0;
    Coef cHoldA, cHoldR, cLiftA, cLiftR;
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

// ---------------------------------------------------------------- BUFFS: saturation, warmth, air
enum class SatStyle { Area51 = 0, Analog, Tube };
struct BuffParams {
    bool on = false;
    SatStyle style = SatStyle::Area51;
    double sat = 0, color = 0.5, hpHz = 20, warmth = 0, air = 0;     // sat, color, warmth, air are 0..1
    double mix = 1;                                                  // how much of the saturation is blended in
};

class Buffs {
public:
    void prepare(double s) { sr = s; reset(); }
    void reset() {
        for (auto& c : ch) c = {};
        satG = colG = warmG = airG = mixG = {}; count = 0; awake = 0;
    }
    void process(double& l, double& r, const BuffParams& p) {
        const double sat = satG(p.on ? p.sat : 0.0), color = colG(p.color);
        const double warm = warmG(p.on ? p.warmth : 0.0), air = airG(p.on ? p.air : 0.0);
        if (count == 0) {
            design(p, color, warm, air);
            const double m = Shaper::level(sat, p.style);
            for (auto& c : ch) c.sat.makeup = m;
        }
        count = (count + 1) % 32;
        double v[2] = { l, r };
        const bool idle = sat < 1.0e-5;
        awake = idle ? 0 : std::min(awake + 1, 256);
        const double blend = mixG(p.mix) * std::min(1.0, sat * 12.0) * std::clamp((awake - 128) / 128.0, 0.0, 1.0);
        for (int i = 0; i < 2; ++i) {
            auto& c = ch[(size_t) i];
            // Only the change made by the saturator is filtered by COLOR and added back.
            double in = c.hp.process(v[i], hpC);
            in = c.tiltLo.process(c.tiltHi.process(in, preHi), preLo);
            double shaped = in;
            if (idle) c.sat.os.idle(in); else shaped = c.sat.run(in, sat, p.style);
            double diff = shaped - c.delayDry(in);                    // harmonics and compression only
            if (idle) diff = 0;
            diff = c.postHi.process(c.postLo.process(diff, postLo), postHi);
            diff = c.soften.process(diff, softC);
            double y = c.delayMain(v[i]) + diff * blend;
            y = c.warm.process(y, warmC);
            y = c.air.process(y, airC);
            y = c.airDip.process(y, airDipC);
            v[i] = y;
        }
        l = v[0]; r = v[1];
    }
    static constexpr int kLatency = Saturator::kLatency;
private:
    struct Shaper {                                                   // 2x oversampled, anti-aliased valve stages
        Saturator os;
        double x1 = 0, x2 = 0, x3 = 0;
        static double lc(double v) { v = std::abs(v); return v + std::log1p(std::exp(-2 * v)) - 0.6931471805599453; }
        // One anti-aliased stage: returns x plus the smoothed nonlinear part.
        template <class F, class A>
        static double stage(double x, double& last, F f, A F1) {
            const double d = x - last;
            const double y = std::abs(d) > 1.0e-5 ? (F1(x) - F1(last)) / d - 0.5 * (x + last) : f(0.5 * (x + last)) - 0.5 * (x + last);
            last = x;
            return x + y;
        }
        // Gain that keeps a -12 dB note at the same level, from the valve curves themselves.
        static double level(double amount, SatStyle style) {
            if (amount < 1.0e-4) return 1.0;
            const double drive = 0.05 + 6.0 * amount * amount;
            auto v = [](double u, double k, double b) { const double tb = std::tanh(b); return (std::tanh(k * u + b) - tb) / (k * (1 - tb * tb)); };
            auto curve = [&](double s) {
                if (style == SatStyle::Area51) return v(v(s, drive * 0.75, 0.08), drive * 0.55, 0.35) + 0.25 * amount * (v(s, drive * 1.6, 0.2) - s);
                if (style == SatStyle::Analog) return v(v(s, drive * 0.6, 0.55), drive * 0.5, 0.0);
                const double k = drive * 1.3, b = 0.45, a = 1 + b, z = k * s + b;
                return (z / (1 + std::abs(z)) - b / a) / (k / (a * a));
            };
            const double ref = 0.25, out = 0.5 * (curve(ref) - curve(-ref));
            return std::pow(ref / std::max(out, 1.0e-6), 0.9);
        }
        double makeup = 1;
        double run(double x, double amount, SatStyle style) {
            return os.processWith(x, [&](double s) {
                if (amount < 1.0e-4) return s;
                const double drive = 0.05 + 6.0 * amount * amount;
                auto valve = [](double v, double& last, double k, double b) {          // tanh valve with bias
                    const double tb = std::tanh(b), slope = k * (1 - tb * tb);
                    return stage(v, last, [=](double u) { return (std::tanh(k * u + b) - tb) / slope; },
                                 [=](double u) { return (lc(k * u + b) / k - tb * u) / slope; });
                };
                double y = s;
                if (style == SatStyle::Area51) {          // pentode into triode, plus a parallel valve
                    y = valve(y, x1, drive * 0.75, 0.08);
                    y = valve(y, x2, drive * 0.55, 0.35);
                    y += 0.25 * amount * (valve(s, x3, drive * 1.6, 0.2) - s);
                } else if (style == SatStyle::Analog) {   // class A preamp into iron
                    y = valve(y, x1, drive * 0.6, 0.55);
                    y = valve(y, x2, drive * 0.5, 0.0);
                } else {                                  // tube: rounder knee, rich in 2nd harmonic
                    const double k = drive * 1.3, b = 0.45, a = 1 + std::abs(b), f0 = b / a, slope = k / (a * a);
                    y = stage(y, x1, [=](double u) { const double z = k * u + b; return (z / (1 + std::abs(z)) - f0) / slope; },
                              [=](double u) { const double z = k * u + b; return ((std::abs(z) - std::log1p(std::abs(z))) / k - f0 * u) / slope; });
                }
                return y * makeup;
            });
        }
    };
    struct Channel {
        Shaper sat;
        Svf hp, tiltLo, tiltHi, postLo, postHi, soften, warm, air, airDip;
        std::array<double, kLatency> a {}, b {};
        int i = 0, j = 0;
        double delayDry(double x)  { const double y = a[(size_t) i]; a[(size_t) i] = x; i = (i + 1) % kLatency; return y; }
        double delayMain(double x) { const double y = b[(size_t) j]; b[(size_t) j] = x; j = (j + 1) % kLatency; return y; }
    };
    void design(const BuffParams& p, double color, double warm, double air) {
        const double dark = std::max(0.0, 0.5 - color) * 2, bright = std::max(0.0, color - 0.5) * 2;
        hpC     = SvfCoefs::make(FilterType::LowCut, p.hpHz, 0.707, 0, sr);
        preLo   = SvfCoefs::make(FilterType::LowShelf, 350, 0.6, 5.0 * dark - 4.0 * bright, sr);
        preHi   = SvfCoefs::make(FilterType::HighShelf, 3500, 0.6, 5.0 * bright - 4.0 * dark, sr);
        postLo  = SvfCoefs::make(FilterType::LowShelf, 450, 0.5, 4.0 * dark - 8.0 * bright, sr);
        postHi  = SvfCoefs::make(FilterType::HighShelf, 5000, 0.5, 5.0 * bright - 10.0 * dark, sr);
        softC   = SvfCoefs::make(FilterType::HighCut, 17000 + 3000 * bright, 0.6, 0, sr);
        warmC   = SvfCoefs::make(FilterType::LowShelf, 90, 0.75, 6.0 * warm, sr);       // weight from 20 to about 140 Hz
        airC    = SvfCoefs::make(FilterType::HighShelf, 12000, 0.95, 10.0 * air, sr);  // sheen above 10k
        airDipC = SvfCoefs::make(FilterType::Bell, 8000, 1.1, -2.0 * air, sr);         // keeps the harsh zone down
    }
    double sr = 48000;
    int count = 0, awake = 0;
    Glide satG, colG, warmG, airG, mixG;
    std::array<Channel, 2> ch;
    SvfCoefs hpC, preLo, preHi, postLo, postHi, softC, warmC, airC, airDipC;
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
        block = (int) std::lround(sr * 0.1);
        reset();
    }
    void reset() {
        z = {}; sumK = sumR = 0; n = 0; idx = 0; filled = 0; ringK.fill(0); ringR.fill(0); hist.fill(0);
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
        idx = (idx + 1) % 30; filled = std::min(filled + 1, 30);
        sumK = sumR = 0; n = 0;
        auto mean = [this](const std::array<double, 30>& ring, int count) {
            count = std::min(count, filled);
            double s = 0;
            for (int i = 1; i <= count; ++i) s += ring[(size_t) ((idx - i + 30) % 30)];
            return count ? s / count : 0.0;
        };
        const double m = mean(ringK, 4);
        momentary = lufs(m); shortTerm = lufs(mean(ringK, 30));
        const double rp = mean(ringR, 3);
        rmsDb = rp > 1e-12 ? 10 * std::log10(rp) : -100.0;
        peakDb = gainToDb(peak);
        if (filled >= 4 && momentary > -70) hist[(size_t) std::clamp((int) ((momentary + 70) * 10), 0, 799)]++;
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
    std::array<double, 30> ringK {}, ringR {};
    std::array<unsigned, 800> hist {};
};

// ---------------------------------------------------------------- whole chain
struct Params {
    CompParams comp;
    std::array<BandParams, kBands> bands;
    double tilt = 0, smooth = 0, dream = 0, focus = 0.5;
    bool eqPost = true;
    BuffParams buffs;
    LimParams lim;
};

class Engine {
public:
    void prepare(double sr) { dream.prepare(sr); buffs.prepare(sr); comp.prepare(sr); eq.prepare(sr); smoother.prepare(sr); limiter.prepare(sr); }
    void reset() { dream.reset(); buffs.reset(); comp.reset(); eq.reset(); smoother.reset(); limiter.reset(); }
    int latency() const { return Saturator::kLatency + Buffs::kLatency + smoother.latency() + limiter.latency(); }

    void process(double& l, double& r, const Params& p) {
        if (!std::isfinite(l)) l = 0;    // a broken plugin upstream must not poison the filters
        if (!std::isfinite(r)) r = 0;
        l = std::clamp(l, -64.0, 64.0);
        r = std::clamp(r, -64.0, 64.0);
        dream.process(l, r, p.dream);
        if (!p.eqPost) eq.process(l, r, p.bands, p.tilt);
        comp.process(l, r, p.comp);
        if (p.eqPost) eq.process(l, r, p.bands, p.tilt);
        buffs.process(l, r, p.buffs);
        smoother.process(l, r, p.smooth, p.focus);
        limiter.process(l, r, p.lim);
    }
    Dreamcatcher dream;
    Buffs buffs;
    Compressor comp;
    Equaliser eq;
    Smoother smoother;
    Limiter limiter;
};

} // namespace brother
