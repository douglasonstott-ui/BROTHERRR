// ROAR's signal path. Plain C++, no JUCE, so Tests/engine_test.cpp can run it alone.
//
// Input > Focus + Growl > ROAR compressor > (4x oversampled) mode colour, Warmth, Hunt > Body, Air > Clarity > Snarl > Mix > Pride > Output
#pragma once
#include "Focus.h"
#include "Pride.h"

namespace roar
{
struct Params
{
    float roar = 0, warmth = 0, clarity = 0, growl = 0, snarl = 0, body = 0, air = 0, hunt = 0, focus = 0, mix = 1, input = 0, output = 0;   // growl, snarl, body: -1..1. input, output: dB
    bool heavy = true, live = false, bypass = false;
    bool pride = false; int width_mode = 1; float width = .5f, tone = 0; int voices = 0; float loose = .5f, blend = .7f, scatter = 0;
};

struct Meters
{
    std::atomic<float> gr { 0 }, inL { 0 }, inR { 0 }, outL { 0 }, outR { 0 }, corr { 1 }, balance { 0 }, ess { 0 }, clarity { 0 }, mouth { 0 };
    std::atomic<uint32_t> beat { 0 };                                           // counts blocks, so the window can tell when playback stops
    static constexpr int scopeN = 2048; std::atomic<float> sL[scopeN] {}, sR[scopeN] {}; std::atomic<int> sw { 0 };
};

class Engine
{
public:
    Meters meters;
    float lionAt (int i) const { return pride.where[i].load (std::memory_order_relaxed); }
    const FocusGrowl& focusMeters() const { return *fg; }

    void prepare (double rate, bool liveMode)
    {
        fs = (float) rate; live = liveMode;
        const int k = fs > 120000.f ? 4 : (fs > 60000.f ? 2 : 1);               // same times at every sample rate
        fg = &spectral; spectral.prepare (fs, (live ? 1024 : 2048) * k, (live ? 256 : 1024) * k, (live ? 128 : 256) * k);
        os4 = fs < 60000.f; osr = fs * (os4 ? 4.f : 2.f);
        for (int c = 0; c < 2; ++c)
        {
            u1[c].design (31, 7.8f); d1[c].design (31, 7.8f); u2[c].design (11, 7.f); d2[c].design (11, 7.f); pad[c] = 0;
            dry[c].prepare (64); clean[c].prepare (64);
        }
        osLat = os4 ? 37 : 31;
        pride.prepare (fs, live); wide.prepare (fs);
        lat = spectral.latency() + osLat + pride.lookahead();
        for (auto& d : raw) d.prepare (lat + 8);
        for (int b = 0; b < nB; ++b) bandF[b] = 1700.f * std::pow (2.f, (float) b / 3.f);
        for (int b = 0; b < nB; ++b) det[b].set (Svf::bp, fs, bandF[b], 4.2f);
        scHp.set (Svf::hp, fs, 110.f, .7f); essHp1.set (Svf::hp, fs, 5000.f, .54f); essHp2.set (Svf::hp, fs, 5000.f, 1.31f); fullHp.set (Svf::hp, fs, 180.f, .7f);
        warmK = coef (1.f / (2.f * pi * 230.f), osr); dc.set (Svf::hp, osr, 14.f, .7f);
        first = true; reset();
    }
    void reset()
    {
        spectral.reset(); pride.reset(); wide.reset();
        for (int c = 0; c < 2; ++c) { u1[c].reset(); u2[c].reset(); d1[c].reset(); d2[c].reset(); pad[c] = 0; dry[c].clear(); clean[c].clear(); raw[c].clear(); }
        osMix = 0; warmLow[0] = warmLow[1] = 0; for (float& v : held) v = 0; heldAt = 0; soft = 0;
        for (Svf* f : { &scHp, &essHp1, &essHp2, &fullHp, &dc, &bodyS, &bodyB, &airS, &airB, &essS, &h[0], &h[1], &h[2], &h[3], &h[4], &h[5], &h[6], &h[7], &h[8], &h[9] }) f->reset();
        for (int b = 0; b < nB; ++b) { det[b].reset(); cutF[b].reset(); env[b] = 0; cut[b] = 0; }
        lvRms = 0; grA = grB = slow = 0; essE = fullE = essG = 0; envIn = envWet = 1e-4f; hE = 1e-6f; hD = 1e-6f; hPrev = 0; wetG = 1; bright = .4f; grOut = 0; gape = 0; syl = phrase = -90;
        cL = cR = cLR = 1e-9f;
    }
    int latency() const { return lat; }

