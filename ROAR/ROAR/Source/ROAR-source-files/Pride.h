// PRIDE: mono-safe widening of the lead, and up to 16 extra "takes" of it.
//
// The extra voices are not delayed, detuned copies. The lead is cut into single cycles of the vocal folds, and each voice
// re-sings them: its own pitch path (tuning, scoops into notes, drift, vibrato), its own throat size, its own timing for every
// syllable, its own tone, level, breath noise and rasp. Unpitched screams are rebuilt from shuffled grains, so the noise in
// each voice is genuinely different and does not phase against the lead.
#pragma once
#include "Dsp.h"

namespace roar
{
class Widener
{
public:
    enum { subtle, balanced, extreme, highs, mids };
    void prepare (float rate)
    {
        fs = rate; for (auto& d : line) d.prepare ((int) (fs * .06f)); build (balanced); mode = -1; reset();
    }
    void reset() { for (auto& d : line) d.clear(); hpS.reset(); lpS.reset(); focusF.reset(); focus2.reset(); for (auto& a : apz) for (auto& d : a) d.clear(); }
    void control (int m, float width, float tone)
    {
        if (m != mode) { mode = m; build (m); }
        static const float lvl[] = { .42f, .72f, 1.05f, .40f, .40f };
        target = 1.2f * width * lvl[mode];
        hpS.set (Svf::hp, fs, 90.f * std::pow (8.f, 1.2f * tone), .6f); lpS.set (Svf::lp, fs, 19000.f * std::pow (.2f, 1.2f * tone), .6f);
        if (mode == highs) { focusF.set (Svf::hiShelf, fs, 3200.f, .6f, 9.5f); focus2.set (Svf::bell, fs, 9000.f, .5f, 2.f); }
        else if (mode == mids) { focusF.set (Svf::bell, fs, 1100.f, .45f, 9.5f); focus2.set (Svf::hiShelf, fs, 5000.f, .6f, -4.f); }
        else { focusF.set (Svf::bell, fs, 1000.f, 1.f, 0.f); focus2.set (Svf::bell, fs, 1000.f, 1.f, 0.f); }
    }
    // the added signal is +s on the left and -s on the right: folding to mono removes it completely
    inline void tick (float& l, float& r)
    {
        amt += (target - amt) * .002f;
        const float m = .5f * (l + r);
        line[0].push (m);
        float s = 0;
        for (int i = 0; i < nTap; ++i) s += tg[i] * line[0].get (tp[i]);
        for (int a = 0; a < nAp; ++a)                                           // all-pass smear: colourless, no slap
        { auto& d = apz[a][0]; const float y = d.get (apLen[a] - 1), v = s - .58f * y; d.push (v); s = y + .58f * v; }
        s = focus2.tick (focusF.tick (lpS.tick (hpS.tick (s, 0), 0), 0), 0) * amt;
        const float side = .5f * (l - r) * (1.f + .35f * std::min (1.f, amt));
        l = m + side + s; r = m - side - s;
    }
private:
    float fs = 48000, amt = 0, target = 0, tg[40] {}; int mode = -1, tp[40] {}, nTap = 1, nAp = 2, apLen[3] { 40, 90, 150 };
    Delay line[1], apz[3][1]; Svf hpS, lpS, focusF, focus2;
    void build (int m)
    {
        Rng r; r.s = 9001;
        const float span = m == extreme ? .034f : (m == balanced ? .0135f : .0075f), first = m == extreme ? .004f : .0032f;
        nTap = m == extreme ? 26 : (m == balanced ? 7 : 3); float e = 0;
        for (int i = 0; i < nTap; ++i)
        {
            const float t = nTap == 1 ? 0.f : ((float) i + .7f * r.uni()) / (float) nTap;
            tp[i] = std::max (1, (int) (fs * (first + span * t))); tg[i] = ((i * 7 + (i >> 1)) % 2 ? -1.f : 1.f) * std::exp (-2.4f * t); e += tg[i] * tg[i];
        }
        for (int i = 0; i < nTap; ++i) tg[i] /= std::sqrt (e);
        nAp = m == extreme ? 3 : 2;
        const float ms[3] = { m == extreme ? 5.3f : 1.1f, m == extreme ? 8.9f : 2.3f, 13.7f };
        for (int a = 0; a < 3; ++a) { apLen[a] = std::max (3, (int) (fs * ms[a] * .001f)); apz[a][0].prepare (apLen[a] + 4); }
    }
};

class Pride
{
public:
    static constexpr int maxVoices = 16;
    int lookahead() const { return look; }

