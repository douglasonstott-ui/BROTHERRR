#pragma once
#include "Dsp.h"
#include "AmpTables.h"
namespace tk {
struct AmpKnobs { float pad_ = 0; float gain = .5f, bass = .5f, mid = .5f, treble = .5f, presence = .5f, depth = .5f, master = .5f; float tight = .5f, chug = .5f, clank = .5f, watts = 1.0f; bool bright = false, boost = false; bool pre = false, p2_ = false; };

// One amp: input coupling -> cascaded triode stages with real coupling-cap / Miller corners -> tone stack (exact parts) ->
// master -> push-pull power stage with sag and presence/depth feedback -> output transformer -> matching EQ -> level match.
class Amp {
public:
    void prepare (double sr, int osStages) { fs = sr; base = osStages; os.stages = osStages; os.reset(); osfs = fs * (1 << osStages); reset(); dirty = true; spec = nullptr; }
    void reset() { for (auto& e : aE) e.reset(); dH.reset(); dA.reset(); dL.reset(); for (auto& h : hp) h.reset(); for (auto& l : lp) l.reset(); tight.reset(); tight2.reset(); stack.reset(); pres.reset(); dep.reset(); otH.reset(); otL.reset(); for (auto& e : eq) e.reset(); br.reset(); sagEnv = 0; for (auto& e : bias) e = 0; os.reset(); dcb.reset(); }
    void select (int i) { const AmpSpec* s = &ampSpecs()[(size_t) i]; if (s != spec) { spec = s; index = i; os.stages = std::max (1, base - (s->stages <= 2 ? 1 : 0)); osfs = fs * (1 << os.stages); reset(); dirty = true; } } // clean amps make few harmonics, so they need less oversampling
    void set (const AmpKnobs& k) { if (std::memcmp (&k, &kn, sizeof k) != 0) { kn = k; dirty = true; } }
    void process (float* x, int n) {
        if (spec == nullptr) return;
        if (dirty) update();
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < 4; ++j) { g[j].next(); }
            pg.next(); ot.next();
            if (iron && kn.pre) x[i] = preB (preH (x[i])); if (djent) x[i] = clk (dHp2 (dHp (x[i]))); const float key = x[i]; float y = os.run (x[i], [this] (float v) { return core (v); });
            y = dcb.hp (y); if (djent) y = djentPost (y, key);
            for (int b = 0; b < kEq; ++b) y = eq[b] (y);
            x[i] = y * ot.v;
        }
    }
    int currentIndex() const { return index; }