    void process (float* L, float* R, int n, const Params& p)
    {
        if (first) { s = p; first = false; byp = p.bypass ? 1.f : 0.f; }
        for (int i = 0; i < n; i += block) chunk (L + i, R + i, std::min (block, n - i), p);
    }

private:
    static constexpr int block = 32, nB = 9;
    float fs = 48000, osr = 192000; bool live = false, os4 = true, first = true; int lat = 0, osLat = 37;
    FocusGrowl spectral; FocusGrowl* fg = &spectral; Pride pride; Widener wide;
    HalfBand u1[2], u2[2], d1[2], d2[2]; float pad[2] {}; Delay dry[2], clean[2], raw[2];
    float osMix = 0, held[32] {}, soft = 0, warmK = 0, warmLow[2] {}; int heldAt = 0;
    Params s; float byp = 0;
    Svf scHp, essHp1, essHp2, fullHp, dc, bodyS, bodyB, airS, airB, essS, h[10], det[nB], cutF[nB];
    float bandF[nB] {}, env[nB] {}, cut[nB] {};
    float lvRms = 0, grA = 0, grB = 0, slow = 0, essE = 0, fullE = 0, essG = 0, envIn = 0, envWet = 0, hE = 0, hD = 0, hPrev = 0, wetG = 1, bright = .4f, grOut = 0, cL = 0, cR = 0, cLR = 0;
    float heavyMix = 1, gape = 0, syl = -90, phrase = -90;

    static float over (float x, float knee) { return x <= -knee ? 0.f : (x >= knee ? x : (x + knee) * (x + knee) / (4.f * knee)); }