    void prepare (float rate, bool live)
    {
        fs = rate; glide = coef (.004f, fs); look = live ? 0 : (int) (fs * .020f);
        for (auto& d : lead) d.prepare (look + 8);
        int n = 1; while (n < (int) (fs * .45f)) n <<= 1; hist.assign ((size_t) n, 0.f); lowb.assign ((size_t) n, 0.f); mask = n - 1;
        dec = std::max (1, (int) (fs / 12000.f + .5f)); dfs = fs / (float) dec; hopA = (int) (fs * .005f);
        dbuf.assign (1024, 0.f);
        for (auto& d : room) d.prepare ((int) (fs * .07f));
        aa.set (Svf::lp, fs, std::min (3500.f, dfs * .3f), .7f); low.set (Svf::lp, fs, 900.f, .7f);
        reset();
    }
    void reset()
    {
        std::fill (hist.begin(), hist.end(), 0.f); std::fill (lowb.begin(), lowb.end(), 0.f); std::fill (dbuf.begin(), dbuf.end(), 0.f);
        for (auto& d : lead) d.clear(); for (auto& d : room) d.clear();
        aa.reset(); low.reset(); roomLp[0].reset(); roomLp[1].reset(); now = 0; dw = 0; dc = 0; hc = 0; nMarks = 0; nextMark = 0; nOn = 0; lastOn = -1000000; envF = envS = -90; gate = 0;
        for (auto& f : track) f = {};
        nTrack = 0; period = fs * .005f; voicing = 0;
        Rng seed; seed.s = 0x51f15e;
        for (int i = 0; i < maxVoices; ++i)
        {
            auto& v = v_[i]; v = Voice(); v.rng.s = 7919u * (uint32_t) (i + 3) + 13u; for (int k = 0; k < 8; ++k) v.rng.uni();
            // casting: each pair leans apart, later pairs are bigger or smaller animals
            static const float size[16] = { .965f, 1.035f, .935f, 1.055f, 1.018f, .95f, .90f, 1.09f, .975f, 1.07f, .87f, 1.025f, .915f, 1.115f, .845f, 1.045f };
            v.throat = size[i]; v.pan = home (i); v.walk.s = 104729u * (uint32_t) (i + 5) + 77u; for (int k = 0; k < 12; ++k) v.walk.uni(); v.spot = v.walk.bi(); v.wait = v.walk.uni(); v.gl = v.glTo = std::cos ((v.pan + 1.f) * .25f * pi) * 1.2f; v.gR = v.gRTo = std::sin ((v.pan + 1.f) * .25f * pi) * 1.2f; where[i] = v.pan; v.tune = v.rng.gauss() * 6.f; v.vibRate = 4.6f + 1.9f * v.rng.uni(); v.vibDepth = 4.f + 9.f * v.rng.uni();
            v.rasp = i % 3 == 1 ? .30f : (i % 3 == 2 ? .16f : .05f); v.tau = nextTiming (v); v.vibPh = v.rng.uni() * 6.28f;
            v.lo.set (Svf::loShelf, fs, 190.f + 70.f * v.rng.uni(), .7f, -4.f - 3.f * v.rng.uni());
            v.mid.set (Svf::bell, fs, 700.f * std::pow (5.f, v.rng.uni()), .9f, 3.6f * v.rng.bi()); v.hi.set (Svf::hiShelf, fs, 5200.f + 2500.f * v.rng.uni(), .6f, -2.5f - 3.5f * v.rng.uni());
        }
    }

    // SCATTER: every lion wanders on its own. Each picks a random spot, strolls there at its own pace, then picks another.
    // The knob sets how far it may leave its home spot and how restless it is; at 0 they are all home within a tenth of a second.
    void roam (float scatter, float dt)
    {
        const float s = clamp01 (scatter); reach += (s - reach) * (1.f - std::exp (-dt / (s < reach ? .012f : .08f))); if (std::abs (reach - s) < .0005f) reach = s;
        for (int i = 0; i < maxVoices; ++i)
        {
            auto& v = v_[i];
            if ((v.wait -= dt * (.54f + 1.32f * s)) <= 0.f) { v.spot = v.walk.bi(); v.wait = .35f + 1.1f * v.walk.uni(); v.pace = 2.2f + 3.6f * v.walk.uni(); }
            const float k = 1.f - std::exp (-dt * v.pace * (.54f + 1.32f * s)); v.mid1 += (v.spot - v.mid1) * k; v.at += (v.mid1 - v.at) * k;     // two easings: no sudden turns
            const float pan = clamp (v.pan + (1.5f * v.at - v.pan) * std::pow (reach, .8f), -1.f, 1.f), a = (pan + 1.f) * .25f * pi;
            v.glTo = std::cos (a) * 1.2f; v.gRTo = std::sin (a) * 1.2f; where[i].store (pan, std::memory_order_relaxed);
        }
    }
    std::atomic<float> where[maxVoices] {};                                     // current position of each lion, for the window
    static float home (int i) { static const float pan[16] = { -1, 1, -.72f, .72f, .9f, -.9f, -.45f, .45f, .62f, -.62f, -.98f, .98f, .28f, -.28f, -.82f, .82f }; return pan[i]; }

