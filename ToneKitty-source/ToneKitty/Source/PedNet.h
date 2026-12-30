#pragma once
// Captured drive pedals: the nearest capture to where the Drive knob sits, with the input trimmed the way the pot would
#include "Net.h"
namespace tk {
struct PedSnap { int net; float pos, out; bool knob; float tone = .5f; }; struct PedCapSpec { int n; PedSnap s[8]; }; // tone: where the tone control stood during the capture
struct PedNets {
    static constexpr int B = 32; int type = -1; const PedCapSpec* spec = nullptr; std::unique_ptr<PedCapSpec> own; // own: captures the player loaded
    float toneAt() const { return spec->s[mix > .5f && next >= 0 ? next : cur].tone; } int now() const { return mix > .5f && next >= 0 ? next : cur; }
    std::vector<std::unique_ptr<Net>> nets; int cur = 0, next = -1, warm = 0; float mix = 0, drive = .5f; Smooth g, g2, o, o2; bool first = true;
    static float trim (float d, float pos) { return (d - pos) * 26.0f; }
    void set (float d) { if (d == drive && ! first) return; drive = d; const auto& s = *spec; int pick = 0; for (int i = 1; i < s.n; ++i) if (d > .5f * (s.s[i].pos + s.s[i - 1].pos)) pick = i; if (first) { first = false; cur = pick; for (auto* q : { &g, &g2, &o, &o2 }) q->rate (48000, 10); aim (g, o, cur); g.snap (g.t); o.snap (o.t); } else if (pick != cur && next < 0) { next = pick; warm = 5000; mix = 0; aim (g2, o2, next); g2.snap (g2.t); o2.snap (o2.t); } aim (g, o, cur); if (next >= 0) aim (g2, o2, next); for (int i = 0; i < s.n; ++i) if (s.s[i].knob) nets[(size_t) i]->knob (d); }
    void aim (Smooth& a, Smooth& b, int i) { const auto& s = spec->s[i]; a.t = s.knob ? 1.0f : db (trim (drive, s.pos)); b.t = db (s.out); }
    void run (float* x, int n) { float y[B], w[B]; for (int i = 0; i < n; ++i) y[i] = x[i] * g.next(); nets[(size_t) cur]->run (y, w, n); for (int i = 0; i < n; ++i) w[i] *= o.next(); if (next >= 0) { float z[B]; for (int i = 0; i < n; ++i) z[i] = x[i] * g2.next(); nets[(size_t) next]->run (z, y, n); for (int i = 0; i < n; ++i) { if (warm > 0) --warm; else mix = std::min (1.0f, mix + 1.0f / 1000); w[i] += mix * (y[i] * o2.next() - w[i]); } if (mix >= 1) { cur = next; next = -1; g = g2; o = o2; } } std::memcpy (x, w, sizeof (float) * (size_t) n); }
};
}
