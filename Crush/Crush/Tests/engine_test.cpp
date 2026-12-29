// Stress test: does anything ever leave Brother above the ceiling?
#include "../Source/Engine.h"
#include <cstdio>
#include <random>
using namespace brother;

// Independent, longer 8x interpolator to measure true peak of the output.
static double truePeak(const std::vector<double>& x) {
    constexpr int H = 48;
    static double k[8][2 * H];
    for (int p = 0; p < 8; ++p)
        for (int i = 0; i < 2 * H; ++i) {
            double t = (i - (H - 1)) - p / 8.0;
            k[p][i] = sinc(t) * blackman((t + H) / (2.0 * H));
        }
    double m = 0;
    for (size_t n = 0; n + 2 * H < x.size(); ++n)
        for (int p = 0; p < 8; ++p) {
            double s = 0;
            for (int i = 0; i < 2 * H; ++i) s += k[p][i] * x[n + i];
            m = std::max(m, std::abs(s));
        }
    return m;
}

static double signalAt(int kind, int n, double sr, std::mt19937& rng) {
    std::uniform_real_distribution<double> u(-1, 1);
    switch (kind) {
        case 0: return u(rng);                                                   // white noise
        case 1: return std::sin(2 * kPi * 50 * n / sr);                          // sub
        case 2: return std::sin(2 * kPi * 0.25 * n + kPi / 4);                   // worst-case inter-sample
        case 3: return (n / 37) % 2 ? 1.0 : -1.0;                                // square
        case 4: return n % 4801 == 0 ? 1.0 : 0.0;                                // clicks
        default: return std::sin(2 * kPi * 997 * n / sr) * ((n / 9600) % 2 ? 1 : 0.01); // bursts
    }
}