private:
    // Djent section: a steep low cut and pick-attack push before the gain keep low tunings from flubbing, then a tuned thump that only
    // fires on the attack puts the weight back after the gain, where it stays tight.
    inline float djentPost (float y, float key) { const float a = std::abs (key); cf += (a - cf) * (a > cf ? .05f : .0035f); cs += (cf - cs) * .0016f; const float hit = clamp01 ((cf / (cs + 1e-4f) - 1.15f) * 1.1f); ce += (hit - ce) * (hit > ce ? .012f : .00040f); const float lowb = cBp (y); return edge (y + lowb * ce * chugAmt); }
    inline float triode (float v, int s) {
        // grid conduction pushes the bias down on hard hits, then it recovers: gives bloom and even harmonics
        const float b = spec->bias[s] - bias[s] * spec->shift; const float y = sat (v + b) - sat (b);
        const float pos = v > 0.8f ? v - 0.8f : 0.0f; bias[s] += (std::min (pos, 3.0f) - bias[s]) * (pos > bias[s] ? atk : rel); return y;
    }
    inline float active (float v) { for (int i = 0; i < nE; ++i) v = aE[i] (v); return v; } // bass amps: active EQ, flat at noon
    inline float core (float v) {
        if (bk == 4) { // clean low end stays untouched while a band-limited copy is driven hard, then the two are blended
            v = tight2.hp (v) * g[0].v; float d = dA (dH (v)) * g[1].v; d = sat (d + .22f) - .2165f; d = dL (sat (d * 2.6f)); return power (active (v * (2.6f - 1.5f * blend) + d * blend * .85f)); }
        if (iron && kn.pre) v = v * .5f + .42f * sat (v * 4.2f); // the built-in pre boost: a mild overdrive ahead of the first tube
        v = tight2.hp (tight (v)) * g[0].v; const int N = nst;
        v = triode (v, 0); v = lp[0].lp (hp[0].hp (v));
        if (bk < 0 && ! spec->stackLast) v = stack (v) * spec->stackMake;
        v += brAmt * br.hp (v);
        v *= g[1].v;
        for (int s = 1; s < N; ++s) { v = triode (v, s); v = lp[s].lp (hp[s].hp (v)); if (s < N - 1) v *= g[2].v; }
        if (bk >= 0) { v = active (v); if (bk == 2) v = sat (v * drv) * drvInv; } else if (spec->stackLast) v = stack (v) * spec->stackMake;
        return power (v);
    }
    inline float power (float v) {
        v *= pg.v * wattIn; v = dep (pres (v));
        const float av = std::abs (v); sagEnv += (av - sagEnv) * (av > sagEnv ? sagA : sagR); v /= 1.0f + spec->sag * std::min (sagEnv, 2.0f);
        v = spec->solid ? (v / (1.0f + std::max (0.0f, std::abs (v) - 0.0f) * 0.12f)) : sat (v);
        return otL.lp (otH.hp (v)) * wattOut;
    }
    void update() {
        dirty = false; const auto& s = *spec; const bool bo = kn.boost && s.hasBoost; const bool first = fresh != spec; fresh = spec;
        nst = s.stages + (bo ? s.boostStages : 0);
        const float gt = std::pow (kn.gain, 1.35f); // audio taper
        const float vals[4] = { db (s.inDb), db (s.gainDb + (bo ? s.boostDb : 0.0f)) * (0.004f + 0.996f * gt), db (s.stageDb), 1.0f };
        for (int j = 0; j < 4; ++j) { g[j].rate (fs, 12.0f); g[j].t = vals[j]; if (first) g[j].v = vals[j]; }
        tight.hp (osfs, bo ? s.tightHz * 1.25 : s.tightHz, 0.62); tight2.set (osfs, 18.0);
        for (int j = 0; j < 5; ++j) { hp[j].set (osfs, s.hpHz[j]); lp[j].set (osfs, s.lpHz[j]); }
        br.set (osfs, 2200.0); brAmt = (kn.bright && index != kIron && index < kBass ? 2.2f : 0.0f) * (1.0f - gt) + s.brightFix * (1.0f - gt);
        djent = index == kDjent; if (djent) { const double th = 60 + 190 * kn.tight; dHp.hp (fs, th, .54); dHp2.hp (fs, th, 1.31); clk.peak (fs, 2900, .7, kn.clank * 11.0 - 1.0); edge.peak (fs, 4300, 1.1, kn.clank * 5.0 - 2.0); cBp.bp (fs, 104, .9); chugAmt = kn.chug * 2.6f; }
        iron = index == kIron; wattIn = wattOut = 1; ToneStack::Parts parts = s.parts;
        if (iron) { const float d = (1.0f - kn.watts) * 15.0f; wattIn = db (d); wattOut = db (-d * .72f); preH.hp (fs, 135, .6); preB.peak (fs, 850, .55, 6.0); if (kn.bright) { parts.C1 *= 2.2; parts.C2 *= .55; parts.C3 *= .5; } } // Watts: less headroom, same loudness. EQ Shift moves all three bands.
        stack.set (osfs, parts, kn.bass, s.midFix > 0 ? s.midFix : kn.mid, kn.treble);
        const float m = std::pow (kn.master, 1.5f) * 2.83f; pg.rate (fs, 12.0f); pg.t = db (s.powerDb) * (s.hasMaster ? (0.002f + m) : 1.0f); 
        const float p = s.presCut ? -(kn.presence - 0.5f) * 14.0f : (kn.presence - 0.5f) * s.presRange; pres.hs (osfs, s.presHz, p, 0.8);
        dep.peak (osfs, s.depHz, 0.75, s.hasDepth ? (kn.depth - 0.5f) * 13.0f : 0.0f);
        bk = index >= kBass ? index - kBass : -1; nE = 0;
        if (bk >= 0) { const double fs2 = osfs; const auto pm = [] (float v, double up, double dn) { return v > .5f ? (v - .5f) * 2 * up : (v - .5f) * 2 * dn; }; const auto ls = [&] (double f, double d) { aE[nE++].ls (fs2, f, d); }; const auto hs = [&] (double f, double d) { aE[nE++].hs (fs2, f, d); }; const auto pk = [&] (double f, double q, double d) { aE[nE++].peak (fs2, f, q, d); };
            if (bk == 0) { static const double mf[] = { 220, 450, 800, 1600, 3000 }; ls (95, pm (kn.bass, 12, 12)); pk (mf[std::min (4, (int) (kn.presence * 4.999f))], .8, pm (kn.mid, 10, 20)); hs (2300, pm (kn.treble, 15, 20)); if (kn.boost) { ls (70, 2.5); pk (500, .7, -10); } if (kn.bright) hs (4800, 9); }
            if (bk == 1) { ls (130, pm (kn.bass, 13, 15)); hs (1900, pm (kn.treble, 13, 17)); if (kn.bright) hs (2600, 6); }
            if (bk == 2) { ls (90, pm (kn.bass, 12, 12)); pk (250, .8, pm (kn.mid, 10, 12)); pk (1000, .8, pm (kn.presence, 10, 12)); hs (3600, pm (kn.treble, 13, 14)); if (kn.boost) { pk (550, .5, -8); } if (kn.bright) hs (5200, 7); const float d = kn.depth; drv = 1.0f + 9.0f * d * d; drvInv = 1.0f / (.35f + .65f * std::sqrt (drv)); }
            if (bk == 3) { ls (90, pm (kn.bass, 15, 15)); pk (400, .7, pm (kn.mid, 13, 13)); hs (3400, pm (kn.treble, 15, 15)); if (kn.boost) ls (60, 6); if (kn.bright) hs (5000, 7); }
            if (bk == 4) { ls (150, pm (kn.bass, 12, 12)); pk (500, .9, pm (kn.mid, 12, 12)); pk (2800, .9, pm (kn.presence, 12, 12)); hs (4200, pm (kn.treble, 12, 12)); dH.hp (fs2, kn.boost ? 70 : 210, .7); dA.peak (fs2, 2400, .5, kn.bright ? 9 : 3); dL.lp (fs2, kn.bright ? 7200 : 4600, .7); blend = kn.depth; } }
        // makeup: keep loudness sensible when the master drops, so turning down never leaves you with nothing
        ot.rate (fs, 12.0f); ot.t = db (s.levelDb) ; if (first) { pg.v = pg.t; ot.v = ot.t; }
        otH.set (osfs, bk >= 0 ? 14.0 : 28.0); otL.set (osfs, 15000.0);
        for (int b = 0; b < kEq; ++b) eq[b].peak (fs, eqHz()[b], b == 0 || b == kEq - 1 ? 0.8 : 1.15, s.eq[b]);
        dcb.set (fs, 12.0); atk = (float) (1 - std::exp (-1.0 / (osfs * 0.0012))); rel = (float) (1 - std::exp (-1.0 / (osfs * 0.030))); sagA = (float) (1 - std::exp (-1.0 / (osfs * 0.006))); sagR = (float) (1 - std::exp (-1.0 / (osfs * 0.11)));
    }
    double fs = 48000, osfs = 192000; const AmpSpec* spec = nullptr; const AmpSpec* fresh = nullptr; int index = 0, nst = 2, base = 2; AmpKnobs kn; bool dirty = true;
    OverSampler<4> os; Biquad tight, pres, dep, eq[kEq]; OnePole tight2, hp[5], lp[5], br, otH, otL, dcb; ToneStack stack; Smooth g[4], pg, ot;
    Biquad aE[6], dH, dA, dL; int bk = -1, nE = 0; float blend = .5f, drv = 1, drvInv = 1;
    Biquad dHp, dHp2, clk, edge, cBp; bool djent = false, iron = false; Biquad preH, preB; float wattIn = 1, wattOut = 1; float cf = 0, cs = 0, ce = 0, chugAmt = 0;
    float brAmt = 0, sagEnv = 0, bias[5] {}, atk = 0, rel = 0, sagA = 0, sagR = 0;
};
}