    void chunk (float* L, float* R, int n, const Params& p)
    {
        const float a = 1.f - std::exp (-(float) n / (.020f * fs));
        for (auto m : { &Params::roar, &Params::warmth, &Params::clarity, &Params::growl, &Params::snarl, &Params::body, &Params::air, &Params::hunt, &Params::focus, &Params::mix,
                        &Params::input, &Params::output, &Params::width, &Params::tone, &Params::loose, &Params::blend }) { float& v = s.*m; v += (p.*m - v) * a; if (std::abs (v - p.*m) < 1e-5f) v = p.*m; }
        heavyMix += ((p.heavy ? 1.f : 0.f) - heavyMix) * a;

        float pk[2] {};
        const float gi = toGain (s.input);
        for (int i = 0; i < n; ++i)
        {
            if (! std::isfinite (L[i])) L[i] = 0; if (! std::isfinite (R[i])) R[i] = 0;
            raw[0].push (L[i]); raw[1].push (R[i]); L[i] *= gi; R[i] *= gi;
            pk[0] = std::max (pk[0], std::abs (L[i])); pk[1] = std::max (pk[1], std::abs (R[i]));
        }
        hold (meters.inL, pk[0], n); hold (meters.inR, pk[1], n);
        spectral.process (L, R, n, s.focus, s.growl);
        float dl[block], dr[block];
        for (int i = 0; i < n; ++i) { dry[0].push (L[i]); dry[1].push (R[i]); dl[i] = dry[0].get (osLat); dr[i] = dry[1].get (osLat); }

        compress (L, R, n);
        float cl[block], cr[block];                                             // compressed, delayed exactly as the oversampler would
        for (int i = 0; i < n; ++i) { clean[0].push (L[i]); clean[1].push (R[i]); cl[i] = clean[0].get (osLat); cr[i] = clean[1].get (osLat); }
        colour (L, R, n, cl, cr);
        tone (L, R, n);
        const float wet = s.mix, dr0 = 1.f - s.mix;
        for (int i = 0; i < n; ++i) { L[i] = L[i] * wet + dl[i] * dr0; R[i] = R[i] * wet + dr[i] * dr0; }

        wide.control (p.width_mode, p.pride ? s.width : 0.f, s.tone);
        pride.control (p.pride, p.voices, s.loose, s.blend);
        pride.roam (p.scatter, (float) n / fs);
        pride.process (L, R, n, [this] (float& l, float& r) { wide.tick (l, r); });

        const float go = toGain (s.output), bt = p.bypass ? 1.f : 0.f; pk[0] = pk[1] = 0;
        const float ac = coef (.25f, fs); int w = meters.sw.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            byp += (bt - byp) * .003f; if (std::abs (bt - byp) < 1e-4f) byp = bt;
            L[i] = L[i] * go * (1.f - byp) + raw[0].get (lat + n - 1 - i) * byp; R[i] = R[i] * go * (1.f - byp) + raw[1].get (lat + n - 1 - i) * byp;
            if (! std::isfinite (L[i])) L[i] = 0; if (! std::isfinite (R[i])) R[i] = 0;
            pk[0] = std::max (pk[0], std::abs (L[i])); pk[1] = std::max (pk[1], std::abs (R[i]));
            cL += (L[i] * L[i] - cL) * ac; cR += (R[i] * R[i] - cR) * ac; cLR += (L[i] * R[i] - cLR) * ac;
            if ((i & 1) == 0) { meters.sL[(size_t) w].store (L[i], std::memory_order_relaxed); meters.sR[(size_t) w].store (R[i], std::memory_order_relaxed); w = (w + 1) & (Meters::scopeN - 1); }
        }
        meters.sw.store (w, std::memory_order_release);
        hold (meters.outL, pk[0], n); hold (meters.outR, pk[1], n);
        const float e = cL + cR;
        meters.corr = e > 1e-8f ? clamp (cLR / std::sqrt (cL * cR + 1e-14f), -1.f, 1.f) : 1.f; meters.balance = e > 1e-8f ? (cR - cL) / e : 0.f;
        meters.gr = p.bypass ? 0.f : grOut; if (p.bypass) meters.mouth = 0.f; ++meters.beat;
    }
    void hold (std::atomic<float>& m, float v, int n) const { m = std::max (v, m.load() * std::exp (-(float) n / (.35f * fs))); }

