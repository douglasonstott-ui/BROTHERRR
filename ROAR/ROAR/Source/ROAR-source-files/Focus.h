// FOCUS (room noise and room tail remover) and GROWL (breath control). Both live in one short-time spectrum.
//
// What happens to every slice of audio:
//  1. The room is learned continuously, per frequency: a speech-presence noise estimator, kept honest by the quietest
//     moment of the last few seconds, so a long scream is never mistaken for noise.
//  2. The tail of the room (late reflections) is predicted from what was sung just before.
//  3. The singer's pitch is found, and harmonics of that pitch are protected while the gaps between them are cleaned.
//  4. Every frequency gets its own gain from a log-spectral-amplitude estimator, eased so there is no watery warble.
//  5. Between phrases the floor drops much further than it does under the voice.
#pragma once
#include "Dsp.h"

namespace roar
{
class FocusGrowl
{
public:
    int latency() const { return R; }                                          // the short synthesis window, not the analysis window
    std::atomic<float> mVoice { 0 }, mCut { 0 }, mBreath { 0 };

    // size: analysis window (sets the frequency resolution). tail: synthesis window (sets the delay).
    void prepare (float rate, int size, int tail, int hopSize)
    {
        fs = rate; N = size; R = tail; hop = hopSize; K = N / 2 + 1; fft.prepare (N);
        const int M = R / 2;
        auto hann = [] (int i, int len) { return .5f - .5f * std::cos (2.f * pi * (float) i / (float) len); };
        win.assign ((size_t) N, 0.f); syn.assign ((size_t) N, 0.f);
        for (int i = 0; i < N; ++i) win[(size_t) i] = std::sqrt (i < N - M ? hann (i, 2 * (N - M)) : hann (i - (N - R), R));
        for (int i = N - R; i < N; ++i) syn[(size_t) i] = i < N - M ? hann (i - (N - R), R) / win[(size_t) i] : win[(size_t) i];
        ola = (float) hop / (float) M;                                          // overlapping frames add back to exactly 1
        z.resize ((size_t) N); ac.resize ((size_t) N);
        for (auto* v : { &P, &S, &lam, &pbar, &G, &prevA, &rev, &pr, &tmp, &curMin, &minAll }) v->assign ((size_t) K, 0.f);
        for (auto& v : hist) v.assign ((size_t) K, 0.f);
        for (auto& v : past) v.assign ((size_t) K, 0.f);
        ft = (float) hop / fs; binHz = fs / (float) N;
        subLen = std::max (1, (int) (.6f / ft));
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { in[c].assign ((size_t) N, 0.f); out[c].assign ((size_t) R, 0.f); }
        opos = 0; pos = 0; fill = 0; frames = 0; sub = 0; subPos = 0; pastPos = 0;
        std::fill (lam.begin(), lam.end(), 0.f); std::fill (S.begin(), S.end(), 0.f); std::fill (rev.begin(), rev.end(), 0.f); std::fill (prevA.begin(), prevA.end(), 0.f);
        std::fill (G.begin(), G.end(), 1.f); std::fill (pbar.begin(), pbar.end(), .5f); std::fill (curMin.begin(), curMin.end(), 1e30f); std::fill (minAll.begin(), minAll.end(), 1e30f);
        for (auto& v : hist) std::fill (v.begin(), v.end(), 1e30f);
        for (auto& v : past) std::fill (v.begin(), v.end(), 0.f);
        peakE = 0; voiceDb = -20.f + 10.f * std::log10 ((float) N * .25f);          // expect an ordinary vocal level until we have heard this one
        va = 0; breath = 0;
    }