    void control (bool on, int voices, float looseness, float blend)
    {
        const int n = on ? std::max (0, std::min (maxVoices, voices)) : 0;
        loose = .35f + 1.2f * looseness;                                        // even "tight" is still a second take
        float pw = 0;
        for (int i = 0; i < maxVoices; ++i)
        {
            const float g = i < n ? blend * 1.2f * std::pow ((float) n, -.31f) : 0.f; v_[i].want = g; pw += g * g;
        }
        roomAmt = n < 4 ? .05f : .08f + .014f * (float) n; trimWant = 1.f / std::sqrt (1.f + .45f * pw); active = n > 0;
    }

    // l, r come in as the lead and leave as the lead (delayed by the lookahead); the takes are added after "widen" has run on the lead
    template <class Widen> void process (float* l, float* r, int n, Widen&& widen)
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = .5f * (l[i] + r[i]);
            const int w = (int) (now & mask); hist[(size_t) w] = m; lowb[(size_t) w] = low.tick (m, 0);
            const float d = aa.tick (m, 0); if (++dc >= dec) { dc = 0; dbuf[(size_t) (dw & 1023)] = d; ++dw; }
            eAcc += m * m; if (++hc >= hopA) { hc = 0; if (active || tailOn) analyse(); eAcc = 0; }
            lead[0].push (l[i]); lead[1].push (r[i]);
            float a = lead[0].get (look), b = lead[1].get (look);
            widen (a, b);
            if (active || tailOn)
            {
                float bl = 0, br = 0; bool any = false;
                for (auto& v : v_)
                {
                    v.gain += (v.want - v.gain) * .0006f;
                    if (v.gain < 1e-4f && v.want == 0.f) { v.started = false; continue; }
                    any = true; v.gl += (v.glTo - v.gl) * glide; v.gR += (v.gRTo - v.gR) * glide; const float x = voiceTick (v) * v.gain; bl += x * v.gl; br += x * v.gR;
                }
                tailOn = any;
                room[0].push (roomLp[0].tick (bl, 0)); room[1].push (roomLp[1].tick (br, 0));
                static const float t0[5] = { .0071f, .0127f, .0193f, .0289f, .0437f }, t1[5] = { .0083f, .0149f, .0221f, .0317f, .0409f };
                float rl = 0, rr = 0;
                for (int k = 0; k < 5; ++k) { const float g = 1.f - .14f * (float) k; rl += g * room[k & 1 ? 0 : 1].get ((int) (fs * t0[k])); rr += g * room[k & 1 ? 1 : 0].get ((int) (fs * t1[k])); }
                bl += rl * roomAmt; br += rr * roomAmt;
                trim += (trimWant - trim) * .0006f;
                a = (a + bl) * trim; b = (b + br) * trim;
            }
            else trim = 1.f;
            l[i] = a; r[i] = b; ++now;
        }
    }

    float debugPeriod() const { return period; } float debugVoicing() const { return voicing; }