    // Two compressors in a row: a slow one that rides the phrase, a fast one that grabs the front of every word.
    void compress (float* L, float* R, int n)
    {
        const float r = s.roar, hv = heavyMix;
        const float T = -2.f - (34.f + 9.f * hv) * std::pow (r, .82f), on = clamp01 (r * 6.f);
        const float slA = on * (.56f + .08f * hv), slB = on * (.74f + .17f * hv), knee = 9.f - 5.f * hv;
        const float atA = coef (.012f, fs), rlA = coef (.32f - .20f * r * (.5f + .5f * hv), fs), atB = coef (hv > .5f ? .00025f : .0012f, fs), rms = coef (.012f, fs), slowC = coef (.6f, fs);
        // make-up: gives back what a healthy vocal level (-13 dBFS) loses, so turning ROAR up gets denser, not just louder
        const float ga0 = over (-16.f - T - 2.f, 6.f) * slA, mk = toGain ((ga0 + over (-13.f - ga0 - T, knee) * slB) * .93f + 2.5f * r);
        float worst = 0, top = 0;
        for (int i = 0; i < n; ++i)
        {
            const float l = scHp.tick (L[i], 0), rr = scHp.tick (R[i], 1), pk = std::max (std::abs (l), std::abs (rr));
            top = std::max (top, pk); lvRms += (std::max (l * l, rr * rr) - lvRms) * rms;
            const float wa = over (powDb (lvRms) - T - 2.f, 6.f) * slA; grA += (wa - grA) * (wa > grA ? atA : rlA);
            const float wb = over (toDb (pk) - grA - T, knee) * slB;
            slow += (grB - slow) * slowC;                                       // held-down phrases let go slowly, single peaks at once
            if (wb > grB) grB += (wb - grB) * atB; else grB += (wb - grB) / (fs * (.045f + .16f * (1.f - .85f * r) * clamp01 (slow / 14.f)));
            const float g = toGain (-(grA + grB)) * mk;
            L[i] *= g; R[i] *= g; worst = std::max (worst, grA + grB);
        }
        // The mouth: the gain reduction this instant's peak is asking for, without the compressor's own slow release, so it shuts
        // between words. How far it opens is set by the amount of reduction, how sharply it moves by the syllable against its phrase.
        // The peak is held for 14 ms first, longer than one cycle of the lowest voice, so the jaw never chatters at the pitch.
        const float dt = (float) n / fs;
        held[heldAt] = top; heldAt = (heldAt + 1) % 32;
        const int span = std::max (1, std::min (32, (int) (.014f / dt + .5f))); float peak = 0;
        for (int k = 1; k <= span; ++k) peak = std::max (peak, held[(heldAt - k + 32) % 32]);
        const float lv = toDb (peak), q0 = over (lv - 3.f - T - 2.f, 6.f) * slA, need = q0 + over (lv - q0 - T, knee) * slB;
        gape = need > gape ? need : gape + (need - gape) * (1.f - std::exp (-dt / .022f));
        syl = std::max (std::max (lv, -90.f), syl - 260.f * dt); phrase = std::max (syl, phrase - 14.f * dt);
        const float want = std::pow (clamp01 (gape / 26.f), .62f) * std::pow (smooth (-12.f, -.5f, syl - phrase), 1.15f);
        soft += (want - soft) * (1.f - std::exp (-dt / (want > soft ? .012f : .016f)));
        meters.mouth = soft < .012f ? 0.f : soft;
        grOut = std::max (worst, grOut + (worst - grOut) * coef (.05f, fs / (float) n));
    }