    void process (float* L, float* Rr, int n, float focus, float growl)
    {
        for (int i = 0; i < n; ++i)
        {
            in[0][(size_t) pos] = L[i]; in[1][(size_t) pos] = Rr[i];
            L[i] = out[0][(size_t) opos]; Rr[i] = out[1][(size_t) opos];
            out[0][(size_t) opos] = out[1][(size_t) opos] = 0.f;
            if (++pos == N) pos = 0;
            if (++opos == R) opos = 0;
            if (++fill == hop) { fill = 0; frame (focus, growl); }
        }
    }

private:
    float fs = 48000, ft = .01f, binHz = 23.4f; int N = 2048, R = 1024, hop = 256, K = 1025, pos = 0, opos = 0, fill = 0, frames = 0; float ola = .5f;
    int sub = 0, subPos = 0, subLen = 50, pastPos = 0;
    static constexpr int nSub = 7, nPast = 16;
    Fft fft; std::vector<float> win, syn, P, S, lam, pbar, G, prevA, rev, pr, tmp, curMin, minAll, in[2], out[2];
    std::vector<float> hist[nSub], past[nPast]; std::vector<std::complex<float>> z, ac;
    float peakE = 0, voiceDb = -30, va = 0, breath = 0, f0 = 0, voiced = 0;

    static float expInt (float v)                                               // E1(v)
    {
        if (v < 1.f) { v = std::max (v, 1e-5f); return -std::log (v) - .57721566f + v * (.99999193f + v * (-.24991055f + v * (.05519968f + v * (-.00976004f + v * .00107857f)))); }
        if (v > 30.f) return 0.f;
        return std::exp (-v) / v * (v * v + 2.334733f * v + .250621f) / (v * v + 3.330657f * v + 1.681534f);
    }
    float band (const std::vector<float>& v, float a, float b) const
    { float s = 0; for (int k = std::max (1, (int) (a / binHz)); k <= std::min (K - 1, (int) (b / binHz)); ++k) s += v[(size_t) k]; return s; }

    void frame (float focus, float growl)
    {
        for (int i = 0; i < N; ++i) { const int j = (pos + i) % N; z[(size_t) i] = { in[0][(size_t) j] * win[(size_t) i], in[1][(size_t) j] * win[(size_t) i] }; }
        fft.run (z.data(), false);
        const float norm = 1.f / (float) N;
        float E = 0;
        for (int k = 0; k < K; ++k) { P[(size_t) k] = .5f * (std::norm (z[(size_t) k]) + std::norm (z[(size_t) ((N - k) % N)])) * norm; E += P[(size_t) k]; }
        const bool silent = E < 1e-9f;                                          // stopped transport or edited silence teaches us nothing
        if (! silent) { learnRoom (E); if (focus > .0005f || growl != 0.f) findPitch(); }     // the room is always learned, so a knob acts at once
        gains (E, silent, focus, growl);

        for (int k = 0; k < K; ++k) { z[(size_t) k] *= G[(size_t) k]; if (k > 0 && k < N / 2) z[(size_t) (N - k)] *= G[(size_t) k]; }
        fft.run (z.data(), true);
        const float g = ola * norm;
        for (int i = N - R, j = opos; i < N; ++i) { out[0][(size_t) j] += z[(size_t) i].real() * syn[(size_t) i] * g; out[1][(size_t) j] += z[(size_t) i].imag() * syn[(size_t) i] * g; if (++j == R) j = 0; }
    }

