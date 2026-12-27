// Brother - audio engine. Plain C++17 (no JUCE) so it can be tested on its own.
// The "models" are original approximations inspired by the character of classic
// hardware. They are not measured emulations.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace brother {

constexpr double kPi = 3.14159265358979323846;
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double gainToDb(double g)  { return 20.0 * std::log10(std::max(g, 1.0e-9)); }
inline double timeCoef(double ms, double sr) { return std::exp(-1.0 / (std::max(ms, 0.001) * 0.001 * sr)); }

// Windowed-sinc low-pass prototype used by the oversampler and true-peak detector.
inline double blackman(double x) { return 0.42 - 0.5 * std::cos(2 * kPi * x) + 0.08 * std::cos(4 * kPi * x); }
inline double sinc(double x) { return std::abs(x) < 1e-12 ? 1.0 : std::sin(kPi * x) / (kPi * x); }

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
    void reset() { in.fill(0); odd.fill(0); even.fill(0); pos = 0; dcX = dcY = last = 0; }

    // amount 0..1, asym adds even harmonics (tube-like).
    double process(double x, double amount, double asym) {
        in[(size_t) pos] = in[(size_t) (pos + kHalf)] = x;
        const double* w = in.data() + pos + 1;                 // oldest .. newest
        double mid = 0;
        for (int i = 0; i < kHalf; ++i) mid += h[(size_t) i] * w[i];
        double a = w[kHalf / 2 - 1], b = mid;                  // the two 2x-rate samples

        if (amount > 1.0e-4) {
            const double drive = 0.9 * amount, bias = asym * amount * 0.25, tb = std::tanh(bias);
            const double norm = 1.0 / (drive * (1.0 - tb * tb));    // unity gain for small signals
            a = (std::tanh(drive * a + bias) - tb) * norm;
            b = (std::tanh(drive * b + bias) - tb) * norm;
        }
        even[(size_t) pos] = a;                                 // delayed to meet the filtered branch
        odd[(size_t) pos] = odd[(size_t) (pos + kHalf)] = b;
        const double* o = odd.data() + pos + 1;
        double f = 0;
        for (int i = 0; i < kHalf; ++i) f += h[(size_t) i] * o[i];
        const double now = 0.5 * (even[(size_t) ((pos + kHalf - (kHalf / 2 - 1)) % kHalf)] + f);
        const double out = last; last = now;                    // pad to a whole 64 samples
        pos = (pos + 1) % kHalf;

        const double dc = out - dcX + 0.9995 * dcY;             // remove offset from asymmetry
        dcX = out; dcY = dc;
        return asym != 0.0 ? dc : out;
    }
private:
    static constexpr int kHalf = kLatency;
    std::array<double, kHalf> h {}, even {};
    std::array<double, 2 * kHalf> in {}, odd {};
    int pos = 0;
    double dcX = 0, dcY = 0, last = 0;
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

// ---------------------------------------------------------------- compressor
enum class CompModel { Manly = 0, Hard, Chad };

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

struct CompParams {
    bool on = true;
    CompModel model = CompModel::Manly;
    double threshold = -18, ratio = 2, attackMs = 30, releaseMs = 250,
           makeup = 0, scHpf = 80, drive = 0.2, mix = 1, width = 1;
};

class Compressor {
public:
    void prepare(double s) { sr = s; reset(); }
    void reset() {
        for (auto& f : hp) f.reset();
        for (auto& s : sat) s.reset();
        for (auto& d : dry) d.fill(0);
        env = 0; gr = 0; slow = 0; pos = 0; meter = 0;
        cWin = cSlow = cAtt = cRel = {}; gMake = gDrive = gMix = gWidth = {}; hpFreq = -1;
    }
    double gainReductionDb() const { return meter; }

    void process(double& l, double& r, const CompParams& p) {
        if (p.scHpf != hpFreq) { hpFreq = p.scHpf; sc = SvfCoefs::make(FilterType::LowCut, hpFreq, 0.707, 0, sr); }
        const double sl = hp[0].process(l, sc), sR = hp[1].process(r, sc);

        double knee, ratio = p.ratio, att = p.attackMs, rel = p.releaseMs, asym, power;
        switch (p.model) {
            case CompModel::Manly:  // vari-mu: very soft knee, ratio rises with level, slow
                knee = 18; att = std::max(att, 20.0); asym = 1.0; power = std::max(sl * sl, sR * sR); break;
            case CompModel::Hard:   // tube + iron: firmer knee, weighted detector
                knee = 8; asym = 0.6; power = 0.5 * std::max(sl * sl, sR * sR) + 0.25 * (sl * sl + sR * sR); break;
            default:                // Chad: clean, precise VCA style
                knee = 3; asym = 0.0; power = std::max(sl * sl, sR * sR); break;
        }
        // Detector: short mean-square window (peak-ish for Chad)
        const double window = p.model == CompModel::Chad ? 2.0 : p.model == CompModel::Hard ? 8.0 : 15.0;
        const double wc = cWin(window, sr);
        env = wc * env + (1 - wc) * power;
        const double level = 10.0 * std::log10(env + 1e-12) + 3.0;
        const double over = level - p.threshold;
        if (p.model == CompModel::Manly) ratio = 1.0 + (ratio - 1.0) * std::clamp(0.4 + over / 12.0, 0.4, 1.6);

        double want = 0;
        const double slope = 1.0 - 1.0 / std::max(ratio, 1.0);
        if (over > knee / 2) want = slope * over;
        else if (over > -knee / 2) want = slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);

