#pragma once
#include "Dsp.h"
#include "Pitch.h"
#include "PedNet.h"
#include <atomic>
namespace tk {
enum PedalId { pGate, pComp, pWah, pScreamer, pKlown, pBlues, pOcduh, pPrecise, pRat, pTorsion, pMeddle, pMuffin, pFarce, pEq, pPhase, pChorus, pFlange, pCopy, pTime, pVerb, pWhammy, pMeow, kNumPedals };
// Where a pedal belongs: things that must hear a clean string first, then dirt from mild to wild, EQ, gate, swirly stuff, echoes, reverb last
inline int chainRank (int t) { switch (t) { case pWhammy: return 0; case pMeow: return 1; case pWah: return 2; case pComp: return 3; case pFarce: return 4; case pKlown: case pBlues: case pOcduh: case pScreamer: case pPrecise: return 5; case pRat: case pTorsion: case pMeddle: case pMuffin: return 6; case pEq: return 7; case pGate: return 8; case pPhase: return 9; case pFlange: return 10; case pChorus: return 11; case pCopy: case pTime: return 12; case pVerb: return 13; default: return 14; } }
inline bool afterAmp (int t) { return t == pChorus || t == pCopy || t == pTime || t == pVerb; }
struct Line { std::vector<float> b; int w = 0, mask = 0; void size (int n) { int s = 1; while (s < n + 8) s <<= 1; b.assign ((size_t) s, 0.0f); mask = s - 1; w = 0; } void clear() { std::fill (b.begin(), b.end(), 0.0f); } inline void push (float x) { b[(size_t) w] = x; w = (w + 1) & mask; }
    inline float at (float d) const { const int i = (int) d; const float f = d - (float) i; const auto g = [&] (int k) { return b[(size_t) ((w - 1 - k) & mask)]; }; const float a = g (i - 1 < 0 ? 0 : i - 1), y0 = g (i), y1 = g (i + 1), y2 = g (i + 2); const float c1 = 0.5f * (y1 - a), c2 = a - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - a) + 1.5f * (y0 - y1); return ((c3 * f + c2) * f + c1) * f + y0; } };

