#pragma once
// The amp engine for every amp that has real captures. A capture is one amp at one setting, so each amp here is a small set of them:
// Gain picks the nearest capture and trims the signal going into it the way the real gain pot would, so moving the knob walks through real recordings of
// the amp cleaning up or saturating. Tone knobs are the real tone-stack circuit, applied as "where the knob is now" divided by "where it was when captured".
#include "Net.h"
#include "AmpTables.h"
#include "Amp.h"
#include "Pedals.h"
#include <atomic>
namespace tk {
struct CapSnap { int net; float pos, in, out; bool knob; };                    // net index, gain position it was captured at, input trim dB, output level dB, learned gain knob
constexpr int kSnaps = 10; constexpr float kOwnLevel = -22.0f;
struct CapAmpSpec { int nA, nB; CapSnap a[kSnaps], b[kSnaps]; float boostIn; int pre; float eq[kEq]; float clean; float la[7], lb[7]; const char* credit; }; // a: normal, b: boost/lead channel (empty: push a harder). pre: net that runs first (-1 none)
struct NetEntry { const char* name; int off, size; };
#include "CapData.inc"
#include "PedCapData.inc"
inline PedNets* makePedNets (int type, const char* blob) { const auto* s = pedCap (type); if (s == nullptr) return nullptr; auto* p = new PedNets(); p->type = type; p->spec = s; float z[32] {}, o[32]; for (int i = 0; i < s->n; ++i) { const auto& e = netEntries()[s->s[i].net]; p->nets.push_back (makeNet (blob + e.off, (size_t) e.size)); p->nets.back()->reset(); for (int k = 0; k < 200; ++k) p->nets.back()->run (z, o, 32); } return p; }
inline bool hasCaps (int amp) { return amp >= 0 && amp < kAmps && capAmps()[(size_t) amp].nA > 0; }
// new tone stack / captured tone stack. Both block DC, so that shared zero is divided out first to keep the inverse stable.
struct StackShift {
    double n[3] { 1, 0, 0 }, d[3] { 1, 0, 0 }, n2[4] { 1, 0, 0, 0 }, d2[4] { 1, 0, 0, 0 }, z[2] {}, y[3] {}; bool flat = true;
    void set (double fs, const ToneStack::Parts& p, double b, double m, double t, double b0, double m0, double t0) { flat = b == b0 && m == m0 && t == t0; ToneStack s, r; s.set (fs, p, b, m, t); r.set (fs, p, b0, m0, t0); const auto cut = [] (const double* q, double* o) { o[0] = q[0]; o[1] = q[1] + o[0]; o[2] = q[2] + o[1]; }; double cs[3], cr[3]; cut (s.b, cs); cut (r.b, cr); for (int i = 0; i < 3; ++i) { n[i] = cs[i] / cr[0]; d[i] = cr[i] / cr[0]; } for (int i = 0; i < 4; ++i) { n2[i] = i ? r.a[i] : 1; d2[i] = i ? s.a[i] : 1; } }
    void reset() { for (auto& v : z) v = 0; for (auto& v : y) v = 0; }
    inline float operator() (float x) { const double a = n[0] * x + z[0]; z[0] = n[1] * x - d[1] * a + z[1] + 1e-20; z[1] = n[2] * x - d[2] * a; const double b = n2[0] * a + y[0]; y[0] = n2[1] * a - d2[1] * b + y[1] + 1e-20; y[1] = n2[2] * a - d2[2] * b + y[2]; y[2] = n2[3] * a - d2[3] * b; return (float) b; }
};
class CapRig { // everything one amp needs, always at 48 kHz
public:
    static constexpr double fs = 48000; static constexpr int B = 32;
    const int amp;
    CapRig (int a, const char* blob) : amp (a), spec (capAmps()[(size_t) a]), as (ampSpecs()[(size_t) a]) {
        const auto get = [&] (int i) { const auto& e = netEntries()[i]; auto n = makeNet (blob + e.off, (size_t) e.size); n->reset(); return n; }; for (int i = 0; i < spec.nA; ++i) nets.push_back (get (spec.a[i].net)); for (int i = 0; i < spec.nB; ++i) nets.push_back (get (spec.b[i].net)); if (spec.pre >= 0) first = get (spec.pre); ready(); }
    CapRig (int a, std::unique_ptr<CapAmpSpec> s, std::vector<std::unique_ptr<Net>> own) : amp (a), mine (std::move (s)), spec (*mine), as (ampSpecs()[(size_t) a]), nets (std::move (own)) { ready(); } // the player's own pack
private: void ready() { float z[B] {}, o[B]; for (auto& n : nets) for (int i = 0; i < 200; ++i) n->run (z, o, B); if (first) for (int i = 0; i < 300; ++i) first->run (z, o, B); trim.rate (fs, 10); lev.rate (fs, 10); mas.rate (fs, 12); psh.rate (fs, 12); trim2.rate (fs, 10); lev2.rate (fs, 10); dc.set (fs, amp >= kBass ? 8 : 14); for (int b = 0; b < kEq; ++b) veq[b].peak (fs, eqHz()[b], b == 0 || b == kEq - 1 ? .8 : 1.15, spec.eq[b]); hasEq = false; for (float e : spec.eq) hasEq |= e != 0; }
public:
    static float taper (float g) { return todb (.004f + .996f * std::pow (g, 1.35f)); }
    int live() const { return cur; }
    void set (const AmpKnobs& k) { if (have && std::memcmp (&k, &kn, sizeof k) == 0) return; const bool first_ = ! have; kn = k; have = true;
        const bool bo = k.boost && as.hasBoost; const bool useB = bo && spec.nB > 0; const int base = useB ? spec.nA : 0, n = useB ? spec.nB : spec.nA; const CapSnap* s = useB ? spec.b : spec.a; int pick = 0; for (int i = 1; i < n; ++i) if (k.gain > .5f * (s[i].pos + s[i - 1].pos) + (cur == base + i ? -.012f : .012f)) pick = i;
        const auto in = [&] (const CapSnap& c) { return db (c.in + (c.knob ? 0.0f : taper (k.gain) - taper (c.pos)) + (bo && ! useB ? spec.boostIn : 0.0f)); };
        { static const float gp[7] = { .05f, .2f, .35f, .5f, .65f, .8f, 1.0f }; const float* t = bo ? spec.lb : spec.la; const float g = std::max (.05f, k.gain); int i = 0; while (i < 5 && g > gp[i + 1]) ++i; even = t[i] + (t[i + 1] - t[i]) * (g - gp[i]) / (gp[i + 1] - gp[i]); }
        const int want = base + pick; if (first_) cur = want; if (want != cur && next < 0) { next = want; warm = 5200; mix = 0; } const auto& c = snap (cur); trim.t = in (c); lev.t = db (c.out); if (next >= 0) { const auto& c2 = snap (next); trim2.t = in (c2); lev2.t = db (c2.out); if (warm == 5200) { trim2.snap (trim2.t); lev2.snap (lev2.t); } } if (first_) { trim.snap (trim.t); lev.snap (lev.t); }
        for (int i = 0; i < (int) nets.size(); ++i) if (snap (i).knob) nets[(size_t) i]->knob (k.gain); if (first) first->knob (std::min (1.0f, k.gain + (bo ? .25f : 0.0f)));
        const double mf = as.midFix > 0 ? as.midFix : k.mid; shift.set (fs, as.parts, k.bass, mf, k.treble, .5, as.midFix > 0 ? as.midFix : .5, .5); br.hs (fs, 1500, k.bright && amp != kIron ? 7.0 * (1 - k.gain) + 1.5 : 0); bright = k.bright && amp != kIron;
        pres.hs (fs, as.presHz, as.presCut ? -(k.presence - .5) * 14 : (k.presence - .5) * std::max (9.0f, as.presRange), .8); dep.peak (fs, as.depHz, .75, (k.depth - .5) * (as.hasDepth ? 13 : 0));
        float push = std::max (0.0f, k.master - .5f) * 12.0f; float md = todb (std::pow (std::max (.0001f, k.master), 1.5f) * 2.83f); if (! as.hasMaster) { push = md = 0; } if (amp == kIron) { push += (1 - k.watts) * 15; } if (spec.clean > 0) push += std::max (0.0f, taper (k.gain) - taper (.5f)) + (k.gain > .5f ? 4 * (k.gain - .5f) : 0); psh.t = db (push); mas.t = db ((md > 0 ? md * .35f : md) + even); if (first_) { psh.snap (psh.t); mas.snap (mas.t); }
        modern = amp == kRect && bo && mine == nullptr; if (modern) { mdR.peak (fs, 105, .95, 3.0); mdP.hs (fs, 2600, 2.0); } // MODERN has no negative feedback: the speaker's own bump and the top end come through
        djent = amp == kDjent; if (djent) { const double th = 60 + 190 * k.tight; dHp.hp (fs, th, .54); dHp2.hp (fs, th, 1.31); clk.peak (fs, 2900, .7, k.clank * 11.0 - 5.5); edge.peak (fs, 4300, 1.1, k.clank * 5.0 - 2.5); cBp.bp (fs, 104, .9); chug = k.chug * 2.0f; }
        iron = amp == kIron; if (iron) { preH.hp (fs, 135, .6); preB.peak (fs, 850, .55, 6.0); if (k.bright) { sw1.ls (fs, 160, 3); sw2.peak (fs, 520, .7, -4); } } }
    void process (float* x, int n) { for (int p = 0; p < n;) { const int m = std::min (B, n - p); block (x + p, m); p += m; } }
private:
    const CapSnap& snap (int i) const { return i < spec.nA ? spec.a[i] : spec.b[i - spec.nA]; }
    void block (float* x, int n) {
        float key[B], y[B], z[B], w[B]; const bool pre = ! as.stackLast; float a1 = 0; (void) a1;
        for (int i = 0; i < n; ++i) { float v = x[i]; if (iron && kn.pre) { v = preB (preH (v)); v = v * .5f + .42f * sat (v * 4.2f); } if (djent) v = clk (dHp2 (dHp (v))); key[i] = v; if (bright) v = br (v); if (pre && ! shift.flat) v = shift (v); x[i] = v; }
        if (first) { first->run (x, w, n); for (int i = 0; i < n; ++i) x[i] = w[i]; }
        for (int i = 0; i < n; ++i) y[i] = x[i] * trim.next(); nets[(size_t) cur]->run (y, w, n); for (int i = 0; i < n; ++i) w[i] *= lev.next();
        if (next >= 0) { for (int i = 0; i < n; ++i) z[i] = x[i] * trim2.next(); nets[(size_t) next]->run (z, y, n); for (int i = 0; i < n; ++i) { const float q = y[i] * lev2.next(); if (warm > 0) --warm; else mix = std::min (1.0f, mix + 1.0f / 1400); w[i] += mix * (q - w[i]); } if (mix >= 1) { cur = next; next = -1; trim.snap (trim2.v); lev.snap (lev2.v); have = false; auto k = kn; const auto t0 = trim, l0 = lev; const auto p0 = psh, m0 = mas; const int c0 = cur; set (k); cur = c0; (void) t0; (void) l0; psh.v = p0.v; mas.v = m0.v; } }
        for (int i = 0; i < n; ++i) { float v = dc.hp (w[i]); if (djent) { const float a = std::abs (key[i]); cf += (a - cf) * (a > cf ? .05f : .0035f); cs += (cf - cs) * .0016f; const float hit = clamp01 ((cf / (cs + 1e-4f) - 1.15f) * 1.1f); ce += (hit - ce) * (hit > ce ? .012f : .0004f); v = edge (v + cBp (v) * ce * chug); }
            if (! pre && ! shift.flat) v = shift (v); if (iron && kn.bright) v = sw2 (sw1 (v)); v = dep (pres (v)); const float g = psh.next(); if (g > 1.001f || spec.clean > 0) { const float c = spec.clean > 0 ? spec.clean : .55f; v = c * sat (v * g / c) / std::pow (g, .45f); } if (hasEq) for (auto& e : veq) v = e (v); if (modern) v = mdP (mdR (v)); x[i] = v * mas.next(); }
    }
    std::unique_ptr<CapAmpSpec> mine; const CapAmpSpec& spec; const AmpSpec& as; std::vector<std::unique_ptr<Net>> nets; std::unique_ptr<Net> first; AmpKnobs kn; bool have = false, bright = false, djent = false, iron = false, hasEq = false, modern = false; int cur = 0, next = -1, warm = 0; float mix = 0, even = 0;
    Smooth trim, lev, trim2, lev2, mas, psh; StackShift shift; Biquad br, pres, dep, veq[kEq], dHp, dHp2, clk, edge, cBp, preH, preB, sw1, sw2, mdR, mdP; OnePole dc; float cf = 0, cs = 0, ce = 0, chug = 1;
};
}