        // Program-dependent release: long loud passages recover more slowly.
        const double sc2 = cSlow(800, sr);
        slow = sc2 * slow + (1 - sc2) * want;
        if (p.model != CompModel::Chad) rel *= 1.0 + std::min(slow / 4.0, 1.5);
        // quantised so the slowly moving release does not force an exp() every sample
        const double c = want > gr ? cAtt(att, sr) : cRel(std::round(rel), sr);
        gr = c * gr + (1 - c) * want;
        meter = p.on ? gr : 0;

        const double g = dbToGain(-gr + gMake(p.makeup));
        const double drive = gDrive(p.on ? p.drive : 0.0), mix = gMix(p.mix), width = gWidth(p.width);
        double wl = l * g, wr = r * g;
        wl = sat[0].process(wl, drive, asym);
        wr = sat[1].process(wr, drive, asym);

        // Delay dry signal to line up with the oversampled path.
        const double dl = dry[0][pos], dr = dry[1][pos];
        dry[0][pos] = l; dry[1][pos] = r;
        pos = (pos + 1) % Saturator::kLatency;

        if (!p.on) { l = dl; r = dr; return; }
        l = dl + mix * (wl - dl);
        r = dr + mix * (wr - dr);
        if (p.model == CompModel::Chad) {   // stereo width via mid/side
            const double m = 0.5 * (l + r), s = 0.5 * (l - r) * width;
            l = m + s; r = m - s;
        }
    }
private:
    double sr = 48000, env = 0, gr = 0, slow = 0, meter = 0;
    std::array<Svf, 2> hp;
    SvfCoefs sc;
    double hpFreq = -1;
    Coef cWin, cSlow, cAtt, cRel;
    Glide gMake, gDrive, gMix, gWidth;
    std::array<Saturator, 2> sat;
    std::array<std::array<double, Saturator::kLatency>, 2> dry {};
    int pos = 0;
};

// ---------------------------------------------------------------- 16 band EQ + tilt
constexpr int kBands = 16;
struct BandParams { bool on = false; FilterType type = FilterType::Bell; double freq = 1000, gain = 0, q = 1; };

class Equaliser {
public:
    void prepare(double s) { sr = s; reset(); }
    void reset() { for (auto& b : st) for (auto& f : b) f.reset(); count = 0; primed = false; }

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
            co[i] = SvfCoefs::make(b.type, s.freq, s.q, s.gain, sr);
        }
        tilt += a * (tiltDb - tilt);
        co[kBands]     = SvfCoefs::make(FilterType::LowShelf,  900, 0.4, -tilt, sr);
        co[kBands + 1] = SvfCoefs::make(FilterType::HighShelf, 900, 0.4,  tilt, sr);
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
};

