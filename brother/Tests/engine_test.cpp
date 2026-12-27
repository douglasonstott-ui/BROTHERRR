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
        p.comp.model = (CompModel) cm; p.comp.makeup = 12; p.comp.drive = 1; p.comp.attackMs = 0.1; p.comp.releaseMs = 20;
        p.lim.model = (LimModel) lm; p.lim.input = hot ? 24 : 6; p.lim.color = 1; p.lim.releaseMs = hot ? 5 : 200;
        p.lim.on = !(kind == 3 && hot == 0);
        p.lim.ceilingDb = hot ? -0.6 : -1.0;     // -0.6 is the highest the plugin allows
        for (int b = 0; b < kBands; ++b) p.bands[b] = { true, FilterType::Bell, 40.0 * std::pow(1.45, b), b % 3 == 0 ? 9.0 : -3.0, 3.0 };
        p.tilt = 4; p.smooth = 1;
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
        for (int n = 0; n < 4000; ++n) {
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

    // Smooth must reduce a poking resonance, and leave a low tone alone.
    auto toneRms = [](double freq, double smooth) {
        Engine e; e.prepare(48000); Params p; p.comp.on = false; p.lim.on = false; p.smooth = smooth;
        double sum = 0;
        for (int n = 0; n < 48000; ++n) {
            double l = 0.2 * std::sin(2 * kPi * freq * n / 48000.0), r = l; e.process(l, r, p);
            if (n > 24000) sum += l * l;
        }
        return 10 * std::log10(sum / 24000);
    };
    const double harsh = toneRms(3300, 1) - toneRms(3300, 0), low = toneRms(200, 1) - toneRms(200, 0);
    printf("smooth: 3.3 kHz resonance %.1f dB, 200 Hz %.2f dB\n", harsh, low);
    if (harsh > -3 || std::abs(low) > 0.5) ++failures;

    printf("%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