    void learnRoom (float E)
    {
        peakE = std::max (E, peakE * std::exp (-ft / 12.f));
        const float aS = std::exp (-ft / .05f), aN = std::exp (-ft / .07f), aP = std::exp (-ft / .15f);
        const bool first = frames == 0;
        constexpr float xi = 31.6f;
        for (int k = 0; k < K; ++k)
        {
            const size_t i = (size_t) k; const float p = P[i];
            S[i] = first ? p : aS * S[i] + (1.f - aS) * p;
            if (frames >= 5) curMin[i] = std::min (curMin[i], S[i]);
            if (first) lam[i] = p;
            const float post = p / (lam[i] + 1e-16f);
            float h = 1.f / (1.f + (1.f + xi) * std::exp (-std::min (post * xi / (1.f + xi), 60.f)));
            pbar[i] = aP * pbar[i] + (1.f - aP) * h;
            if (pbar[i] > .99f) h = std::min (h, .99f);
            pr[i] = h;
            lam[i] = aN * lam[i] + (1.f - aN) * ((1.f - h) * p + h * lam[i]);
            // never above what the quietest recent moment allows
            const float m = std::min (minAll[i], curMin[i]);
            if (m < 1e29f) lam[i] = clamp (lam[i], m * .7f, m * 3.2f);
        }
        if (++subPos >= subLen)
        {
            subPos = 0; hist[sub] = curMin; sub = (sub + 1) % nSub;
            std::fill (curMin.begin(), curMin.end(), 1e30f);
            for (int k = 0; k < K; ++k) { float m = 1e30f; for (auto& h : hist) m = std::min (m, h[(size_t) k]); minAll[(size_t) k] = m; }
        }
        {   // a room is never nearly as loud as the singer: without this, a loop of one long steady scream could be learned as "room"
            float t = 0; for (float v : lam) t += v;
            const float lim = std::max (.03f * peakE, 4e-4f * (float) N * .25f); if (t > lim) for (auto& v : lam) v *= lim / t;
        }
        ++frames;

        // room tail: about half a second of decay, fed by the sound of ~45 ms ago
        const int lag = std::min (nPast - 1, std::max (1, (int) (.045f / ft + .5f)));
        const auto& old = past[(pastPos + nPast - lag) % nPast];
        const float d = std::pow (10.f, -6.f * ft / .5f);
        for (int k = 0; k < K; ++k) rev[(size_t) k] = d * rev[(size_t) k] + (1.f - d) * old[(size_t) k];
        past[pastPos] = P; pastPos = (pastPos + 1) % nPast;
    }

    void findPitch()
    {
        for (int k = 0; k < K; ++k)
        {
            const float f = (float) k * binHz, a = f > 60.f && f < 3500.f ? std::pow (std::max (0.f, P[(size_t) k] - 1.5f * lam[(size_t) k]), .33f) : 0.f;
            ac[(size_t) k] = { a, 0.f }; if (k > 0 && k < N / 2) ac[(size_t) (N - k)] = { a, 0.f };
        }
        fft.run (ac.data(), false);
        const float r0 = ac[0].real() + 1e-12f; const int a = (int) (fs / 1000.f), b = std::min (N / 2 - 1, (int) (fs / 75.f));
        int best = a; float bv = 0;
        for (int t = a; t < b; ++t) { const float v = ac[(size_t) t].real(); if (v > bv * 1.03f && v >= ac[(size_t) (t - 1)].real() && v >= ac[(size_t) (t + 1)].real()) { bv = v; best = t; } }
        voiced = smooth (.22f, .5f, bv / r0); f0 = fs / (float) best;
    }