// ---------------------------------------------------------------- SMOOTH: dynamic resonance tamer
// Watches narrow bands from 1.5 to 14 kHz and dips only those that stick out above their neighbours.
class Smoother {
public:
    static constexpr int N = 24;
    void prepare(double s) {
        sr = s;
        attC = timeCoef(3, sr); relC = timeCoef(60, sr);
        for (int i = 0; i < N; ++i) {
            f[(size_t) i] = std::min(1500.0 * std::pow(14000.0 / 1500.0, i / double(N - 1)), sr * 0.45);
            det[(size_t) i] = SvfCoefs::make(FilterType::HighCut, f[(size_t) i], 8.0, 0, sr);
        }
        reset();
    }
    void reset() {
        for (auto& d : detS) d.reset();
        for (auto& c : cutS) for (auto& x : c) x.reset();
        env.fill(0); cut.fill(0); count = 0; idle = true;
        for (int i = 0; i < N; ++i) cutC[(size_t) i] = SvfCoefs::make(FilterType::Bell, f[(size_t) i], 6, 0, sr);
    }
    void process(double& l, double& r, double amount) {
        if (amount <= 0.0 && idle) return;            // costs nothing when SMOOTH is at zero
        idle = false;
        const double mono = 0.5 * (l + r);
        const double a = attC, rl = relC;
        for (int i = 0; i < N; ++i) {
            const auto& c = det[(size_t) i];
            auto& s = detS[(size_t) i];
            // band-pass output of the SVF, normalised to unity at the centre
            const double v3 = mono - s.ic2, v1 = c.a1 * s.ic1 + c.a2 * v3, v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
            s.ic1 = 2 * v1 - s.ic1; s.ic2 = 2 * v2 - s.ic2;
            const double p = v1 * v1 * c.k * c.k;
            auto& e = env[(size_t) i];
            e = p + (p > e ? a : rl) * (e - p);
        }
        if (count == 0) update(amount);
        count = (count + 1) % 32;
        for (int i = 0; i < N; ++i) {
            if (cut[(size_t) i] > -0.01) continue;
            l = cutS[(size_t) i][0].process(l, cutC[(size_t) i]);
            r = cutS[(size_t) i][1].process(r, cutC[(size_t) i]);
        }
    }
private:
    void update(double amount) {
        if (amount <= 0.0 && *std::min_element(cut.begin(), cut.end()) > -0.01) { reset(); return; }
        std::array<double, N> db;
        for (int i = 0; i < N; ++i) db[(size_t) i] = 10 * std::log10(env[(size_t) i] + 1e-12);
        for (int i = 0; i < N; ++i) {
            double sum = 0; int n = 0;
            for (int j = std::max(0, i - 5); j <= std::min(N - 1, i + 5); ++j)
                if (std::abs(i - j) > 1) { sum += db[(size_t) j]; ++n; }
            const double excess = db[(size_t) i] - sum / n - 4.0;
            const double target = db[(size_t) i] > -60 ? -std::clamp(excess * amount, 0.0, 12.0 * amount) : 0.0;
            auto& c = cut[(size_t) i];
            c += 0.25 * (target - c);
            cutC[(size_t) i] = SvfCoefs::make(FilterType::Bell, f[(size_t) i], 6, c, sr);
        }
    }
    double sr = 48000, attC = 0, relC = 0;
    int count = 0;
    bool idle = true;
    std::array<double, N> f {}, env {}, cut {};
    std::array<SvfCoefs, N> det {}, cutC {};
    std::array<Svf, N> detS {};
    std::array<std::array<Svf, 2>, N> cutS {};
};

// ---------------------------------------------------------------- limiter
enum class LimModel { Full = 0, Slam, Future };

struct LimParams {
    bool on = true;
    LimModel model = LimModel::Full;
    double input = 0, releaseMs = 100, ceilingDb = -1.0, color = 0.15;
};

// Look-ahead true-peak limiter. It always runs: switching the limiter section off
// removes its drive and colour but keeps the clip protection.
class Limiter {
public:
    static constexpr int kDet = 32;            // half length of the true-peak interpolator

    void prepare(double s) {
        sr = s;
        look = std::max(8, (int) std::lround(0.004 * sr));
        for (int ph = 0; ph < 3; ++ph) {
            const double frac = (ph + 1) / 4.0;
            for (int k = 0; k < 2 * kDet; ++k) {
                const double t = (k - (kDet - 1)) - frac;   // position relative to the wanted point
                fir[(size_t) ph][(size_t) k] = sinc(t) * blackman((t + kDet) / (2.0 * kDet));
            }
        }
        for (auto& d : delay) d.assign((size_t) latency() + 1, 0.0);
        ringG.assign((size_t) look, 1.0);
        ringR.assign((size_t) look, 1.0);
        dqV.assign((size_t) look + 1, 1.0);
        dqI.assign((size_t) look + 1, 0);
        reset();
    }
    int latency() const { return look - 1 + kDet + Saturator::kLatency; }

    void reset() {
        for (auto& s : sat) s.reset();
        for (auto& h : hist) h.fill(0);
        for (auto& d : delay) std::fill(d.begin(), d.end(), 0.0);
        std::fill(ringG.begin(), ringG.end(), 1.0);
        std::fill(ringR.begin(), ringR.end(), 1.0);
        rsum = look; rel = 1; opto = 0; lastInter = 0; n = 0; head = tail = 0; pos = 0; dpos = 0; meter = 0;
        cOptoA = cOptoR = cRel = {}; gIn = gColor = gCeil = {};
    }
    double gainReductionDb() const { return meter; }

