// Runs on every build. If any line says FAIL the build stops, so a broken plugin never reaches you.
#include "../Source/Engine.h"
#include "../Source/Squatch.h"
#include <cstdio>
#include <cmath>
#include <memory>
#include <vector>
#include <chrono>
static int bad = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s  %s  (%.4g)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++bad; }
static uint32_t seed = 7; static float rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed & 0xffffff) / 16777216.f; }
static float drum (int i, double fs) { const int st = (int) (fs * .139), q = i / st % 8; const double t = (i % st) / fs; double v = .1 * (rnd() - .5) * std::exp (-t / .02); if (q == 0 || q == 3 || q == 5) v += .6 * std::sin (327 * t) * std::exp (-t / .1); if (q == 4) v += .7 * (rnd() - .5) * std::exp (-t / .09); return (float) v; }

int main()
{
    using namespace sq; std::vector<float> l (512), r (512);
    for (double fs : { 44100., 48000., 88200., 96000., 176400., 192000. })
    {
        auto e = std::make_unique<Engine>(); e->set (S_THR, 20); e->set (DESK, 0); e->prep (fs); int at = -1; float top = 0; for (int b = 0; b < 4; ++b) { for (int i = 0; i < 64; ++i) l[i] = r[i] = b == 0 && i == 5 ? .1f : 0.f; e->process (l.data(), r.data(), 64); for (int i = 0; i < 64; ++i) if (std::fabs (l[i]) > top) { top = std::fabs (l[i]); at = b * 64 + i - 5; } }
        check (at == e->lat, "reported delay is the real delay, kHz", fs / 1000);
    }
    for (int mode = 0; mode < 3; ++mode)
    {
        auto e = std::make_unique<Engine>(); e->set (MODE, mode); e->prep (48000); float top = 0; bool fin = true; const auto t0 = std::chrono::steady_clock::now(); for (int b = 0; b < 1500; ++b) { for (int i = 0; i < 256; ++i) l[i] = r[i] = drum (b * 256 + i, 48000); e->process (l.data(), r.data(), 256); for (int i = 0; i < 256; ++i) { fin &= std::isfinite (l[i]); top = std::max (top, std::fabs (l[i])); } }
        const double cpu = 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 8; check (fin && top > .05f && top < 4, "mode makes sensible sound, peak", top); std::printf ("      mode %d uses about %.1f%% of one core\n", mode, cpu);
        for (int b = 0; b < 1500; ++b) { for (int i = 0; i < 256; ++i) l[i] = r[i] = 0; e->process (l.data(), r.data(), 256); } check (e->asleep(), "goes to sleep in silence", mode);
        for (int i = 0; i < 256; ++i) l[i] = r[i] = drum (i, 48000); e->process (l.data(), r.data(), 256); float s = 0; for (int i = 0; i < 256; ++i) s = std::max (s, std::fabs (l[i])); check (s > .01f, "wakes on the first hit", s);
    }
    {
        const double lo[] { -18, 0, 0, -24, 0, 0, 0, 1, -40, 0, 0, 0, 20, 0, -40, 0, 0, .05, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, -12, 0, 0 }, hi[] { 18, 2, 1, 12, 1, 1, 36, 1, 0, 7, 6, 6, 300, 18, 0, 6, 6, 2, 2, 2, 1, 18, 1, 1, 1, 1, 1, 1, 12, 0, 1 };
        bool fin = true; float top = 0; for (int t = 0; t < 60; ++t) { auto e = std::make_unique<Engine>(); for (int i = 0; i < NPARAM; ++i) { const float q = rnd(); double v = lo[i] + (hi[i] - lo[i]) * (q < .25f ? 0 : q > .75f ? 1 : rnd()); const bool whole = i == MODE || i == S_RATIO || i == S_ATT || i == S_REL || i == A_RATIO || i == A_ATT || i == A_KNEE || i == A_THRUST || i == A_OLD; e->set (i, whole ? std::floor (v + .5) : v); } e->prep (48000); for (int b = 0; b < 150; ++b) { for (int i = 0; i < 256; ++i) l[i] = r[i] = 1.5f * drum (b * 256 + i, 48000); e->process (l.data(), r.data(), 256); for (int i = 0; i < 256; ++i) { fin &= std::isfinite (l[i]); top = std::max (top, std::fabs (l[i])); } } } check (fin, "60 random extreme settings stay stable, peak", top);
        auto e = std::make_unique<Engine>(); e->prep (48000); for (int b = 0; b < 40; ++b) { for (int i = 0; i < 256; ++i) l[i] = r[i] = drum (b * 256 + i, 48000); if (b == 10) l[7] = std::nanf (""); if (b == 12) r[9] = INFINITY; e->process (l.data(), r.data(), 256); } float s = 0; for (int i = 0; i < 256; ++i) s = std::max (s, std::fabs (l[i])); check (std::isfinite (s), "broken samples from another plugin do no harm", s);
    }
    {
        // the dancer: blank art, real brain. He has to find the tempo whatever lumps the DAW delivers the audio in.
        Squatch::Img c, a, b; c.w = a.w = 1640; c.h = a.h = 555; c.px.assign (1640 * 555, 0xffffffffu); a.px = c.px; b.w = 1344; b.h = 756; b.px.assign (1344 * 756, 0xff402030u); std::vector<uint32_t> px (1344 * 756);
        for (double bpm : { 92., 128., 174. }) for (int lump : { 1, 21, 43 })
        {
            auto s = std::make_unique<Squatch>(); auto e = std::make_unique<Ear>(); s->setArt (c, a, b); long n = 0; double t = 0; for (int f = 0; f < 60 * 14; ++f) { t += 1 / 60.; while ((double) n * .002 < t) { if (n % lump == 0) for (int k = 0; k < lump; ++k) { const double u = (double) (n + k) * .002, st = 60 / bpm / 4; const int q = (int) (u / st) % 16; const double w = std::fmod (u, st); e->push ((float) (q == 0 || q == 6 || q == 8 ? .5 * std::exp (-w / .09) : q == 4 || q == 12 ? .2 * std::exp (-w / .05) : 0.), .1f); } ++n; } s->step (1 / 60.f, *e); if (f % 60 == 0) s->render (px.data(), 1344, 1 / 60.f); }
            const double want = bpm > 150 ? bpm / 2 : bpm, got = s->view().bpm; check (std::fabs (got / want - 1) < .02, "he finds the beat", got);
        }
    }
    std::printf (bad ? "\n%d FAILED\n" : "\nall good\n", bad); return bad;
}