    void gains (float E, bool silent, float focus, float growl)
    {
        if (silent) { for (auto& g : G) g = 1.f; mCut = 0; mVoice = 0; mBreath = 0; va = 0; return; }
        const float f = clamp01 (focus), eDb = powDb (E);

        // is this the singer?
        float num = 0, den = 0;
        for (int k = std::max (1, (int) (150.f / binHz)); k < std::min (K, (int) (7000.f / binHz)); ++k)
        { const float w = 1.f / (float) (k + 8); num += w * powDb (std::max (1.f, P[(size_t) k] / (lam[(size_t) k] + 1e-16f))); den += w; }
        const float snr = num / den, rel = eDb - voiceDb;
        const float isV = std::max (smooth (4.5f, 9.f, snr) * smooth (-44.f, -30.f, rel), voiced * smooth (3.f, 6.f, snr) * smooth (-50.f, -36.f, rel));
        va = isV > va ? isV : std::max (isV, va - ft / .16f);
        if (isV > .6f && (voiced > .4f || rel > -12.f)) voiceDb += (eDb - voiceDb) * coef (eDb > voiceDb ? .12f : 5.f, 1.f / ft);
        else voiceDb -= ft * .4f;

        // breath: air noise, softer than the voice, louder than the room, not an "s"
        const float lo = band (P, 80, 350), mid = band (P, 500, 5000), hi = band (P, 5500, 14000), all = lo + mid + hi + 1e-16f;
        const float isB = (1.f - smooth (.25f, .6f, voiced)) * smooth (-52.f, -44.f, rel) * (1.f - smooth (-17.f, -10.f, rel)) * smooth (3.f, 6.f, snr)
                          * smooth (.3f, .5f, mid / all) * (1.f - smooth (.45f, .65f, hi / all));
        breath += (isB - breath) * coef (isB > breath ? .022f : .035f, 1.f / ft);
        const float gB = toGain (breath * (growl < 0 ? growl * 38.4f : growl * 12.f));

        if (f <= .0005f)
        {
            for (int k = 0; k < K; ++k) { G[(size_t) k] = gB; prevA[(size_t) k] = P[(size_t) k]; }
            mCut = 0; mVoice = va; mBreath = breath; return;
        }
        const float floorV = toGain (-20.4f * f), floorP = toGain (-28.8f * f - 55.2f * f * f), fl = std::exp (std::log (floorP) + (std::log (floorV) - std::log (floorP)) * smooth (0.f, .5f, va));
        const float dd = std::exp (-ft / .28f), rel1 = coef (.045f, 1.f / ft), sung = smooth (.25f, .8f, va), over = 1.f + 1.08f * f * (1.f - .9f * sung), tail = .12f * f * f * (1.f - .85f * sung);
        const float lnFl = std::log (fl);
        for (int k = 0; k < K; ++k)                                             // presence, eased across neighbours
        {
            const int a = std::max (0, k - 2), b = std::min (K - 1, k + 2); float s = 0; for (int j = a; j <= b; ++j) s += pr[(size_t) j];
            tmp[(size_t) k] = std::max (.75f * pr[(size_t) k] * smooth (.15f, .5f, s / (float) (b - a + 1)), s / (float) (b - a + 1));
        }
        float cutN = 0, cutD = 1e-16f;
        for (int k = 0; k < K; ++k)
        {
            const size_t i = (size_t) k; const float hz = (float) k * binHz;
            const float noise = over * lam[i] + tail * rev[i] + 1e-16f, post = std::min (P[i] / noise, 1e4f);
            const float xi = std::max (.003f, dd * prevA[i] / noise + (1.f - dd) * std::max (0.f, post - 1.f)), w = xi / (1.f + xi), v = w * post;
            float g = std::min (1.f, w * std::exp (.5f * expInt (v)));
            float p = tmp[i];
            if (voiced > .05f && hz > f0 * .6f && hz < 5000.f)                  // follow the singer's harmonics
            {
                const float h = hz / f0, off = std::abs (h - std::floor (h + .5f)) * f0 / (binHz * 1.6f), on = std::exp (-off * off);
                p = clamp01 (p + voiced * (on * smooth (1.2f, 3.f, post) * .8f - (1.f - on) * .3f * f * (1.f - smooth (4.f, 40.f, post))));
            }
            prevA[i] = g * g * P[i];
            g = std::exp (p * std::log (std::max (g, fl)) + (1.f - p) * lnFl);
            g = std::max (g, fl);
            // a clearly loud bin in a sung frame passes untouched
            g = std::max (g, smooth (5.f, 22.f, post) * sung);
            tmp[i] = tmp[i]; pr[i] = g;
            cutN += g * g * lam[i]; cutD += lam[i];
        }
        for (int k = 0; k < K; ++k)
        {
            const size_t i = (size_t) k; const float a = pr[(size_t) std::max (0, k - 1)], b = pr[i], c = pr[(size_t) std::min (K - 1, k + 1)];
            const float g = std::max (b * .5f + .25f * (a + c), b * .9f);
            G[i] = (g > G[i] / std::max (.001f, lastB) ? g : G[i] / std::max (.001f, lastB) + (g - G[i] / std::max (.001f, lastB)) * rel1) * gB;
        }
        lastB = gB;
        mCut = -powDb (cutN / cutD); mVoice = va; mBreath = breath;
    }
    float lastB = 1.f;
};
}