int main() {
    int failures = 0;
    double worstSample = -100, worstTrue = -100;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    for (int cm = 0; cm < 3; ++cm)
    for (int lm = 0; lm < 3; ++lm)
    for (int kind = 0; kind < 6; ++kind)
    for (int hot = 0; hot < 2; ++hot) {
        Engine e; e.prepare(sr);
        Params p;
        p.comp.model = (CompModel) cm; p.comp.outDb = 12; p.comp.transformer = true; p.comp.tone = 1; p.comp.tiltDb = 4; p.comp.feedForward = hot != 0; p.comp.drive = 1; p.comp.attackMs = 0.1; p.comp.releaseMs = 20;
        p.lim.model = (LimModel) lm; p.lim.input = hot ? 24 : 6; p.lim.color = 1; p.lim.asym = 1; p.lim.releaseMs = hot ? 5 : 200; p.lim.output = hot ? 12 : 0;
        p.lim.optoDb = 8; p.lim.fetDb = 6; p.lim.fetAttackMs = 0.1; p.lim.enhance = 1.25; p.lim.kneeDb = hot ? 0 : 6; p.lim.autoGain = hot == 0; p.lim.attackMs = hot ? 0.05 : 1.0; p.lim.clip = kind % 2 == 0;
        p.lim.thresholdDb = hot ? -18 : -5;
        p.lim.on = !(kind == 3 && hot == 0);
        p.lim.ceilingDb = hot ? -0.6 : -1.0;     // -0.6 is the highest the plugin allows
        for (int b = 0; b < kBands; ++b) p.bands[b] = { true, FilterType::Bell, 40.0 * std::pow(1.45, b), b % 3 == 0 ? 9.0 : -3.0, 3.0 };
        p.tilt = 4; p.smooth = 1; p.dream = 1; p.eqPost = hot != 0; p.spark = 1; p.sparkMix = hot ? 1.0 : 0.5;
        p.buffs = { true, (SatStyle) (cm), 1.0, hot ? 1.0 : 0.0, 20, 1, 1, 1.0, true };
        std::mt19937 rng(1);
        std::vector<double> out;
        const double level = hot ? 4.0 : 1.0;
        for (int n = 0; n < 24000; ++n) {
            double l = signalAt(kind, n, sr, rng) * level, r = signalAt(kind, n + 3, sr, rng) * level;
            e.process(l, r, p);
            if (!std::isfinite(l) || !std::isfinite(r)) { ++failures; break; }
            out.push_back(l);
        }
        double sp = 0; for (double v : out) sp = std::max(sp, std::abs(v));
        const double s = gainToDb(sp), t = gainToDb(truePeak(out));
        worstSample = std::max(worstSample, s); worstTrue = std::max(worstTrue, t);
        if (s > p.lim.ceilingDb + 1e-9 || t > 0.0) { ++failures; printf("FAIL sr=%g c=%d l=%d k=%d hot=%d sample=%.3f true=%.3f\n", sr, cm, lm, kind, hot, s, t); }
    }
    printf("ceilings -1 and -0.6 dB: worst sample peak %.3f dBFS, worst true peak %.3f dBTP\n", worstSample, worstTrue);

    // Latency: a quiet click must come out exactly latency() samples later.
    for (double sr : { 44100.0, 48000.0, 96000.0 }) {
        Engine e; e.prepare(sr); Params p; p.comp.on = false; p.lim.on = false;
        int best = 0; double bv = 0;
        for (int n = 0; n < 12000; ++n) {
            double l = n == 0 ? 0.25 : 0.0, r = l; e.process(l, r, p);
            if (std::abs(l) > bv) { bv = std::abs(l); best = n; }
        }
        printf("latency at %g: reported %d, measured %d\n", sr, e.latency(), best);
        if (best != e.latency()) ++failures;
    }

    // Colour must not stop the master getting loud, and the top end must survive.
    for (int lm = 0; lm < 3; ++lm) {
        Engine e; e.prepare(48000); Params p; p.comp.on = false; p.lim.model = (LimModel) lm; p.lim.input = 12; p.lim.color = 0.5;
        double m = 0;
        for (int n = 0; n < 48000; ++n) { double l = 0.8 * std::sin(2 * kPi * 100 * n / 48000.0), r = l; e.process(l, r, p); if (n > 24000) m = std::max(m, std::abs(l)); }
        printf("limiter %d loud tone peaks at %.2f dBFS\n", lm, gainToDb(m));
        if (gainToDb(m) < -1.6) ++failures;
    }
    for (double f : { 100.0, 10000.0, 16000.0, 19000.0 }) {
        Engine e; e.prepare(44100); Params p; p.comp.on = false; p.lim.on = false;
        double m = 0;
        for (int n = 0; n < 30000; ++n) { double l = 0.1 * std::sin(2 * kPi * f * n / 44100.0), r = l; e.process(l, r, p); if (n > 10000) m = std::max(m, std::abs(l)); }
        printf("flat response at %.0f Hz: %.2f dB\n", f, gainToDb(m / 0.1));
        if (std::abs(gainToDb(m / 0.1)) > (f > 17000 ? 1.5 : 0.3)) ++failures;
    }

    // SMOOTH must pull down a resonance poking out of noise, and leave the rest alone.
    auto level = [](double probe, double smooth) {
        Engine e; e.prepare(48000); Params p; p.comp.on = false; p.lim.on = false; p.smooth = smooth;
        std::mt19937 rng(5); std::uniform_real_distribution<double> u(-1, 1);
        double re = 0, im = 0;
        for (int n = 0; n < 96000; ++n) {
            double l = 0.05 * u(rng) + 0.15 * std::sin(2 * kPi * 3300 * n / 48000.0) + 0.15 * std::sin(2 * kPi * 60 * n / 48000.0), r = l;
            e.process(l, r, p);
            if (n > 48000) { re += l * std::cos(2 * kPi * probe * n / 48000.0); im += l * std::sin(2 * kPi * probe * n / 48000.0); }
        }
        return 10 * std::log10(re * re + im * im);
    };
    for (double amt : { 0.25, 0.5, 1.0 }) {
        const double harsh = level(3300, amt) - level(3300, 0), low = level(60, amt) - level(60, 0);
        printf("smooth %3.0f%%: 3.3 kHz resonance %.1f dB, 60 Hz bass %.2f dB\n", amt * 100, harsh, low);
        if (harsh > -8 * amt || std::abs(low) > 0.5) ++failures;
    }
    // DRIVE must be clearly audible: measure harmonics added to a -12 dB tone.
    for (double amt : { 0.2, 0.5, 1.0 }) {
        Engine e; e.prepare(48000); Params p; p.comp.threshold = 20; p.comp.drive = amt; p.lim.on = false;
        double total = 0, re = 0, im = 0; const int N = 48000;
        for (int n = 0; n < 2 * N; ++n) {
            double l = 0.25 * std::sin(2 * kPi * 500 * n / 48000.0), r = l; e.process(l, r, p);
            if (n >= N) { total += l * l; re += l * std::cos(2 * kPi * 500 * n / 48000.0); im += l * std::sin(2 * kPi * 500 * n / 48000.0); }
        }
        const double fund = 2 * (re * re + im * im) / N, thd = std::sqrt(std::max(0.0, total - fund) / fund);
        printf("drive %3.0f%%: distortion %.1f%%, level change %.1f dB\n", amt * 100, thd * 100, 10 * std::log10(total / N / (0.25 * 0.25 / 2)));
        if (amt == 1.0 && thd < 0.08) ++failures;
    }

    // BUFFS: subtle low down, hot at the top, and aliasing kept very low.
    for (int style = 0; style < 3; ++style)
        for (double amt : { 0.15, 0.5, 1.0 }) {
            auto run = [&](double f, double& h2, double& h3, double& alias, double& lvl) {
                Engine e; e.prepare(48000); Params p; p.comp.on = false; p.lim.on = false;
                p.buffs = { true, (SatStyle) style, amt, 0.5, 20, 0, 0 };
                std::vector<double> x; 
                for (int n = 0; n < 96000; ++n) { double l = 0.25 * std::sin(2 * kPi * f * n / 48000.0), r = l; e.process(l, r, p); if (n >= 48000) x.push_back(l); }
                auto mag = [&](double fr) { double re = 0, im = 0; for (size_t n = 0; n < x.size(); ++n) { re += x[n] * std::cos(2 * kPi * fr * n / 48000.0); im += x[n] * std::sin(2 * kPi * fr * n / 48000.0); } return 2 * std::hypot(re, im) / x.size(); };
                const double m = mag(f);
                lvl = gainToDb(m / 0.25); h2 = gainToDb(mag(2 * f) / m); h3 = gainToDb(mag(3 * f) / m);
                alias = gainToDb(mag(48000 - 3 * f) / m);          // where the 3rd harmonic of a high tone folds back
            };
            double h2, h3, al, lv, a2, a3, alHi, lv2;
            run(500, h2, h3, al, lv); run(9000, a2, a3, alHi, lv2);
            printf("style %d sat %3.0f%%: 2nd %6.1f dB, 3rd %6.1f dB, level %+.1f dB, fold-back %6.1f dB\n", style, amt * 100, h2, h3, lv, alHi);
            if (alHi > -45) ++failures;
        }
    // Look-ahead: every setting, and switching between them mid-song, must hold the ceiling.
    {
        const double looks[] = { 0.05, 0.2, 0.5, 1, 1.5 };
        for (int model = 0; model < 3; ++model)
        {
            Limiter m; m.prepare(48000); LimParams p; p.model = (LimModel) model; p.input = 18; p.releaseMs = 5;
            std::mt19937 g(7); std::uniform_real_distribution<double> u(-1, 1); double worst = 0;
            for (int n = 0; n < 240000; ++n)
            {
                p.lookMs = looks[(n / 3001) % 5];
                double l = (n % 977 < 40 ? 1.0 : 0.3) * u(g), r = (n % 1499 < 3 ? 1.0 : 0.2) * u(g);
                m.process(l, r, p); worst = std::max({ worst, std::abs(l), std::abs(r) });
            }
            printf("limiter %d, look-ahead switching: peak %.2f dBFS\n", model, gainToDb(worst));
            if (worst > dbToGain(-1.0) + 1e-9) ++failures;
        }
    }
    // THRESHOLD: a quiet tone is left alone at 0, and limited up at the ceiling once pulled down past it.
    for (int lm : { 0, 2 })
        for (double th : { 0.0, -6.0, -12.0 }) {
            Engine e; e.prepare(48000); Params p; p.comp.on = false; p.lim.model = (LimModel) lm; p.lim.thresholdDb = th;
            double m = 0, gr = 0;
            for (int n = 0; n < 48000; ++n) { double l = 0.3 * std::sin(2 * kPi * 500 * n / 48000.0), r = l; e.process(l, r, p); if (n > 24000) { m = std::max(m, std::abs(l)); gr = std::max(gr, e.limiter.gainReductionDb()); } }
            printf("limiter %d threshold %5.1f: peak %.2f dBFS, gain reduction %.1f dB\n", lm, th, gainToDb(m), gr);
            if (th == 0 && gr > 0.05) ++failures;
            if (th == -12 && (gr < 1.5 || gainToDb(m) > -1.0)) ++failures;
        }
    // DREAMCATCHER: ducks loud lows and highs, leaves the midrange alone.
    for (double f : { 60.0, 1000.0, 9000.0 }) {
        Engine e; e.prepare(48000); Params p; p.comp.on = false; p.lim.on = false; p.dream = 0.7;
        double s2 = 0;
        for (int n = 0; n < 48000; ++n) { double l = 0.4 * std::sin(2 * kPi * f * n / 48000.0), r = l; e.process(l, r, p); if (n > 24000) s2 += l * l; }
        const double db = 10 * std::log10(s2 / 23999 / 0.08);
        printf("dreamcatcher at %5.0f Hz: %+.1f dB\n", f, db);
        if (f == 1000 ? std::abs(db) > 1.0 : (db > -2 || db < -6.5)) ++failures;   // gentle: never over 6 dB
    }
    {   // loudness meter: a full scale 997 Hz tone in one channel reads -3.01 LUFS
        Loudness m; m.prepare(48000);
        for (int n = 0; n < 480000; ++n) m.add(std::sin(2 * kPi * 997 * n / 48000.0), 0.0);
        printf("loudness check: %.2f LUFS (expect -3.01)\n", m.integrated);
        if (std::abs(m.integrated + 3.01) > 0.1) ++failures;
    }

    printf("%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