    void process(double& l, double& r, const LimParams& p) {
        const bool on = p.on;
        double in = dbToGain(gIn(on ? p.input : 0.0));
        const double ceilingDb = gCeil(p.ceilingDb);
        double color = on ? p.color : 0.0, asym = 0.0, releaseMs = p.releaseMs;

        if (on && p.model == LimModel::Slam) {       // optical stage ahead of the peak limiter + tube colour
            const double peak = std::max(std::abs(l), std::abs(r)) * in;
            const double want = std::max(0.0, gainToDb(peak) - (ceilingDb - 1.0)) * 0.5;
            const double c = want > opto ? cOptoA(10.0, sr) : cOptoR(releaseMs * 4.0, sr);
            opto = c * opto + (1 - c) * want;
            in *= dbToGain(-opto);
            asym = 1.0; color = std::min(1.0, color * 1.3);
        } else {
            opto = 0;
            if (on && p.model == LimModel::Future) { asym = 0.35; releaseMs *= 1.6; }
        }

        std::array<double, 2> x { sat[0].process(l * in, gColor(color), asym), sat[1].process(r * in, gColor.v, asym) };

        // True-peak estimate around the sample kDet positions back.
        double inter = 0, centre = 0;
        for (int ch = 0; ch < 2; ++ch) {
            auto& h = hist[(size_t) ch];
            h[(size_t) pos] = h[(size_t) (pos + 2 * kDet)] = x[(size_t) ch];
            const double* w = h.data() + pos + 1;            // oldest .. newest
            centre = std::max(centre, std::abs(w[kDet - 1]));
            for (const auto& ph : fir) {
                double s = 0;
                for (int k = 0; k < 2 * kDet; ++k) s += ph[(size_t) k] * w[k];
                inter = std::max(inter, std::abs(s));
            }
        }
        pos = (pos + 1) % (2 * kDet);
        const double peak = std::max({ centre, inter, lastInter });
        lastInter = inter;

        const double ceil = dbToGain(ceilingDb);
        const double target = ceil * 0.989;                  // 0.1 dB safety margin for true peak
        const double need = peak > target ? target / peak : 1.0;

        // Sliding minimum over the look-ahead window.
        const int cap = look + 1;
        while (head != tail && dqV[(size_t) ((tail + cap - 1) % cap)] >= need) tail = (tail + cap - 1) % cap;
        dqV[(size_t) tail] = need; dqI[(size_t) tail] = n; tail = (tail + 1) % cap;
        if (dqI[(size_t) head] <= n - look) head = (head + 1) % cap;
        const double held = dqV[(size_t) head];

        const double rc = cRel(releaseMs, sr);
        rel = std::min(held, 1.0 + (rel - 1.0) * rc);
        const size_t ri = (size_t) (n % look);
        rsum += rel - ringR[ri];
        ringR[ri] = rel;
        const double gain = std::min(1.0, rsum / look);
        ++n;
        meter = -gainToDb(gain) + opto;

        const int size = (int) delay[0].size();
        const int lag = look - 1 + kDet;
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
    double sr = 48000, rsum = 1, rel = 1, opto = 0, lastInter = 0, meter = 0;
    int look = 192, pos = 0, dpos = 0, head = 0, tail = 0;
    long long n = 0;
    std::array<Saturator, 2> sat;
    Coef cOptoA, cOptoR, cRel;
    Glide gIn, gColor, gCeil;
    std::array<std::array<double, 2 * kDet>, 3> fir {};
    std::array<std::array<double, 4 * kDet>, 2> hist {};
    std::array<std::vector<double>, 2> delay;
    std::vector<double> ringG, ringR, dqV;
    std::vector<long long> dqI;
};

// ---------------------------------------------------------------- whole chain
struct Params {
    CompParams comp;
    std::array<BandParams, kBands> bands;
    double tilt = 0, smooth = 0;
    LimParams lim;
};

class Engine {
public:
    void prepare(double sr) { comp.prepare(sr); eq.prepare(sr); smoother.prepare(sr); limiter.prepare(sr); }
    void reset() { comp.reset(); eq.reset(); smoother.reset(); limiter.reset(); }
    int latency() const { return Saturator::kLatency + limiter.latency(); }

    void process(double& l, double& r, const Params& p) {
        if (!std::isfinite(l)) l = 0;    // a broken plugin upstream must not poison the filters
        if (!std::isfinite(r)) r = 0;
        l = std::clamp(l, -64.0, 64.0);
        r = std::clamp(r, -64.0, 64.0);
        comp.process(l, r, p.comp);
        eq.process(l, r, p.bands, p.tilt);
        smoother.process(l, r, p.smooth);
        limiter.process(l, r, p.lim);
    }
    Compressor comp;
    Equaliser eq;
    Smoother smoother;
    Limiter limiter;
};

} // namespace brother