private:
    struct Grain { double src = 0; float rate = 1, g = 0; int n = 0, len = 0; bool on = false; };
    struct Voice
    {
        Rng rng, walk; float spot = 0, mid1 = 0, at = 0, wait = 0, pace = 3, glTo = 0, gRTo = 0; Grain gr[6]; double next = 0; bool started = false, flip = false;
        float throat = 1, pan = 0, gl = 0, gR = 0, pend = -1, tune = 0, note = 0, scoop = 0, drift = 0, driftTo = 0, vibRate = 5, vibDepth = 6, vibPh = 0, rasp = 0, level = 1, levelTo = 1, tau = .01f, tauDrift = 0;
        float gain = 0, want = 0; double onAt = 0; int64_t seenOn = -1; Svf lo, mid, hi;
    };
    struct Track { int64_t at = 0; float period = 200, voicing = 0; };
    Voice v_[maxVoices];

    float reach = 0, glide = .01f, fs = 48000, dfs = 12000, loose = 1, trim = 1, trimWant = 1, roomAmt = 0, eAcc = 0, envF = -90, envS = -90, gate = 0, period = 240, voicing = 0;
    int look = 0, mask = 0, dec = 4, dc = 0, dw = 0, hopA = 240, hc = 0; bool active = false, tailOn = false; int64_t now = 0;
    std::vector<float> hist, lowb, dbuf; Delay lead[2], room[2]; Svf aa, low, roomLp[2];
    static constexpr int nTr = 128, nMk = 256;
    Track track[nTr]; int nTrack = 0; double marks[nMk] {}; int nMarks = 0; double nextMark = 0; double ons[16] {}; int nOn = 0; int64_t lastOn = 0;

    float nextTiming (Voice& v) const { return clamp (.010f + .0135f * v.rng.gauss() * loose, look > 0 ? -.012f : .0f, .048f); }

    void analyse()
    {
        // pitch, on a 12 kHz copy
        constexpr int win = 340; const int l0 = std::max (6, (int) (dfs / 1100.f)), l1 = std::min (400, (int) (dfs / 70.f));
        float x[win + 420]; const int tot = win + l1 + 1;
        for (int i = 0; i < tot; ++i) x[i] = dbuf[(size_t) ((dw - tot + i) & 1023)];
        float nsdf[420]; float e0 = 0, e1 = 0; for (int i = 0; i < win; ++i) e0 += x[i] * x[i];
        float best = 0;
        auto corr = [&x] (int t) { return dot (x, x + t, 340); };
        for (int i = 0; i < win; ++i) e1 += x[i + l0 - 1] * x[i + l0 - 1];
        for (int t = l0 - 1; t <= l1; ++t) { nsdf[t] = 2.f * corr (t) / (e0 + e1 + 1e-9f); if (t >= l0) best = std::max (best, nsdf[t]); e1 += x[t + win] * x[t + win] - x[t] * x[t]; }
        float per = (float) l0; bool got = false;
        for (int t = l0; t < l1; ++t) if (nsdf[t] > .86f * best && nsdf[t] >= nsdf[t - 1] && nsdf[t] >= nsdf[t + 1])
        { const float a = nsdf[t - 1], b = nsdf[t], c = nsdf[t + 1], den = a - 2 * b + c; per = (float) t + (std::abs (den) > 1e-9f ? .5f * (a - c) / den : 0.f); got = true; break; }
        const float db = powDb (eAcc / (float) hopA);
        voicing = got && db > -75.f ? smooth (.45f, .80f, best) : 0.f;
        if (voicing > .3f) period = per * (float) dec;
        track[nTrack % nTr] = { now - (int64_t) ((win + l1) / 2 * dec), voicing > .3f ? period : fs * .005f, voicing }; ++nTrack;

        // syllable starts
        envF += (db - envF) * .6f; envS += (db - envS) * (db < envS ? .22f : .045f);
        if (db > -58.f && envF - envS > 7.f && now - lastOn > (int64_t) (.11f * fs))
        { ons[nOn % 16] = (double) now - .008 * fs; ++nOn; lastOn = now; envS = envF - 2.f; }

        // glottal marks up to the newest safe point
        const double safe = (double) now - 2.0;
        if (nextMark < (double) now - .3 * fs) nextMark = (double) now - .2 * fs;
        while (true)
        {
            const Track& t = at (nextMark); const double r = t.period * .22;
            if (nextMark + r >= safe) break;
            double m = nextMark;
            if (t.voicing > .15f)
            {
                float bv = -1e9f; const int c = (int) nextMark, rr = (int) r;
                for (int k = -rr; k <= rr; ++k) { const float y = lowb[(size_t) ((c + k) & mask)] * (1.f - .25f * std::abs ((float) k) / (float) (rr + 1)); if (y > bv) { bv = y; m = c + k; } }
            }
            marks[nMarks % nMk] = m; ++nMarks; nextMark = m + t.period;
        }
    }
    const Track& at (double pos) const
    {
        const int lo = std::max (0, nTrack - nTr + 1);
        for (int i = nTrack - 1; i >= lo; --i) if ((double) track[i % nTr].at <= pos) return track[i % nTr];
        static const Track none {}; return nTrack ? track[lo % nTr] : none;
    }
    double nearestMark (double pos) const
    {
        double b = pos, bd = 1e18; const int lo = std::max (0, nMarks - nMk);
        for (int i = nMarks - 1; i >= lo; --i) { const double d = std::abs (marks[i % nMk] - pos); if (d < bd) { bd = d; b = marks[i % nMk]; } else if (marks[i % nMk] < pos) break; }
        return b;
    }

    void startGrain (Voice& v)
    {
        const double base = v.next - (double) look;                             // lead time heard at this instant
        // a syllable this voice has not reached yet?
        const int lo = std::max (0, nOn - 16);
        for (int i = std::max (lo, (int) v.seenOn); i < nOn; ++i)
        {
            const double on = ons[i % 16];
            if (v.pend < 0.f) v.pend = nextTiming (v);
            if (base - v.pend * fs >= on - .004 * fs)
            {
                v.tau = v.pend; v.pend = -1.f; v.seenOn = i + 1; v.onAt = v.next; v.tauDrift = 0;
                v.note = v.rng.gauss() * 8.f; v.scoop = -10.f + v.rng.gauss() * 24.f; v.levelTo = toGain (v.rng.gauss() * 1.5f * loose);
            }
            else break;
        }
        double pos = base - (v.tau + v.tauDrift) * fs;
        if (v.seenOn < nOn && v.pend >= 0.f) pos = std::min (pos, ons[(int) v.seenOn % 16] - .006 * fs - v.rng.uni() * .004 * fs);   // wait for your cue
        const Track tk = at (pos);
        const float P = tk.period, vo = tk.voicing, age = (float) ((v.next - v.onAt) / fs), dt = P / fs;
        if (v.rng.uni() < dt * 3.f) v.driftTo = v.rng.gauss() * 7.f;
        v.drift += (v.driftTo - v.drift) * std::min (1.f, dt * 5.f);
        v.tauDrift = clamp (v.tauDrift + v.rng.bi() * .0006f * loose, -.006f, .006f);
        v.vibPh += 6.2832f * v.vibRate * dt; if (v.vibPh > 6.2832f) { v.vibPh -= 6.2832f; v.vibRate = clamp (v.vibRate + v.rng.bi() * .3f, 4.3f, 6.8f); }
        const float cents = loose * (v.tune + v.note + v.drift + v.scoop * std::exp (-age / .085f) + v.vibDepth * smooth (.25f, .8f, age) * std::sin (v.vibPh));
        const float ratio = std::exp (cents * .000577623f), throat = 1.f + (v.throat - 1.f) * (.6f + .5f * loose);
        v.level += (v.levelTo - v.level) * std::min (1.f, dt * 14.f);
        // cycle picked at a glottal mark when sung, anywhere nearby when it is noise
        double src = vo > .3f ? nearestMark (pos) : pos;
        src += v.rng.bi() * (1.f - vo) * .0042f * fs * (.5f + .5f * loose);
        const double limit = v.next - (double) P * throat - 3.0;
        while (src > limit) src -= vo > .3f ? (double) P : (src - limit) + 1.0;
        const float jit = 1.f + v.rng.gauss() * (vo > .3f ? .004f + .02f * (1.f - vo) : .16f);
        const float space = P / ratio * jit;
        for (auto& g : v.gr) if (! g.on)
        {
            g.on = true; g.n = 0; g.len = std::max (8, (int) (2.f * P)); g.rate = throat; g.src = src - (double) P * throat;
            const float coh = vo * vo;
            g.g = v.level * (coh * (space / P) + (1.f - coh) * 1.155f) * (1.f + v.rng.gauss() * (.02f + .05f * (1.f - vo)));
            if (v.flip) g.g *= 1.f - v.rasp * (1.f - .85f * vo) * loose;       // period doubling: the "false cord" rattle of a scream
            v.flip = ! v.flip;
            break;
        }
        v.next += std::max (4.f, space);
    }

    inline float voiceTick (Voice& v)
    {
        if (! v.started) { v.started = true; v.next = (double) now; v.seenOn = nOn; v.pend = -1.f; v.lo.reset(); v.mid.reset(); v.hi.reset(); for (auto& g : v.gr) g.on = false; }
        while ((double) now >= v.next) startGrain (v);
        float s = 0;
        for (auto& g : v.gr) if (g.on)
        {
            const double p = g.src + (double) g.n * g.rate; const int64_t i = (int64_t) p; const float f = (float) (p - (double) i);
            const float a = hist[(size_t) ((i - 1) & mask)], b = hist[(size_t) (i & mask)], c = hist[(size_t) ((i + 1) & mask)], d = hist[(size_t) ((i + 2) & mask)];
            const float y = b + .5f * f * (c - a + f * (2.f * a - 5.f * b + 4.f * c - d + f * (3.f * (b - c) + d - a)));
            const float q = 1.f - std::abs ((float) g.n / (float) g.len * 2.f - 1.f);                     // halves of neighbouring windows add to exactly 1
            s += y * g.g * q * q * (3.f - 2.f * q);
            if (++g.n >= g.len) g.on = false;
        }
        return v.hi.tick (v.mid.tick (v.lo.tick (s, 0), 0), 0);
    }
};
}