    void colour (float* L, float* R, int n, const float* cl, const float* cr)
    {
        const float hv = heavyMix * std::min (1.f, s.roar * 1.4f), lightC = (1.f - heavyMix) * s.roar;
        const float cd = 1.f + 2.6f * hv + .5f * lightC, cAmt = std::min (1.f, hv + .35f * lightC);
        const float w = 1.2f * s.warmth, wd = 1.f + 7.f * w * w + 3.f * w, bias = .22f * w, off = softTanh (bias), wn = std::pow (wd, -.6f);
        const float ht = s.hunt; const bool doHunt = ht > .0005f;
        float pre = 0, drive = 1;
        if (doHunt)
        {
            // where does this scream sit? low gutturals and high shrieks each get their own filters
            for (int i = 0; i < n; ++i) { const float m = .5f * (L[i] + R[i]), d = m - hPrev; hPrev = m; hE += (m * m - hE) * .0012f; hD += (d * d - hD) * .0012f; }
            const float hz = std::sqrt (hD / (hE + 1e-12f)) * fs / (2.f * pi), t = clamp01 (std::log2 (std::max (hz, 50.f) / 600.f) / 2.3f);
            bright += (t - bright) * coef (.08f, fs / (float) n);
            const float b = bright;
            h[0].set (Svf::hp, osr, 115.f + 150.f * b, .7f); h[1].set (Svf::bell, osr, 360.f + 260.f * b, .8f, -6.f); h[2].set (Svf::bell, osr, 1500.f + 900.f * b, .6f, 7.f - 3.f * b);
            h[3].set (Svf::lp, osr, 6800.f - 1200.f * b, .65f);
            h[4].set (Svf::hp, osr, 170.f + 130.f * b, .75f); h[5].set (Svf::hp, osr, 120.f + 90.f * b, .6f); h[6].set (Svf::bell, osr, 420.f + 230.f * b, 1.f, -5.5f);
            h[7].set (Svf::bell, osr, 1900.f + 700.f * b, .7f, 3.5f - 1.5f * b); h[8].set (Svf::lp, osr, 5600.f - 700.f * b, .82f); h[9].set (Svf::lp, osr, 6400.f - 900.f * b, .6f);
            pre = .35f / (std::sqrt (hE) * 1.4f + .012f); drive = 1.3f + 13.2f * ht * ht;     // the grit follows the voice, not the level: a quiet growl breaks up like a loud one
        }
        const float blend = std::sin (.5f * pi * std::min (1.f, 1.2f * std::pow (ht, .6f))), clean = 1.f - blend, lift = 1.18f + 1.1f * blend * clean;
        const float ei = coef (.018f, osr * .5f), eg = coef (.006f, osr);
        const bool sat = cAmt > .0005f, warm = w > .0005f, busy = sat || warm || doHunt;
        if (! busy && osMix <= 0.f) { for (int i = 0; i < n; ++i) { L[i] = cl[i]; R[i] = cr[i]; } return; }     // plain delay of the same length
        if (busy && osMix <= 0.f) { for (int c = 0; c < 2; ++c) { u1[c].reset(); u2[c].reset(); d1[c].reset(); d2[c].reset(); pad[c] = 0; } warmLow[0] = warmLow[1] = 0; dc.reset(); }
        auto shape = [&] (float* x)
        {
            for (int c = 0; c < 2; ++c)
            {
                float v = x[c];
                if (sat) v += (softTanh (v * cd + .07f * v * v) / std::pow (cd, .55f) - v) * cAmt;
                if (warm)                                               // only the lows are driven and lifted; the top stays clean
                {
                    warmLow[c] += (v - warmLow[c]) * warmK;            // one gentle pole: adding to it can never hollow out the mids
                    const float low = warmLow[c], hot = (softTanh (low * wd + bias) - off) * wn * (1.f + .35f * w);
                    v += (hot - low) * std::min (1.f, w * 2.2f);
                    // like a tube, it also rounds off the very top of a peak; anything under -4 dB passes untouched
                    const float a = std::abs (v);
                    if (a > .63f) v += (std::copysign (.63f + .37f * softTanh ((a - .63f) / .37f), v) - v) * std::min (1.f, w * 3.f);
                }
                x[c] = v;
            }
            if (doHunt)
            {
                float q[2] { x[0] * pre, x[1] * pre };
                for (int f = 0; f < 4; ++f) h[f].both (q);
                for (float& v : q) { v *= drive; v = v > 0 ? softTanh (v) : softTanh (v * 1.35f) * .82f; }      // uneven halves: throat, not fuzz box
                h[4].both (q);
                for (float& v : q) { v *= 1.4f + 1.8f * ht; v = clamp (v, -.72f, .8f) * .55f + softTanh (v * 1.2f) * .45f; }
                for (int f = 5; f < 10; ++f) h[f].both (q);
                const float* wetv = q;
                const float ia = std::max (std::abs (x[0]), std::abs (x[1])), wa = std::max (std::abs (wetv[0]), std::abs (wetv[1]));
                envIn += (ia - envIn) * ei; envWet += (wa - envWet) * ei;
                const float want = std::min (4.f, envIn / (envWet + 1e-4f)); wetG += (want - wetG) * eg;      // keep the performance's own dynamics
                for (int c = 0; c < 2; ++c) x[c] = x[c] * clean + wetv[c] * wetG * blend * lift;
            }
            if (sat || warm || doHunt) dc.both (x);
        };
        for (int i = 0; i < n; ++i)
        {
            float a[2][2]; u1[0].upsample (L[i], a[0][0], a[1][0]); u1[1].upsample (R[i], a[0][1], a[1][1]);
            if (os4)
                for (int k = 0; k < 2; ++k)
                {
                    float b[2][2]; for (int c = 0; c < 2; ++c) u2[c].upsample (a[k][c], b[0][c], b[1][c]);
                    shape (b[0]); shape (b[1]);
                    for (int c = 0; c < 2; ++c) { const float y = d2[c].downsample (b[0][c], b[1][c]); a[k][c] = pad[c]; pad[c] = y; }
                }
            else { shape (a[0]); shape (a[1]); }
            L[i] = d1[0].downsample (a[0][0], a[1][0]); R[i] = d1[1].downsample (a[0][1], a[1][1]);
            // 3 ms for the filters to fill, then a 10 ms fade between the plain path and the oversampled one
            osMix = busy ? std::min (1.f, osMix + 1.f / (.010f * fs)) : std::max (0.f, osMix - 1.f / (.010f * fs));
            const float g = clamp01 ((osMix - .25f) / .75f);
            if (g < 1.f) { L[i] = cl[i] + (L[i] - cl[i]) * g; R[i] = cr[i] + (R[i] - cr[i]) * g; }
        }
    }