class Pedal {
public:
    void prepare (double sr) { fs = sr; for (int c = 0; c < 2; ++c) { dl[c].size ((int) (sr * 1.3)); } fdnReady = false; initVerb(); ps.prepare (sr); for (auto& s : sm) s.rate (sr, 18.0f); lvl.rate (sr, 12.0f); xf.rate (sr, 8.0f); xf.snap (0); os.stages = 2; type = -1; }
    // type and switch changes fade out, swap, then fade in: no clicks while you audition pedals
    int kind() const { return type; }
    void set (int newType, bool isOn, const float* knobs) { want = newType; on = isOn; if (std::memcmp (p, knobs, sizeof p) != 0) { std::memcpy (p, knobs, sizeof p); dirty = true; } }
    bool idle() const { return xf.v < 1.0e-4f && (! on || want < 0); }
    int current() const { return type; }
    float gateGain = 1.0f; void setTempo (float b) { if (std::abs (b - tempo) > .01f) { tempo = b; dirty = true; } }
    float tempo = 0; float synced (float samples) const { if (tempo < 30) return samples; const float q = (float) fs * 60.0f / tempo; static const float d[] = { .25f, 1.f / 3, .375f, .5f, 2.f / 3, .75f, 1.f, 1.5f, 2.f }; float b = samples, e = 1e9f; for (float v : d) { const float t = q * v, er = std::abs (std::log (t / samples)); if (t < (float) fs * 1.25f && er < e) { e = er; b = t; } } return b; }
    // worker thread hands over captures; they are swapped in while the pedal is silent
    void offer (PedNets* n) { delete fresh.exchange (n); } int loadedFor() const { return have.load(); }
    ~Pedal() { delete fresh.load(); delete junk.load(); }
    void collect() { delete junk.exchange (nullptr); }
    int meows = 0; float keyed = 0;
    void process (float* L, float* R, int n, const float* key = nullptr) { // key: the clean guitar, for pedals that react to your picking
        const bool swap = fresh.load() != nullptr && junk.load() == nullptr; if (swap && xf.v < 1.0e-3f) { junk = nets.release(); nets.reset (fresh.exchange (nullptr)); have = nets ? nets->type : -1; dirty = true; }
        if (idle() && type == want) return;
        if (want != type && xf.v < 1.0e-3f) { type = want; clear(); dirty = true; }
        xf.t = (on && want == type && type >= 0 && ! swap) ? 1.0f : 0.0f;
        if (type < 0) { xf.v = 0; return; }
        if (dirty) { update(); dirty = false; }
        if (R == nullptr && nets && nets->type == type) { nets->set (p[driveKnob (type)]); if (nets->now() != snapNow) { snapNow = nets->now(); update(); }
            for (int q = 0; q < n;) { const int m = std::min (PedNets::B, n - q); float w[PedNets::B]; std::memcpy (w, L + q, sizeof (float) * (size_t) m); nets->run (w, m); for (int i = 0; i < m; ++i) { xf.next(); const float k = type == pPrecise && p[3] > .02f ? gate (L[q + i], 1.0f) : 1.0f; const float v = cT[2] (cT[1] (cT[0] (w[i]))) * lvl.next() * k; L[q + i] += xf.v * (v - L[q + i]); } q += m; }
            if (xf.t < 0.5f && xf.v < 1.0e-3f) xf.v = 0; return; }
        for (int i = 0; i < n; ++i) { float l = L[i], r = R != nullptr ? R[i] : l; const float dl_ = l, dr_ = r; keyed = key != nullptr ? key[i] : l; tick (l, r, R != nullptr); xf.next(); L[i] = dl_ + xf.v * (l - dl_); if (R != nullptr) R[i] = dr_ + xf.v * (r - dr_); }
        if (xf.t < 0.5f && xf.v < 1.0e-3f) xf.v = 0;
    }
    static int driveKnob (int t) { return t == pTorsion || t == pMuffin ? 2 : t == pMeddle ? 3 : t == pFarce ? 1 : 0; }
    static bool canLoad (int t) { return t >= pScreamer && t <= pFarce; }
private:
    std::atomic<PedNets*> fresh { nullptr }, junk { nullptr }; std::unique_ptr<PedNets> nets; std::atomic<int> have { -1 }; Biquad cT[3]; int snapNow = -1; // tone controls around a captured pedal, neutral where it was captured
    static inline float hard (float x, float k = 0.12f) { const float a = std::abs (x); if (a < 1.0f - k) return x; const float t = (a - (1.0f - k)) / (2.0f * k); const float y = t >= 1.0f ? 1.0f : (1.0f - k) + 2.0f * k * (t - 0.5f * t * t); return x < 0 ? -y : y; }
    void clear() { for (auto& f : f_) f = Biquad(); ps.reset(); mt = 1; me1 = mk = h1 = h2 = 0; clickHp = Biquad(); dirty = true; since = 1 << 20; armed = true; pend = false; for (float& v : mdb) v = -120; cnt = 0; for (auto& o : o_) o.reset(); os.reset(); env = env2 = 0; ph = 0; for (auto& d : dl) d.clear(); fb[0] = fb[1] = 0; for (auto& a : apz) a = 0; snap = true; if (type == pVerb) initVerb(); }
    void update() {
        const double of = fs * 4; const float q0 = p[0], q1 = p[1], q2 = p[2], q3 = p[3], q4 = p[4]; const auto lev = [] (float v, float mx) { return v < 0.01f ? 0.0f : db ((v - 0.5f) * 2.0f * mx); };
        switch (type) {
            case pGate: thr = -75.0f + q0 * 50.0f; relK = (float) std::exp (-1.0 / (fs * (0.012 + 0.35 * q1 * q1))); f_[0].hp (fs, 90); lvl.t = 1; break;
            case pComp: lvl.t = lev (q0, 14); amt = q1; break;
            case pWah: lvl.t = 1; amt = q1; break;
            case pScreamer: o_[0].set (of, 720); gn = (float) (51e3 + 500e3 * std::pow (q0, 1.7)) / 4.7e3f; o_[1].set (of, 9500 - 3500 * q0); o_[2].set (of, 1150); f_[1].hs (fs, 1500, 1.5 + (q1 - 0.5f) * 20, 0.7); f_[2].hp (fs, 28, 0.7); lvl.t = lev (q2, 12) * .40f; break;
            case pKlown: gn = 2.0f + 70.0f * q0 * q0; amt = q0; o_[0].set (of, 110); o_[1].set (of, 6500); f_[0].hs (fs, 1000, (q1 - 0.55f) * 18, 0.6); f_[1].lp (fs, 5200, .55); f_[2].ls (fs, 110, 7.5); lvl.t = lev (q2, 12) * .55f; break;
            case pBlues: gn = 3.0f + 130.0f * q0 * q0; o_[0].set (of, 120); o_[1].set (of, 6800); f_[0].ls (fs, 130, 2.5); f_[1].hs (fs, 1700, (q1 - 0.55f) * 20, 0.6); lvl.t = lev (q2, 12) * 0.29f; break;
            case pOcduh: gn = 4.0f + 160.0f * q0 * q0; o_[0].set (of, 95); o_[1].set (of, 7500); f_[0].lp (fs, 1500 * std::pow (8.0, q1), 0.6); f_[1].peak (fs, 900, 0.7, 2.0); lvl.t = lev (q2, 12) * 0.18f; break;
            case pPrecise: gn = 13.0f + 130.0f * q0 * q0; o_[0].set (of, 180 + 900 * q1); o_[1].set (of, 7000); f_[0].peak (fs, 1100, 0.6, 1.5); f_[1].hs (fs, 2400, -3.5 + (q2 - 0.55f) * 20, 0.6); f_[2].hp (fs, 22 + 40 * q1, .6); lvl.t = lev (q4, 12) * .38f; thr = -90.0f + q3 * 55.0f; relK = (float) std::exp (-1.0 / (fs * 0.03)); break;
            case pRat: gn = 3.0f + 1000.0f * std::pow (q0, 2.4f); o_[0].set (of, 160 + 400 * q0); o_[1].set (of, 9000.0 / (1.0 + gn / 160.0)); o_[2].set (of, 32000.0 / (1 + 67 * std::pow (q1, 0.85))); lvl.t = lev (q2, 12) * 0.13f; break;
            case pTorsion: gn = 10.0f + 420.0f * q2 * q2; o_[0].set (of, 170); f_[2].peak (fs, 900, .6, 4.5); o_[1].set (of, 5200); f_[0].lp (fs, 234, 0.5); f_[1].hp (fs, 1063, 0.5); amt = q0; lvl.t = lev (q1, 12) * .27f; break;
            case pMeddle: gn = 40.0f + 900.0f * q3 * q3; o_[0].set (of, 60); o_[1].set (of, 9000); f_[0].peak (fs, 82, 1.5, (q1 - 0.5f) * 30); f_[1].peak (fs, 900, 1.5, (q2 - 0.5f) * 25); f_[2].peak (fs, 1450, 1.3, (q2 - 0.45f) * 26); f_[3].lp (fs, 7600, 0.62); f_[4].hp (fs, 45); lvl.t = lev (q0, 12) * db (-22.0f - 8 * std::max (0.0f, q2 - 0.5f)); break;
            case pMuffin: gn = 3.0f + 90.0f * q2 * q2; o_[0].set (of, 95); o_[1].set (of, 3200); o_[2].set (of, 55); o_[3].set (of, 3400); f_[0].lp (fs, 420, 0.5); f_[1].hp (fs, 1500, 0.5); amt = q1; lvl.t = lev (q0, 12) * 0.33f; break;
            case pFarce: gn = 4.0f + 260.0f * q1 * q1; o_[0].set (of, 40); o_[1].set (of, 5600); f_[0].lp (fs, 5000, 0.6); lvl.t = lev (q0, 12) * 0.16f; break;
            case pEq: for (int i = 0; i < 7; ++i) f_[i].peak (fs, 100.0 * std::pow (2.0, i), 1.1, (p[i] - 0.5f) * 30); lvl.t = db ((p[7] - 0.5f) * 30); break;
            case pPhase: rate = 0.06f * std::pow (110.0f, q0); amt = q1; lvl.t = 1; break;
            case pChorus: rate = 0.12f * std::pow (45.0f, q0); amt = q1; lvl.t = 1; mixv = q2; break;
            case pFlange: rate = 0.03f * std::pow (120.0f, q0); amt = q1; mixv = q2; lvl.t = 1; break;
            case pCopy: sm[0].t = synced ((float) fs * (0.02f + 0.58f * q2 * q2 + 0.05f * q2)); sm[1].t = q0 * 1.02f; sm[2].t = q1; amt = q3; f_[0].lp (fs, 2600, 0.6); f_[1].lp (fs, 2600, 0.6); f_[2].hp (fs, 90); f_[3].hp (fs, 90); lvl.t = 1; break;
            case pTime: sm[0].t = synced ((float) fs * (0.05f + 0.95f * q0 * q0 + 0.1f * q0 * (1 - q0))); sm[1].t = q1 * 0.97f; sm[2].t = q2; amt = q4; for (int c = 0; c < 2; ++c) { f_[(size_t) c].lp (fs, 900 * std::pow (16.0, q3), 0.6); f_[(size_t) (2 + c)].hp (fs, 110); } lvl.t = 1; break;
            case pVerb: decay = q0; sm[2].t = q3; amt = q4; sm[0].t = (float) fs * (0.001f + 0.15f * q1); { const double fc = 1500 * std::pow (9.0, q2); for (auto& d : damp) d.set (fs, fc); } { static const float ms[8] = { 37.1f, 43.7f, 52.3f, 61.9f, 71.3f, 83.9f, 97.1f, 109.7f }; const float rt = 0.5f * std::pow (24.0f, decay); for (int i = 0; i < 8; ++i) fg[i] = std::pow (10.0f, -3.0f * ms[i] * 0.001f / rt); } lvl.t = 1; break;
            case pWhammy: { const auto& m = whamModes()[whamIndex (q1)]; ps.setMode (q2 > .5f); ps.setSemis (m.heel + (m.toe - m.heel) * q0); amt = m.dry ? .80f : 0.f; lvl.t = m.dry ? .80f : 1.f; break; }
            case pMeow: ps.setMode (false); amt = 1.0f / (float) (fs * (0.34 + 1.2 * std::pow (q1, 1.6))); need = 9.0f - 5.5f * q0; hz = 3.4f - 1.5f * q0; clickHp.hp (fs, 2200, .7); kA = (float) (1 - std::exp (-1 / (fs * .0015))); kR = (float) (1 - std::exp (-1 / (fs * .06))); rate = .82f + .95f * q2; decay = q3; mixv = q4; thr = .05f * std::pow (.06f, q0); o_[0].set (of, 130); o_[1].set (of, 5200); lvl.t = 1; break;
            default: break;
        }
        if (nets && nets->type == type) { for (auto& b : cT) { b.b0 = 1; b.b1 = b.b2 = b.a1 = b.a2 = 0; } const auto l12 = [] (float v) { return v < .01f ? 0.0f : db ((v - .5f) * 24); };
            const bool mine = nets->own != nullptr; const float t0 = nets->toneAt(); // mine: the player's own captures, assumed to be made with the tone controls at noon
            // the real pot is slow up to noon and fast after it: measured from captures at 5, 8 and 10
            const auto ts = [] (float q) { return q < .5f ? (q - .5f) * 10.f : q < .8f ? (q - .5f) * 11.f : 3.3f + (q - .8f) * 24.f; };
            if (type == pScreamer) { cT[0].hs (fs, 1900, ts (q1) - ts (t0), .7); lvl.t = l12 (q2); } if (type == pKlown) { cT[0].hs (fs, 1000, (q1 - t0) * 18, .6); lvl.t = l12 (q2); } if (type == pRat) { cT[0].hs (fs, 1100, -(q1 - .5) * 22, .6); lvl.t = l12 (q2); }
            if (type == pTorsion) { cT[0].hs (fs, 1100, (q0 - .5) * 16, .6); cT[1].ls (fs, 260, -(q0 - .5) * 9, .6); lvl.t = l12 (q1); } if (type == pMuffin) { cT[0].hs (fs, 1200, (q1 - .5) * 16, .6); cT[1].ls (fs, 300, -(q1 - .5) * 10, .6); lvl.t = l12 (q0); }
            if (type == pMeddle) { const float r = mine ? .5f : 1.f; cT[0].peak (fs, 87, 1.2, (q1 - r) * 20); cT[1].peak (fs, 1000, .7, (q2 - r) * 25); lvl.t = l12 (q0); }
            if (type == pPrecise) { const float a = mine ? .5f : .6f; cT[0].ls (fs, 330, -(q1 - a) * 16, .6); cT[1].hs (fs, 1700, (q1 - a) * 7, .6); cT[2].hs (fs, 2400, (q2 - .55) * 20, .6); lvl.t = l12 (q4); }
            if (type == pBlues || type == pOcduh) { cT[0].hs (fs, 1300, (q1 - .5) * 16, .6); lvl.t = l12 (q2); } if (type == pFarce) lvl.t = l12 (q0); }
        if (snap) { snap = false; lvl.v = lvl.t; for (auto& s : sm) s.v = s.t; }
    }
    inline float lfo (float hz) { ph += hz / (float) fs; if (ph >= 1) ph -= 1; return ph; }
    static inline float tri (float x) { x -= std::floor (x); return x < 0.5f ? 4 * x - 1 : 3 - 4 * x; }
    static inline float sine (float x) { x -= std::floor (x); const float t = 2 * x - 1; const float y = 4 * t * (1 - std::abs (t)); return -(0.775f * y + 0.225f * y * std::abs (y)); }
    inline float gate (float key, float x) { const float a = std::abs (f_[7] (key)); env = a > env ? env + (a - env) * 0.25f : env * relK; const float d = todb (env + 1e-7f); const float t = clamp01 ((d - thr + 6.0f) / 6.0f); env2 += (t - env2) * (t > env2 ? 0.02f : 0.002f); gateGain = env2; return x * env2 * env2; }
    void tick (float& l, float& r, bool st) {
        lvl.next(); const float x = l;
        switch (type) {
            case pGate: { const float k = gate (x, 1.0f); l *= k; r *= k; return; }
            case pComp: { const float s = x * (4.0f + 26.0f * amt); const float a = std::abs (s) * env2g(); env += (a - env) * (a > env ? 0.0050f : 0.00008f); const float g = 1.0f / (1.0f + std::max (0.0f, env * 7.0f - 0.35f)); compG = g; const float mk = 1.0f + 5.0f * amt; l = sat (l * g * mk * 0.7f) * 1.43f * lvl.v; r = st ? sat (r * g * mk * 0.7f) * 1.43f * lvl.v : l; return; }
            case pWah: { env += (std::abs (x) - env) * (std::abs (x) > env ? 0.01f : 0.0004f); const float pos = clamp01 (p[0] * (1 - p[2]) + p[2] * clamp01 (env * 4.5f) + (p[2] > 0.01f ? p[0] * 0.2f * p[2] : 0.0f)); env2 += (pos - env2) * 0.002f; if (++cnt % 16 == 0) { const double f = 380 * std::pow (5.2, env2); f_[0].bp (fs, f, 2.2 + 5.5 * amt); f_[1].set (f_[0].b0, 0, f_[0].b2, 1, f_[0].a1, f_[0].a2); } l = f_[0] (x) * (2.6f + 1.6f * amt) + x * 0.08f; r = l; return; }
            case pScreamer: { const float y = os.run (x, [this] (float v) { const float h = o_[0].hp (v); return o_[2].lp (v * .8f + o_[1].lp (0.42f * sat (h * gn * 4.0f))); }); l = f_[2] (f_[1] (y)) * lvl.v; break; }
            case pKlown: { const float y = os.run (x, [this] (float v) { const float h = o_[0].hp (v); return o_[1].lp (0.36f * hard (h * gn, 0.5f)); }); l = f_[2] (f_[1] (f_[0] (x * (1.15f - 0.75f * amt) + y * (0.35f + 0.85f * amt)))) * lvl.v; break; }
            case pBlues: { const float y = os.run (x, [this] (float v) { float h = o_[0].hp (v) * std::sqrt (gn) * 1.6f; h = sat (h + 0.18f) - 0.178f; h = o_[1].lp (h) * std::sqrt (gn) * 0.42f; return 0.55f * (sat (h - 0.12f) + 0.119f); }); l = f_[1] (f_[0] (y)) * lvl.v; break; }
            case pOcduh: { const float y = os.run (x, [this] (float v) { return o_[1].lp (0.6f * hard (o_[0].hp (v) * gn, 0.35f)); }); l = f_[1] (f_[0] (y)) * lvl.v; break; }
            case pPrecise: { const float k = p[3] > 0.02f ? gate (x, 1.0f) : 1.0f; const float y = os.run (x, [this] (float v) { const float h = o_[0].hp (v); return v * 1.15f + o_[1].lp (0.40f * sat (h * gn * 2.4f)); }); l = f_[2] (f_[1] (f_[0] (y))) * lvl.v * k; break; }
            case pRat: { l = os.run (x, [this] (float v) { return o_[2].lp (hard (o_[1].lp (o_[0].hp (v) * gn + v), 0.1f)); }) * lvl.v; break; }
            case pTorsion: { const float y = os.run (x, [this] (float v) { float h = sat (v * 3.4f + 0.15f) - 0.149f; h = o_[0].hp (h) * gn * 0.30f; return 0.55f * hard (o_[1].lp (h), 0.25f); }); l = f_[2] (f_[0] (y) * (1.15f - amt) * 1.15f + f_[1] (y) * (amt + 0.12f) * 1.15f) * lvl.v; break; }
            case pMeddle: { float y = os.run (x, [this] (float v) { float h = sat (o_[0].hp (v) * std::sqrt (gn) * 1.5f); h = h * std::sqrt (gn) * 0.8f; const float a = std::abs (h); h = a < 0.06f ? 0.0f : (h > 0 ? h - 0.06f : h + 0.06f); return 0.6f * o_[1].lp (hard (h, 0.3f)); }); l = f_[4] (f_[3] (f_[2] (f_[1] (f_[0] (y))))) * lvl.v; break; }
            case pMuffin: { const float y = os.run (x, [this] (float v) { float h = o_[1].lp (sat (o_[0].hp (v) * gn * 1.8f)); h = o_[3].lp (sat (o_[2].hp (h) * 9.0f)); return h * 0.55f; }); l = (f_[0] (y) * (1.0f - amt) * 1.5f + f_[1] (y) * amt * 1.9f) * lvl.v; break; }
            case pFarce: { const float y = os.run (x, [this] (float v) { float h = o_[0].hp (v) * gn; env += (std::min (std::abs (h), 6.0f) - env) * 0.00012f; h += 0.35f - 0.05f * env; h = h > 0 ? sat (h * 0.9f) : 0.75f * hard (h * 1.6f, 0.2f); return o_[1].lp (h); }); l = f_[0] (dc (y)) * lvl.v * 0.8f; break; }
            case pEq: { float y = x; for (int i = 0; i < 7; ++i) y = f_[i] (y); l = y * lvl.v; break; }
            case pPhase: { const float m = std::pow (2.0f, 0.5f * (sine (lfo (rate)) + 1.0f) * (1.2f + 2.8f * amt)); const float w = (float) kPi * 260.0f * m / (float) fs, a = (1 - w) / (1 + w); float y = x + fb[0] * 0.35f * amt; for (int i = 0; i < 4; ++i) { const float o = -a * y + apz[i]; apz[i] = y + a * o; y = o; } fb[0] = y; l = 0.62f * (x + y); break; }
            case pChorus: { const float t = lfo (rate), ms = (float) fs * 0.001f; if (! st) { dl[0].push (x); const float w = dl[0].at (ms * (6.5f + 3.2f * amt * tri (t))); l = x * (1 - 0.45f * mixv) + f_[0] (w) * mixv * 0.85f; break; } dl[0].push (l); dl[1].push (r); const float wl = dl[0].at (ms * (6.5f + 3.2f * amt * tri (t))), wr = dl[1].at (ms * (7.3f + 3.2f * amt * tri (t + 0.35f))); l = l * (1 - 0.4f * mixv) + wl * mixv * 0.85f; r = r * (1 - 0.4f * mixv) + wr * mixv * 0.85f; return; }
            case pFlange: { const float t = lfo (rate), ms = (float) fs * 0.001f; const float s = 0.5f + 0.5f * sine (t), d0 = ms * (0.45f + 7.5f * amt * s * s); dl[0].push (l + fb[0] * 0.82f * mixv); const float w = dl[0].at (d0); fb[0] = w; const float dryL = l; l = 0.62f * (dryL + w); if (st) { const float s2 = 0.5f + 0.5f * sine (t + 0.12f); dl[1].push (r + fb[1] * 0.82f * mixv); const float w2 = dl[1].at (ms * (0.45f + 7.5f * amt * s2 * s2)); fb[1] = w2; r = 0.62f * (r + w2); return; } break; }
            case pCopy: { const float d = sm[0].next() * (1.0f + 0.0035f * amt * sine (lfo (0.7f))), f = sm[1].next(), m = sm[2].next(); const float mono = st ? 0.5f * (l + r) : l; const float w = f_[2] (f_[0] (dl[0].at (std::max (2.0f, d)))); dl[0].push (sat ((mono + w * f) * 0.8f) * 1.25f); l += w * m; r += w * m; if (! st) r = l; return; }
            case pTime: { const float d = sm[0].next(), f = sm[1].next(), m = sm[2].next(); const float a = dl[0].at (d), b = dl[1].at (d * (1.0f + (st ? 0.0f : 0.0f))); const float wa = f_[2] (f_[0] (a)), wb = f_[3] (f_[1] (b)); const float sp = st ? amt : 0.0f, in = st ? 0.5f * (l + r) : l; dl[0].push (in + f * (wa * (1 - sp) + wb * sp)); dl[1].push (in * (1 - sp) + f * (wb * (1 - sp) + wa * sp)); l += m * wa; r += m * wb; if (! st) r = l; return; }
            case pVerb: verb (l, r, st); return;
            case pWhammy: { const float wet = ps.process (x); l = wet * lvl.v + x * amt; break; }
            case pMeow: l = meow (x, keyed); break;
            default: return;
        }
        r = l;
    }
    // m - ee - ow: three vocal formants swept along the mouth shape of a meow. It listens to the clean guitar (key), whatever pedals come before it.
    // A pick starts a meow, and a meow that has started always gets finished: picks that land in the middle wait their turn. Held notes stretch the "ow".
    Shifter ps; float mt = 9, me1 = 0, mk = 0, need = 6, mdb[128] {}; int mw = 0; bool armed = true, pend = false; float fg3[3] { 1, .3f, .2f }, ft3[3] { 1, .3f, .2f }; float kA = .01f, kR = .0003f, hz = 0, h1 = 0, h2 = 0; int since = 0; Biquad clickHp;
    float meow (float x, float key) {
        const float a = std::abs (x), ak = std::abs (key); me1 += (a - me1) * (a > me1 ? .03f : .0006f); mk += (ak - mk) * (ak > mk ? kA : kR); ++since; const float hf = std::abs (clickHp (key)); h1 += (hf - h1) * (hf > h1 ? .2f : .004f); h2 += (h1 - h2) * .0012f; const bool click = h1 > h2 * hz && h1 > thr * .04f && since > (int) (fs * .11); if (click && mk > thr) { since = 0; pend = true; } // the snap of the pick, for notes picked over ringing strings
        const bool stretch = mt > .34f && mt < .74f && ! pend && mk > thr * 2; mt = std::min (1.0f, mt + amt * (stretch ? .45f : 1.0f));
        if (++cnt % 16 == 0) {
            const float now = todb (mk + 1e-6f); float low = now; for (float v : mdb) low = std::min (low, v); mdb[mw = (mw + 1) & 127] = now; const float up = now - low; // how far the level jumped within the last 40 ms
            if (up < need * .45f) armed = true; if (armed && up > need && mk > thr) { armed = false; if (since > (int) (fs * .11)) pend = true; } if (mk < thr * .5f) pend = false; if (pend && mt >= .93f) { mt = 0; pend = false; since = 0; ++meows; }
            struct K { float t, f1, f2, f3, g2, g3, g, b; }; static const K k[6] = { { 0, 250, 950, 2100, .10f, .04f, .14f, -.4f }, { .12f, 310, 2350, 3100, .80f, .5f, 1.1f, .35f }, { .34f, 760, 1750, 2700, .85f, .42f, 1.2f, 1.f }, { .55f, 840, 1250, 2550, .75f, .25f, 1.05f, .55f }, { .80f, 480, 820, 2300, .5f, .10f, .75f, -.35f }, { 1.f, 290, 640, 2150, .25f, .04f, .12f, -1.f } };
            int i = 0; while (i < 4 && mt > k[i + 1].t) ++i; float u = clamp01 ((mt - k[i].t) / (k[i + 1].t - k[i].t)); u = u * u * (3 - 2 * u); const auto L = [&] (float K::* m) { return k[i].*m + (k[i + 1].*m - k[i].*m) * u; };
            f_[0].bp (fs, L (&K::f1) * rate, 4.5); f_[1].bp (fs, L (&K::f2) * rate, 8.5); f_[2].bp (fs, L (&K::f3) * rate, 9.5); ft3[0] = L (&K::g); ft3[1] = ft3[0] * L (&K::g2); ft3[2] = ft3[0] * L (&K::g3); ps.setSemis (L (&K::b) * 3.2f * decay); }
        for (int i = 0; i < 3; ++i) fg3[i] += .004f * (ft3[i] - fg3[i]); const float y = ps.process (x); const float d = os.run (y, [this] (float v) { return o_[1].lp (sat (o_[0].hp (v) * 7.0f)); }) * std::min (1.0f, me1 * 5.0f + .02f);
        const float v = f_[0] (d) * fg3[0] * 1.5f + f_[1] (d) * fg3[1] * 2.6f + f_[2] (d) * fg3[2] * 3.2f; return x * (1 - mixv) + v * mixv * .62f; }
    float compG = 1; inline float env2g() const { return compG; }
    float dcz = 0; inline float dc (float v) { dcz += 0.0012f * (v - dcz); return v - dcz; }
    // ---- 8-line feedback network with modulated tank and optional octave shimmer
    Line fd[8], pre, shim; OnePole damp[8]; float fg[8] {}; float apb[4][1200] {}; int apw = 0; bool fdnReady = false; float sph = 0;
    void initVerb() { static const float ms[8] = { 37.1f, 43.7f, 52.3f, 61.9f, 71.3f, 83.9f, 97.1f, 109.7f }; if (! fdnReady) { for (int i = 0; i < 8; ++i) { fd[i].size ((int) (fs * 0.13)); len[i] = (float) (fs * ms[i] * 0.001); } pre.size ((int) (fs * 0.2)); shim.size ((int) (fs * 0.12)); fdnReady = true; } for (auto& f : fd) f.clear(); pre.clear(); shim.clear(); std::memset (apb, 0, sizeof apb); for (auto& d : damp) d.reset(); shv = 0; }
    float len[8] {}, shv = 0;
    void verb (float& l, float& r, bool st) {
        pre.push (st ? 0.5f * (l + r) : l); float x = pre.at (sm[0].next()); static const int al[4] = { 142, 379, 107, 277 }; const float sc = std::min (2.0f, (float) (fs / 48000.0)); apw = (apw + 1) % 1200;
        for (int k = 0; k < 4; ++k) { const int d = (int) ((float) al[k] * sc); const int ri = (apw - d + 1200) % 1200; const float z = apb[k][ri]; const float y = z - 0.68f * x; apb[k][apw] = x + 0.68f * y; x = y; }
        const float m = 0.0006f * (float) fs * 0.35f; const float t = lfo (0.33f); float o[8], s = 0; for (int i = 0; i < 8; ++i) { o[i] = damp[i].lp (fd[i].at (len[i] - 4.0f + m * sine (t + 0.125f * (float) i))) * fg[i]; s += o[i]; }
        s *= 0.25f; const float sh = shv * amt * 0.62f; for (int i = 0; i < 8; ++i) fd[i].push (x * (i % 2 ? 0.55f : -0.55f) + (o[i] - s) + sh * (i % 2 ? 0.5f : -0.5f));
        const float wl = (o[0] - o[2] + o[4] - o[6]) * 0.9f, wr = (o[1] - o[3] + o[5] - o[7]) * 0.9f;
        shim.push (0.5f * (wl + wr)); const float win = (float) fs * 0.055f; sph += 1.0f / win; if (sph >= 1) sph -= 1; float p2 = sph + 0.5f; if (p2 >= 1) p2 -= 1; const auto w = [] (float v) { const float q = std::sin ((float) kPi * v); return q * q; }; shv = shim.at (2 + win * (1 - sph)) * w (sph) + shim.at (2 + win * (1 - p2)) * w (p2);
        const float mx = sm[2].next(); l += (wl + 0.7f * shv * amt) * mx * 1.1f; r += (wr + 0.7f * shv * amt) * mx * 1.1f; if (! st) r = l;
    }
    double fs = 48000; int type = -1, want = -1, cnt = 0; bool on = false, dirty = true, snap = true; float p[8] {}; Biquad f_[8]; OnePole o_[4]; OverSampler<2> os; Smooth sm[3], lvl, xf; Line dl[2];
    float env = 0, env2 = 0, ph = 0, fb[2] {}, apz[4] {}, gn = 1, amt = 0, mixv = 0, rate = 1, thr = -60, relK = 0.999f, decay = .5f;
};
}
