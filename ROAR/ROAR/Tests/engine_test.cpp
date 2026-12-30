// Checks that run on every build. No plugin host needed.
#include "../Source/Engine.h"
#include "../Source/Lion.h"
#include <cstdio>
#include <memory>
using namespace roar;
static int bad = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s  %s  (%.3f)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++bad; }
static double rmsDb (const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return 10 * std::log10 (s / (double) (b - a) + 1e-15); }

// a rough voice: buzzing cords, two throat resonances, phrases with gaps
static std::vector<float> voice (double fs, double sec, double f0, float noise)
{
    std::vector<float> x ((size_t) (fs * sec)); Rng r; r.s = 5; double ph = 0; Svf a, b; a.set (Svf::bp, (float) fs, 700, 4); b.set (Svf::bp, (float) fs, 1900, 5); float env = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / fs; ph += f0 * (1 + .02 * std::sin (t * 9)) / fs; if (ph >= 1) ph -= 1;
        const float on = t > .8 && std::fmod (t, 1.3) > .45 ? 1.f : 0.f; env += (on - env) * coef (.012f, (float) fs);
        const float s = (ph < .1 ? 1.f : -.1f) + noise * r.bi(); x[i] = env * .5f * (a.tick (s, 0) + .7f * b.tick (s, 0));
    }
    return x;
}
struct Out { std::vector<float> l, r; int lat; float gr = 0; };
static Out run (const std::vector<float>& x, double fs, const Params& p, int block = 256)
{
    auto e = std::make_unique<Engine>(); e->prepare (fs, p.live); Out o; o.lat = e->latency(); o.l = x; o.l.resize (x.size() + (size_t) o.lat); o.r = o.l;
    for (size_t i = 0; i < o.l.size(); i += (size_t) block) { e->process (&o.l[i], &o.r[i], (int) std::min ((size_t) block, o.l.size() - i), p); o.gr = std::max (o.gr, e->meters.gr.load()); }
    o.l.erase (o.l.begin(), o.l.begin() + o.lat); o.r.erase (o.r.begin(), o.r.begin() + o.lat); return o;
}
int main()
{
    for (double fs : { 44100., 48000., 88200., 96000., 192000. }) for (bool live : { false, true })
    {
        auto x = voice (fs, 2.4, 180, .3f); Params p; p.live = live; auto o = run (x, fs, p); std::vector<float> d (x.size()); for (size_t i = 0; i < d.size(); ++i) d[i] = o.l[i] - x[i];
        check (rmsDb (d, 9000, d.size() - 9000) - rmsDb (x, 9000, x.size() - 9000) < -60, "knobs at rest change nothing and the reported delay is right, dB", rmsDb (d, 9000, d.size() - 9000) - rmsDb (x, 9000, x.size() - 9000));
    }
    const double fs = 48000; auto x = voice (fs, 5, 180, .3f);
    { Params a, b; a.roar = .4f; b.roar = 1; const float ga = run (x, fs, a).gr, gb = run (x, fs, b).gr; check (gb > ga + 6 && gb > 15, "more ROAR, more gain reduction, dB", gb); }
    {   // the mouth has to open on the voice and shut between phrases, and stay shut with ROAR at 0
        for (float r : { 0.f, .4f, 1.f })
        {
            auto e = std::make_unique<Engine>(); e->prepare (fs, false); Params p; p.roar = r; auto a = x; auto b = x; float open = 0, shut = 1; const double lag = e->latency() / fs - .030;
            for (size_t i = 0; i + 256 <= a.size(); i += 256) { e->process (&a[i], &b[i], 256, p); const double t = (double) i / fs - lag; const float m = e->meters.mouth; if (t > 2 && std::fmod (t, 1.3) > .55 && std::fmod (t, 1.3) < 1.25) open = std::max (open, m); if (t > 2 && std::fmod (t, 1.3) > .28 && std::fmod (t, 1.3) < .42) shut = std::min (shut, m); }
            if (r == 0.f) check (open == 0.f, "mouth stays shut at ROAR 0", open); else { check (open > (r > .5f ? .8 : .3), "mouth opens on peaks", open); check (shut < .06, "mouth shuts between phrases", shut); }
        }
    }
    { Params p; p.pride = true; p.width = 1; for (int m = 0; m < 5; ++m) { p.width_mode = m; auto o = run (x, fs, p); std::vector<float> d (x.size()), s (x.size()); for (size_t i = 0; i < d.size(); ++i) { d[i] = .5f * (o.l[i] + o.r[i]) - x[i]; s[i] = .5f * (o.l[i] - o.r[i]); }
        check (rmsDb (d, 9000, 200000) - rmsDb (x, 9000, 200000) < -60 && rmsDb (s, 9000, 200000) > rmsDb (x, 9000, 200000) - 14, "Pride width folds to mono untouched, mode", m); } }
    { auto n = x; Rng r; r.s = 9; for (auto& v : n) v += .004f * r.gauss(); Params p; p.focus = 1; auto o = run (n, fs, p); const size_t a = (size_t) (4.1 * fs), b = (size_t) (4.3 * fs), c = (size_t) (4.5 * fs), d = (size_t) (4.95 * fs);
      check (rmsDb (o.l, a, b) - rmsDb (n, a, b) < -25, "Focus removes room noise once a phrase has ended, dB", rmsDb (o.l, a, b) - rmsDb (n, a, b)); check (std::abs (rmsDb (o.l, c, d) - rmsDb (n, c, d)) < 1., "Focus keeps the voice, dB", rmsDb (o.l, c, d) - rmsDb (n, c, d)); }
    { Params p; p.pride = true; p.voices = 16; p.blend = 1; p.loose = 1; auto o = run (x, fs, p); std::vector<float> d (x.size()); for (size_t i = 0; i < d.size(); ++i) d[i] = o.l[i] - o.r[i]; check (rmsDb (d, 60000, 200000) > -40, "16 voices are there and spread, side dB", rmsDb (d, 60000, 200000)); }
    {   // scatter: everyone roams, nobody moves together, and 0 brings them home
        auto e = std::make_unique<Engine>(); e->prepare (fs, false); Params p; p.pride = true; p.voices = 16; std::vector<float> a (480), b (480); std::vector<std::vector<double>> w (16);
        p.scatter = 1; for (int k = 0; k < 6000; ++k) { e->process (a.data(), b.data(), 480, p); if (k > 50) for (int i = 0; i < 16; ++i) w[(size_t) i].push_back (e->lionAt (i)); }
        double roam = 9, together = 0; for (auto& v : w) { double m = 0; for (double q : v) m += q; m /= (double) v.size(); double s = 0; for (double& q : v) { q -= m; s += q * q; } for (double& q : v) q /= std::sqrt (s); roam = std::min (roam, std::sqrt (s / (double) v.size())); }
        for (size_t i = 0; i < 16; ++i) for (size_t j = 0; j < i; ++j) { double c = 0; for (size_t k = 0; k < w[i].size(); ++k) c += w[i][k] * w[j][k]; together += std::abs (c) / 120; }
        check (roam > .3, "scatter: the laziest lion still roams", roam); check (together < .2, "scatter: lions move independently, average correlation", together);
        p.scatter = 0; for (int k = 0; k < 12; ++k) e->process (a.data(), b.data(), 480, p); double off = 0; for (int i = 0; i < 16; ++i) off = std::max (off, (double) std::abs (e->lionAt (i) - Pride::home (i))); check (off < .02, "scatter at 0: all home after 0.12 s", off);
    }
    {   // anything goes: random knobs, odd block sizes, silence, bursts, bad samples
        Rng r; r.s = 1234; float worst = 0; bool finite = true;
        for (int k = 0; k < 40; ++k)
        {
            const double f = k % 3 == 0 ? 44100 : (k % 3 == 1 ? 48000 : 96000); auto e = std::make_unique<Engine>(); Params p; p.live = k % 4 == 3; e->prepare (f, p.live); std::vector<float> l (700), q (700);
            for (int b = 0; b < 120; ++b)
            {
                if (b % 12 == 0) { p.roar = r.uni(); p.warmth = r.uni(); p.clarity = r.uni(); p.growl = r.bi(); p.snarl = r.bi(); p.body = r.bi(); p.air = r.uni(); p.hunt = r.uni(); p.focus = r.uni(); p.mix = r.uni(); p.heavy = r.uni() > .5f; p.pride = r.uni() > .3f; p.width_mode = (int) (r.uni() * 4.99f); p.width = r.uni(); p.tone = r.uni(); p.voices = 2 * (int) (r.uni() * 8.99f); p.loose = r.uni(); p.blend = r.uni(); p.scatter = r.uni(); p.bypass = r.uni() > .9f; }
                const int n = 1 + (int) (r.uni() * 699); const int kind = (b / 10) % 4; for (int i = 0; i < n; ++i) { l[(size_t) i] = kind == 0 ? 0.f : (kind == 1 ? r.bi() : (kind == 2 ? .8f * std::sin ((float) i * .05f) : (r.uni() > .99f ? 1.f : 0.f))); q[(size_t) i] = kind == 1 ? r.bi() : l[(size_t) i]; }
                if (b == 50) l[0] = NAN; if (b == 60) q[0] = INFINITY;
                e->process (l.data(), q.data(), n, p); for (int i = 0; i < n; ++i) { finite = finite && std::isfinite (l[(size_t) i]) && std::isfinite (q[(size_t) i]); worst = std::max (worst, std::max (std::abs (l[(size_t) i]), std::abs (q[(size_t) i]))); }
            }
        }
        check (finite && worst < 40.f, "random torture stays finite and sane, peak", worst);
    }
    std::printf (bad ? "\n%d FAILED\n" : "\nall good\n", bad); return bad ? 1 : 0;
}