    void tone (float* L, float* R, int n)
    {
        bodyS.set (Svf::loShelf, fs, 170.f, .65f, s.body * 9.6f); bodyB.set (Svf::bell, fs, 290.f, .8f, s.body * 4.2f);
        airS.set (Svf::hiShelf, fs, 10500.f, .55f, s.air * 10.8f); airB.set (Svf::bell, fs, 15000.f, .7f, s.air * 3.6f);
        const bool clear = s.clarity > .0005f; float worst = 0;
        if (clear)
        {
            float db[nB]; for (int b = 0; b < nB; ++b) db[b] = powDb (env[b] / bandF[b] + 1e-13f) + 1.0f * (float) b;      // flat for a natural voice
            for (int b = 0; b < nB; ++b)
            {
                float m = 0, wsum = 0; for (int j = std::max (0, b - 4); j <= std::min (nB - 1, b + 4); ++j) if (j != b) { const float q = std::abs (j - b) == 1 ? .5f : 1.f; m += db[j] * q; wsum += q; }
                const float ex = db[b] - m / wsum - (6.f - 5.f * s.clarity), want = env[b] > 1e-8f ? clamp (ex * (.48f + .54f * s.clarity), 0.f, 15.6f * std::sqrt (s.clarity)) : 0.f;
                cut[b] += (want - cut[b]) * coef (want > cut[b] ? .004f : .07f, fs / (float) n);
                cutF[b].set (Svf::bell, fs, bandF[b], 3.6f, -cut[b]); worst = std::max (worst, cut[b]);
            }
        }
        meters.clarity = worst;
        const float ea = coef (.0006f, fs), er = coef (.030f, fs), fa = coef (.004f, fs), fr = coef (.05f, fs), ca = coef (.012f, fs);
        const float ratio = std::sqrt (essE / (fullE + 1e-10f)), sib = smooth (.34f, .62f, ratio) * smooth (-62.f, -50.f, powDb (fullE));
        essG += (sib - essG) * coef (sib > essG ? .0012f : .022f, fs / (float) n);
        essS.set (Svf::hiShelf, fs, 5400.f, .8f, essG * (s.snarl < 0 ? s.snarl * 24.f : s.snarl * 10.8f)); meters.ess = essG;
        for (int i = 0; i < n; ++i)
        {
            float x[2] = { L[i], R[i] };
            bodyS.both (x); bodyB.both (x); airS.both (x); airB.both (x);
            if (clear)
            {
                const float m = .5f * (x[0] + x[1]);
                for (int b = 0; b < nB; ++b) { const float y = det[b].tick (m, 0); env[b] += (y * y - env[b]) * ca; }
                for (int b = 0; b < nB; ++b) if (cut[b] > .01f) cutF[b].both (x);
            }
            const float m = .5f * (x[0] + x[1]), e = essHp2.tick (essHp1.tick (m, 0), 0), f = fullHp.tick (m, 0);
            essE += (e * e - essE) * (e * e > essE ? ea : er); fullE += (f * f - fullE) * (f * f > fullE ? fa : fr);
            L[i] = essS.tick (x[0], 0); R[i] = essS.tick (x[1], 1);
        }
    }
};
}
