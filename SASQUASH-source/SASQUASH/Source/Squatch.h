// The living Sasquatch: hears the low end, finds the beat, dances on it, and draws himself. Plain C++ (no JUCE) so it can be tested on its own.
// Everything is in the paintings' own 1344 x 756 space. Drawing is software with SSE2, so no graphics driver is involved.
#pragma once
#include <vector>
#include <memory>
#include <string>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <emmintrin.h>

// Written by the audio thread, read by the animation thread. Two numbers for every 2 ms of drums: low end (under 200 Hz) and everything.
struct Ear
{
    static constexpr int N = 4096; static constexpr float BLK = .002f;
    float lo[N] {}, hi[N] {}; std::atomic<uint32_t> w { 0 };
    void push (float l, float h) { const auto i = w.load (std::memory_order_relaxed); lo[i & (N - 1)] = l; hi[i & (N - 1)] = h; w.store (i + 1, std::memory_order_release); }
};

namespace squatch
{
    enum Ch { x, y, r, sq, tw, ch, gx, gy, z, spin, hx, hy, hr, nod, ht, pt, m, La, NUM = La + 24 };            // then for each arm+leg: a e w l h c o u kr kf K y
    enum Limb { a, e, w, l, h, c, o, u, kr, kf, K, ly, LIMB };
    struct Key { float t; int hL, hR, zL, zR; float v[NUM]; };
    struct Move { const char *id, *name; int group, feel; float mt; int b; float gr, n, dur; const Key* k; int nk; const char* drops; bool fx; float stink0, stink1; bool bug; };
    struct PartDef { const char* name; float u, v, w, h, x, y, s[2], e[2], f[2], c[2]; };
    #include "MoveData.inc"
}

class Squatch
{
public:
    enum Ch { x, y, r, sq, tw, ch, gx, gy, z, spin, hx, hy, hr, nod, ht, pt, m, La, NUM = La + 24 };            // then for each arm+leg: a e w l h c o u kr kf K y
    enum Limb { a, e, w, l, h, c, o, u, kr, kf, K, ly, LIMB };
    using Key = squatch::Key; using Move = squatch::Move; using PartDef = squatch::PartDef;
    using u32 = uint32_t;
    struct Img { int w = 0, h = 0; std::vector<u32> px; };
    static constexpr int W = 1344, H = 756;
    static constexpr int N_DANCE = squatch::N_DANCE, N_IDLE = squatch::N_IDLE; static constexpr const Move* MOVES = squatch::MOVES; static constexpr const PartDef* PARTS = squatch::PARTS;

    int width() const { return outW; } int height() const { return outH; }
    void setOutput (int want) { outW = std::max (672, std::min (W, want)) / 8 * 8; outH = (outW * H + W / 2) / W; }

    void shuffle (uint32_t s) { seed = s | 1u; }
    struct Art { int aw = 0, ah = 0; std::vector<u32> atlas, bg; };                                     // prepared once and shared by every window
    static std::shared_ptr<const Art> makeArt (const Img& colour, const Img& alpha, const Img& swamp)
    {
        auto a = std::make_shared<Art>(); a->aw = colour.w; a->ah = colour.h; a->atlas.resize (colour.px.size());
        for (size_t i = 0; i < a->atlas.size(); ++i) { const u32 al = alpha.px[i] & 255u, q = colour.px[i]; auto p = [&] (int s) { return (((q >> s) & 255u) * al + 127u) / 255u << s; }; a->atlas[i] = al << 24 | p (16) | p (8) | p (0); }   // premultiplied
        a->bg.resize ((size_t) (W * H));
        for (int j = 0; j < H; ++j) for (int i = 0; i < W; ++i)
        { const float dx = ((float) i / W - .5f) * 1.05f, dy = (float) j / H - .5f, k = .88f - (dx * dx + dy * dy) * .42f; const u32 q = swamp.px[(size_t) (j * swamp.w + i)]; auto p = [&] (int s) { return (u32) ((float) ((q >> s) & 255u) * k + .5f) << s; }; a->bg[(size_t) (j * W + i)] = 0xff000000u | p (16) | p (8) | p (0); }
        return a;
    }
    void setArt (std::shared_ptr<const Art> a)
    {
        art = std::move (a); aw = art->aw; ah = art->ah; buildMeshes(); for (auto& q : embers) q = { rnd (0, W), rnd (0, H), rnd (10, 34), rnd (0, 6), rnd (.03f, .085f) };
        out = idleBase(); for (auto& q : vel) q = 0;
    }
    void setArt (const Img& c, const Img& a, const Img& b) { setArt (makeArt (c, a, b)); }
    bool ready() const { return art != nullptr; }

    // ---- what the window asks for and shows
    std::atomic<int> wanted { -1 };                                              // -1: he picks his own moves. Otherwise an index into MOVES
    std::atomic<bool> half { false };
    struct View { static constexpr int COLS = 300; float low[COLS] {}, all[COLS] {}; float marks[64] {}, ticks[32] {}; int nm = 0, nt = 0, move = -1; float bpm = 0; bool dancing = false, halved = false; float slide = 0; };
    View view() const                                                            // call with the same lock that guards step()
    {
        View q; const int64_t c0 = col; for (int i = 0; i < View::COLS; ++i) { const auto k = (size_t) ((c0 - View::COLS + 1 + i) & 511); q.low[i] = cLow[k]; q.all[i] = cAll[k]; }
        auto place = [&] (float t) { return 1.f - (tv - t) / (View::COLS * COLT); };
        for (auto t : marks) if (place (t) > 0 && q.nm < 64) q.marks[q.nm++] = place (t);
        for (auto t : ticks) if (place (t) > 0 && q.nt < 32) q.ticks[q.nt++] = place (t);
        q.move = nowMove; q.dancing = dancing && lock >= 2; q.bpm = 60.f / T; q.halved = half.load(); q.slide = tv / COLT - (float) col; return q;
    }
    bool resting() const { return ! dancing && W_ <= 0 && actI < 0; }

    void step (float dt, Ear& src)
    {
        dt = std::min (dt, .09f); tv += dt; if (half.load() != wasHalf) { wasHalf = half.load(); lock = 0; T *= wasHalf ? 2.f : .5f; phi = wasHalf ? phi * .5f : phi * 2.f; if (B.m) start (B.m); pulse(); }
        advanceColumns(); Hit hit; const bool got = listen (dt, src, hit); think (dt, got ? &hit : nullptr);
    }

    // For the graphics card: the same puppet as a list of textured triangles in painting coordinates. Colours are already multiplied by alpha, and alpha 0 means added light.
    struct GV { float x, y, u, v, r, g, b, a; };
    void build (std::vector<GV>& to, float dt) { to.clear(); sink = &to; S_ = 1; camera(); scene (dt); sink = nullptr; }
    float energy() const { return clamp (kickS, 0, 1); } float cameraY() const { return camY; } float cameraZ() const { return camZ; } float time() const { return tv; }
    const Art& pictures() const { return *art; }

    // Opening the window: live through the last eight seconds of drums in a few milliseconds, so he is already on the beat in the very first frame.
    void catchUp (const Ear& src)
    {
        const auto now = src.w.load (std::memory_order_acquire); const uint32_t n = std::min<uint32_t> (now, 3960) / 8 * 8; auto past = std::make_unique<Ear>();
        for (uint32_t i = now - n; i != now;) { for (int k = 0; k < 8; ++k, ++i) past->push (src.lo[i & (Ear::N - 1)], src.hi[i & (Ear::N - 1)]); step (8 * Ear::BLK, *past); }
        rings.clear(); splashes.clear(); drops.clear(); puffs.clear(); stinks.clear(); primed = false;
    }

    // For the processor, when there is no graphics card to lean on
    void render (u32* dst, int strideIn, float dt) { D = dst; stride = strideIn; S_ = (float) outW / (float) W; camera(); background (energy()); scene (dt); }

private:
    std::vector<GV>* sink = nullptr;
    void camera() { camY = kickS * 1.6f; camZ = 1.02f + kickS * .008f; }
    void scene (float dt)
    {
        const float k = kickS;
        if (dancing && ringBeat != beat) { ringBeat = beat; if (haveFeet) for (auto& f : feet) if (f.y > 660) rings.push_back ({ f.x, 0, .8f }); }
        eachLive (rings, dt, .9f, [&] (Ring& q, float f) { quad (RING, q.x, 704, q.s * (.45f + f * 1.5f), q.s * (.4f + f * 1.1f), 0, { .78f, .86f, .76f, .75f * (1 - f) * (1 - f) }); });
        figure();
        if (stinkHand >= 0) { stinks.push_back ({ handAt[stinkHand].x, handAt[stinkHand].y, 0, rnd (0, 6) }); stinkHand = -1; }
        eachLive (stinks, dt, 1.5f, [&] (Stink& p, float f) { quad (GLOW, p.x + std::sin (p.t * 5 + p.p) * 10, p.y - f * 75, .35f + f * .5f, .3f + f * .45f, 0, { .55f, .78f, .22f, .5f * std::sin (f * PI) }); });
        if (actI >= 0 && MOVES[actI].bug && actT > .2f && actT < 4.55f)
        {
            const P2 b = bug (actT); const float f = .5f + .5f * std::sin (tv * 90); quad (GLOW, b.x, b.y, .3f, .24f, 0, { .05f, .03f, .05f, 1 }); quad (GLOW, b.x, b.y, .2f, .18f, 0, { .05f, .03f, .05f, 1 });
            for (float s : { -1.f, 1.f }) quad (GLOW, b.x + s * 7, b.y - 4, .2f, .08f + f * .14f, s * .6f, { .8f, .88f, .9f, .7f });
        }
        if (haveHead && dt > 0)                                                  // the mane is a spring hung on his head
        {
            const float vx = (headAt.x - headWas.x) / dt, vy = (headAt.y - headWas.y) / dt, t[2] { clamp (-vx * .055f, -46, 46), clamp (-vy * .05f, -42, 34) }; const int n = (int) std::ceil (dt / .006f); const float d = dt / (float) n;
            for (int i = 0; i < n; ++i) for (int q = 0; q < 2; ++q) { hairV[q] += ((t[q] - hair[q]) * 120 - hairV[q] * 9) * d; hair[q] = clamp (hair[q] + hairV[q] * d, -50, 50); }
        }
        headWas = headAt; haveHead = true;
        eachLive (splashes, dt, .42f, [&] (Ring& s, float f) { const float g = 1 - std::pow (1 - std::min (1.f, f * 2.2f), 2.f); quad (SPLASH, s.x, s.y, s.s * (.5f + g * .34f), s.s * .78f * g * (1 - f * f * .6f), 0, { .86f, .9f, .84f, (f < .3f ? 1.f : 1 - (f - .3f) / .7f) * .88f }); });
        eachLive (drops, dt, 9.f, [&] (Drop& d, float) { d.vy += 1150 * dt; d.x += d.vx * dt; d.y += d.vy * dt; if (d.y > 712) { d.t = 99; return; } quad (DROP, d.x, d.y, d.s, d.s, std::atan2 (-d.vx, d.vy) + PI, { 1, 1, 1, 1 }); });
        for (size_t i = puffs.size(); i-- > 0;) { auto& p = puffs[i]; p.t += dt; if (p.t < 0) continue; const float f = p.t / p.l; if (f >= 1) { puffs.erase (puffs.begin() + (long) i); continue; } quad (GLOW, headAt.x + p.side * (12 + p.vx * p.t), headAt.y - 6 + p.vy * p.t, p.s + f * 1.5f, p.s * .8f + f * 1.1f, 0, { .62f, .74f, .78f, .26f * std::sin (f * PI) }); }
        stage = false; for (int i = 0; i < 7; ++i) quad (GLOW, std::fmod ((float) (i * 251) + tv * (float) (7 + i * 2), 1900.f) - 280, (float) (598 + i % 3 * 26), 9, 1.25f, 0, { .48f, .56f, .62f, .085f + k * .03f });
        for (auto& q : embers)
        {
            q.y -= q.v * dt * (1 + k * 5); q.x += std::sin (tv + q.p) * 12 * dt; if (q.y < -10) { q.y = 760; q.x = rnd (0, W); } const float al = .55f + .45f * std::sin (tv * 5 + q.p * 3);
            quad (GLOW, q.x, q.y, q.s * 3.4f, q.s * 3.4f, 0, { 1, .42f, .22f, -.5f * al }); quad (GLOW, q.x, q.y, q.s, q.s * 1.5f, 0, { 1, .8f, .55f, -al });
        }
        stage = true;
    }

private:
    static constexpr float PI = 3.14159265f, RAD = PI / 180.f, CX = 672, PEL = 470, LEAD = .058f, COLT = .014f;
    struct P2 { float x = 0, y = 0; }; struct Pose { float v[NUM]; };
    struct Mod { float r, g, b, a; };                                            // a < 0 means light, added on top
    struct Hit { float t, age, v; };
    enum { TORSO, UPPER, HEAD, SHIN, THIGH, FORE, SHIN_S, FORE_S, HORN, OPEN, POINT, JAW, SPLASH, FIST, FLAT, GLOW, RING, MOUTH, DROP, PARTN };

    // ======================== small helpers
    uint32_t seed = 90210; float rnd (float lo, float hi) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return lo + (hi - lo) * (float) (seed & 0xffffff) / 16777216.f; }
    static float clamp (float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
    static float smooth (float t) { return t * t * (3 - 2 * t); } static float near1 (float v) { return v - std::floor (v + .5f); }
    static float len (P2 p) { return std::sqrt (p.x * p.x + p.y * p.y); } static P2 sub (P2 p, P2 q) { return { p.x - q.x, p.y - q.y }; } static P2 pt2 (const float* p) { return { p[0], p[1] }; }
    static float ang (P2 p, P2 q) { return std::atan2 (-(q.x - p.x), q.y - p.y) / RAD; }        // 0 down, 90 outward, 180 up
    static P2 dirv (float d) { return { -std::sin (d * RAD), std::cos (d * RAD) }; }
    static P2 bug (float t) { return { 672 + std::sin (t * 2.1f) * 135 * std::max (.45f, 1 - t * .12f) + std::sin (t * 13) * 7 + std::max (0.f, t - 3) * 18, 128 + std::cos (t * 3.1f) * 52 + std::sin (t * 17) * 6 }; }
    static int L (int limb) { return La + limb; } static int R (int limb) { return La + LIMB + limb; }
    template <class Q, class F> void eachLive (std::vector<Q>& v, float dt, float life, F f) { for (size_t i = v.size(); i-- > 0;) { v[i].t += dt; const float q = v[i].t / life; if (q >= 1) { v.erase (v.begin() + (long) i); continue; } f (v[i], q); } }

    // ======================== 1. listening: everything under 200 Hz
    float tv = 0, env = 0, peak = .05f, floor_ = 0, lastHitT = -9, silent = 99, allPk = .05f; double play = 0; float burst = 8; uint32_t seenW = 0; bool primed = false;
    std::vector<float> marks, ticks; std::vector<Hit> beats; int64_t col = 0; float cLow[512] {}, cAll[512] {};
    void advanceColumns() { const auto c1 = (int64_t) (tv / COLT); while (col < c1) { ++col; cLow[col & 511] = cAll[col & 511] = 0; } auto old = [this] (std::vector<float>& v) { while (! v.empty() && v.front() < tv - 4.4f) v.erase (v.begin()); }; old (marks); old (ticks); }
    bool listen (float dt, Ear& src, Hit& hit)
    {
        // DAWs hand audio over in lumps. A play head of our own glides through them, so he never stutters with the buffer size.
        const auto wr = src.w.load (std::memory_order_acquire); const auto came = wr - seenW; seenW = wr; if (! primed || came > 600) { primed = true; play = wr; burst = 8; }
        burst = std::max (burst * std::exp (-dt * .5f), (float) came); const double before = play; play += dt / Ear::BLK; const double room = (double) wr - play, want_ = burst * .5 + 1;
        if (room > burst * 3 + 250) play = (double) wr - want_; else play += (room - want_) * std::min (1.0, dt * 2.0); play = std::min (std::max (play, before), (double) wr);
        bool got = false; const auto i0 = (int64_t) before, i1 = (int64_t) play; if (i1 == i0) { silent += dt; return false; }
        constexpr float bl = Ear::BLK; static const float ke = std::exp (-bl / .045f), kf1 = 1 - std::exp (-bl / .11f), kf2 = 1 - std::exp (-bl / .05f), kp = std::exp (-bl / 5.f);
        for (int64_t i = std::max (i0, i1 - 400); i < i1; ++i)
        {
            const float p = src.lo[(size_t) i & (Ear::N - 1)], all = src.hi[(size_t) i & (Ear::N - 1)], t = tv - (float) (play - (double) i) * bl;
            env = std::max (p, env * ke); floor_ += (env - floor_) * (env > floor_ ? kf1 : kf2); peak = std::max ({ env, peak * kp, .012f }); allPk = std::max ({ all, allPk * kp, .02f });
            if (env > peak * .224f && env > floor_ * 1.28f && t - lastHitT > .11f) { lastHitT = t; got = true; hit = { t, tv - t, 0 }; }
            if (got) hit.v = std::max (hit.v, env / peak);
            const auto cc = (size_t) ((int64_t) (t / COLT) & 511); cLow[cc] = std::max (cLow[cc], clamp (env / peak, 0, 1)); cAll[cc] = std::max (cAll[cc], clamp (all / allPk, 0, 1));
        }
        silent = env > std::max (.006f, peak * .04f) ? 0.f : silent + dt; return got;
    }

    // ======================== 2. dancing: a beat clock, smooth curves between poses, and a damped spring in every joint
    struct Playing { const Move* m = nullptr; int b = 1, p0 = 0, k = -1; float offL = 0, offR = 0; };
    struct Layers { int hL, hR, zL, zR; };
    bool dancing = false, wasHalf = false; Pose out {}; float vel[NUM] {}; Playing A, B; float mixT = 1, W_ = 0, T = .55f, phi = 0, err = 0, kick = 0, kickS = 0, roar = 0, lastRoar = -9, breath = 0, gap = .6f, even = 1, odd = 1, left = 0, nextIdle = 5, offIL = 0, offIR = 0, lastHeard = -9, dropT = 0; bool exhaled = false;
    int lock = 0, beat = 0, nowMove = -1, dropW = 0, recent[8] { -1, -1, -1, -1, -1, -1, -1, -1 }, seen_[4] { -1, -1, -1, -1 }, lastWanted = -1; const Move* pend = nullptr;
    int actI = -1; float actT = 0; bool actFlip = false; int stinkHand = -1;
    int handNow[2] { 1, 1 }, handOld[2] { 1, 1 }; float handT[2] { 1, 1 }; int zNow[2] { 0, 0 };
    static constexpr float SWAP = .2f;

    Pose idleBase() const { Pose p; const float limb[LIMB] { 26.8f, 5.4f, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0 }; for (auto& q : p.v) q = 0; p.v[sq] = p.v[z] = p.v[spin] = 1; for (int i = 0; i < LIMB; ++i) p.v[L (i)] = p.v[R (i)] = limb[i]; return p; }
    static float delayOf (int k) { switch (k) { case r: case sq: return .05f; case tw: return .07f; case ch: case ht: return .08f; case nod: return .11f; case hr: return .12f; case hx: case hy: return .1f; default: break; } if (k >= La) { const int q = (k - La) % LIMB; return q == ly ? .08f : q == a ? .02f : q == e ? .06f : 0.f; } return 0; }
    static void springOf (int k, float& wn, float& zt)
    {
        wn = 21; zt = .82f; if (k >= La) { const int q = (k - La) % LIMB; if (q == o || q == u || q == K || q == kr || q == kf) { wn = 22; zt = .92f; } else if (q == a || q == l || q == h || q == c) { wn = 15; zt = .9f; } else if (q == e) wn = 13.5f; return; }
        switch (k) { case x: case y: case gx: case gy: case z: case pt: wn = 22; zt = .92f; break; case nod: case hr: case hx: case hy: case ht: wn = 16; zt = .68f; break; case m: wn = 20; zt = 1; break; default: break; }
    }
    // monotone cubic through the poses: eases in and out of each one and never overshoots on its own
    static float curve (const Move& mv, float f, int q)
    {
        const Key* k = mv.k; const int n = mv.nk; const float N = mv.n, uu = f - std::floor (f / N) * N; int i = n - 1; while (i >= 0 && k[i].t > uu) --i;
        auto at = [&] (int j) { return k[((j % n) + n) % n].v[q]; }; auto tt = [&] (int j) { const int g = (int) std::floor ((float) j / (float) n); return k[j - g * n].t + (float) g * N; };
        const float t0 = tt (i), t1 = tt (i + 1), v0 = at (i), v1 = at (i + 1), hh = t1 - t0, s = (v1 - v0) / hh, sa = (v0 - at (i - 1)) / (t0 - tt (i - 1)), sb = (at (i + 2) - v1) / (tt (i + 2) - t1);
        const float m0 = sa * s <= 0 ? 0 : 2 * sa * s / (sa + s), m1 = s * sb <= 0 ? 0 : 2 * s * sb / (s + sb), xx = (uu - t0) / hh, x2 = xx * xx, x3 = x2 * xx;
        return (2 * x3 - 3 * x2 + 1) * v0 + (x3 - 2 * x2 + xx) * hh * m0 + (3 * x2 - 2 * x3) * v1 + (x3 - x2) * hh * m1;
    }
    static float win (float t, float t0, float t1, float ee = .35f) { return clamp (std::min ((t - t0) / ee, (t1 - t) / ee), 0, 1); }
    static void special (const Move& mv, Pose& p, float t)
    {
        auto S = [] (float v) { return std::sin (v); }; const std::string id = mv.id; float* v = p.v;
        if (id == "hair") { const float q = (t - .1f) * 2 * PI, s = S (q), cs = std::cos (q); v[hx] += s * 56; v[nod] += cs * .9f; v[hr] -= s * 26; v[ht] += s * .7f; v[r] += S (q + .35f) * 10; v[x] -= S (q + .5f) * 16; v[L (a)] += s * 9; v[R (a)] -= s * 9; }
        else if (id == "pogo") { const float q = clamp ((t - .2f) / .68f, 0, 1); v[gy] -= 66 * std::pow (std::max (0.f, S (q * PI)), 1.5f); }
        else if (id == "i-head") { const float q = win (t, 1.4f, 4.5f); v[L (e)] += S (t * 19) * 7 * q; v[L (a)] += S (t * 19 + 1) * 2 * q; v[hr] += S (t * 19 + .6f) * 1.1f * q; }
        else if (id == "i-ponder") { const float q = win (t, 1.4f, 6.3f, .5f), s = S (t * 3.4f); v[L (e)] += s * 5 * q; v[L (a)] += s * 3 * q; }
        else if (id == "i-butt") { const float q = win (t, 2.2f, 4, .25f), s = S (t * 17); v[R (e)] += s * 8 * q; v[R (a)] += s * 3 * q; v[pt] += s * 1.6f * q; v[x] += s * 2.5f * q; const float g = win (t, 5.7f, 6.7f, .12f), f = std::max (0.f, S ((t - 5.7f) * 19)); v[nod] += f * .28f * g; v[ch] += f * .03f * g; const float n = win (t, 7.4f, 8.5f, .2f); v[ht] += S (t * 15) * .6f * n; v[R (e)] += S (t * 22) * 9 * n; }
        else if (id == "i-yawn") { const float q = win (t, 2.4f, 3.8f); v[L (a)] += S (t * 24) * .8f * q; v[R (a)] += S (t * 24) * .8f * q; }
        else if (id == "i-bug") { const float q = win (t, .4f, 4.4f, .5f); const P2 b = bug (t); v[ht] += (b.x - 672) / 120 * q; v[nod] += (b.y - 130) / 130 * q * .6f; v[hr] += (b.x - 672) / 120 * 4 * q; }
    }
    float turns (int k) const { return 360 * std::floor ((out.v[k] + 130) / 360); }                  // full circles a forearm has already made
    void start (const Move* mv)
    {
        int b = mv->b; while ((float) b * T < mv->mt) b *= 2;                                         // big moves take two beats rather than rushing
        int p0 = (int) std::floor (phi + LEAD / T + .5f); const int lean = even >= odd ? 0 : 1; if (b > 1) while ((((p0 - lean) % 2) + 2) % 2) --p0;
        A = B; B = { mv, b, p0, -1, turns (L (e)), turns (R (e)) }; mixT = 0; nowMove = (int) (mv - MOVES); left = (float) std::max (12, 8 * b); pend = nullptr; for (int i = 7; i > 0; --i) recent[i] = recent[i - 1]; recent[0] = nowMove;
    }
    const Move* choose()
    {
        const int want = wanted.load(); if (want >= 0 && want < N_DANCE) return MOVES + want;
        const int feel = gap < .3f ? 2 : gap > .6f ? 0 : 1; int pool[N_DANCE], n = 0; for (int i = 0; i < N_DANCE; ++i) { bool used = false; for (int q : recent) used |= q == i; if (! used && (MOVES[i].feel == feel || rnd (0, 1) < .25f)) pool[n++] = i; }
        if (n) return MOVES + pool[(int) rnd (0, (float) n)]; int i; do i = (int) rnd (0, (float) N_DANCE); while (i == nowMove); return MOVES + i;
    }
    Pose act (const Playing& q, float ph) const
    {
        Pose p; for (int k = 0; k < NUM; ++k) p.v[k] = curve (*q.m, (ph - (float) q.p0 - delayOf (k) * std::min ((float) q.b, 1.5f)) / (float) q.b, k); p.v[L (e)] += q.offL; p.v[R (e)] += q.offR;
        if (q.m->fx) { const float f = (ph - (float) q.p0) / (float) q.b; special (*q.m, p, f - std::floor (f)); } return p;
    }
    static Pose mix (const Pose& p, const Pose& q, float t) { Pose o_; for (int i = 0; i < NUM; ++i) o_.v[i] = p.v[i] + (q.v[i] - p.v[i]) * t; return o_; }

    struct Score { float s, c4, a4, c1, angle, T; };
    Score score (float TT) const
    {
        float s = 0, cs[3] {}, sn[3] {}; for (const auto& q : beats) { const float g = q.v * std::exp ((q.t - tv) / 4.5f); s += g; const float f = 2 * PI * (q.t - tv) / TT; float c1 = std::cos (f), s1 = std::sin (f); for (int i = 0; i < 3; ++i) { cs[i] += g * c1; sn[i] += g * s1; const float c2 = c1 * c1 - s1 * s1; s1 = 2 * c1 * s1; c1 = c2; } }
        float C[3]; for (int i = 0; i < 3; ++i) C[i] = std::sqrt (cs[i] * cs[i] + sn[i] * sn[i]) / s; const float b = std::log2 (60 / TT / (wasHalf ? 62.f : 106.f)) / .62f;
        return { (.9f * C[0] + .8f * C[1] + .35f * C[2]) * std::exp (-.5f * b * b), C[2], std::atan2 (sn[2], cs[2]) / 8 / PI, C[0], std::atan2 (sn[0], cs[0]) / 2 / PI, TT };
    }
    void pulse()
    {
        while (! beats.empty() && beats.front().t < tv - 8) beats.erase (beats.begin()); const float hi = wasHalf ? 75.f : 150.f;
        if (beats.size() < 4) { if (beats.size() > 1) { float g = beats[beats.size() - 1].t - beats[beats.size() - 2].t; if (g > .1f && g < 2.5f) { while (g < 60 / hi) g *= 2; while (g > 120 / hi) g /= 2; T = g; } } return; }
        Score best { -1, 0, 0, 0, 0, T }; for (float b = hi / 2; b < hi; b += .5f) { const auto q = score (60 / b); if (q.s > best.s) best = q; }
        const auto stay = score (T); const float bb = 60 / (stay.s * 1.1f > best.s && lock ? T : best.T); Score f { -1, 0, 0, 0, 0, T }; for (int i = -15; i <= 15; ++i) { const auto q = score (60 / (bb + (float) i * .1f)); if (q.s > f.s) f = q; }
        if (std::abs (f.T / T - 1) > .06f) T = f.T; else T += (f.T - T) * .35f;
        // drums sit on a quarter-beat grid: of the four places the beat could be, take the one carrying the most weight. Angles are measured from now.
        if (f.c4 > .45f) { int bj = 0; float bw = -1; const float now0 = near1 (-phi); for (int j = 0; j < 4; ++j) { const float off = f.a4 + (float) j / 4; float g = 0; for (const auto& q : beats) { const float p = std::abs (near1 ((q.t - tv) / f.T - off)); g += q.v * q.v * std::exp ((q.t - tv) / 5) * (p < .1f ? 1.f : p > .4f ? .35f : 0.f); } if (lock > 5 && std::abs (near1 (off - now0)) < .12f) g *= 1.25f; if (g > bw) { bw = g; bj = j; } } err = near1 (-f.a4 - (float) bj / 4 - phi); }
        else if (f.c1 > .1f) err = near1 (-f.angle - phi);
        ++lock;
    }
    void hear (const Hit& q)
    {
        beats.push_back (q); marks.push_back (q.t); kick = std::max (kick, q.v); const float g = q.t - lastHeard; lastHeard = q.t; if (g < 2) gap += (g - gap) * .25f;
        if (! dancing) { dancing = true; nextIdle = 4; phi = q.age / T; err = 0; lock = 0; beat = 0; even = odd = 1; beats.clear(); beats.push_back (q); B = {}; start (pend ? pend : choose()); A = {}; mixT = 1; }
        else { const int p = (int) std::floor (phi + .5f); if (std::abs (phi - (float) p) < .15f) { if (p % 2) odd = odd * .85f + q.v; else even = even * .85f + q.v; } }
        pulse(); if (q.v > .93f && W_ > .9f && tv - lastRoar > 9) { roar = 1; lastRoar = tv; }
    }
    void idleAct (int i) { actI = i; actT = 0; actFlip = ! MOVES[i].bug && rnd (0, 1) < .5f; for (int q = 3; q > 0; --q) seen_[q] = seen_[q - 1]; seen_[0] = i; nowMove = i; }
    Pose rest (float dt, Layers& lay)
    {
        const int want = wanted.load(); if (actI < 0 && want >= N_DANCE && ! dancing && W_ <= 0 && nextIdle > 1.2f) nextIdle = 1.2f;
        if (actI < 0) { if (! dancing && W_ <= 0 && (nextIdle -= dt) < 0) { if (want >= N_DANCE) idleAct (want); else { int pool[N_IDLE], n = 0; for (int i = 0; i < N_IDLE; ++i) { bool used = false; for (int q : seen_) used |= q == N_DANCE + i; if (! used) pool[n++] = N_DANCE + i; } idleAct (pool[(int) rnd (0, (float) n)]); } } lay = { 1, 1, 0, 0 }; return idleBase(); }
        const Move& mv = MOVES[actI]; actT += dt; const float t = std::min (actT, mv.dur); Pose p; for (int k = 0; k < NUM; ++k) p.v[k] = curve (mv, std::max (0.f, t - delayOf (k) * .6f), k); if (mv.fx) special (mv, p, t);
        int i = 0; while (i < mv.nk - 1 && (mv.k[i].t + mv.k[i + 1].t) * .5f < t) ++i; lay = { mv.k[i].hL, mv.k[i].hR, mv.k[i].zL, mv.k[i].zR };
        if (actFlip) { for (int q = 0; q < LIMB; ++q) std::swap (p.v[L (q)], p.v[R (q)]); for (int q : { (int) x, (int) r, (int) tw, (int) hr, (int) hx, (int) gx, (int) ht, (int) pt }) p.v[q] = -p.v[q]; lay = { lay.hR, lay.hL, lay.zR, lay.zL }; }
        if (t > mv.stink0 && t < mv.stink1 && rnd (0, 1) < dt * 9) stinkHand = actFlip ? 0 : 1;
        if (actT >= mv.dur || W_ >= 1) { actI = -1; nextIdle = rnd (5, 10); if (! dancing) nowMove = -1; } return p;
    }
    void think (float dt, const Hit* hit)
    {
        if (hit) hear (*hit); kick *= std::exp (-dt / .14f); kickS += (kick - kickS) * (1 - std::exp (-dt / .035f)); if (kick < 1e-4f) kick = 0; if (kickS < 1e-4f) kickS = 0; roar = std::max (0.f, roar - dt); for (auto& q : handT) q = std::min (1.f, q + dt / SWAP);
        if (const int q = wanted.load(); q != lastWanted) { lastWanted = q; if (q >= 0 && q < N_DANCE) { if (dancing) pend = MOVES + q; } else if (q >= N_DANCE && ! dancing && W_ <= 0) idleAct (q); }
        if (dancing && silent > .3f && tv - lastHeard > std::max (1.5f, T * 2.6f)) { dancing = false; offIL = turns (L (e)); offIR = turns (R (e)); pend = nullptr; nowMove = -1; }
        breath += dt / 5.4f; const float bq = breath - std::floor (breath), b = bq < .42f ? smooth (bq / .42f) : bq < .5f ? 1.f : 1 - smooth ((bq - .5f) / .5f);
        if (bq > .5f && ! exhaled) { exhaled = true; for (int i = 0; i < 7; ++i) puffs.push_back ({ i % 2 ? 1.f : -1.f, (float) -i * .07f, rnd (1.3f, 2), rnd (8, 26), rnd (14, 32), rnd (.25f, .5f) }); } if (bq < .4f) exhaled = false;
        Layers lay, rl; Pose tg = rest (dt, rl); lay = rl; { const float g = b * (1 - W_ * .6f), t = tv; float* v = tg.v; v[ch] += .042f * g; v[sq] += .016f * g; v[L (ly)] -= 8 * g; v[R (ly)] -= 8 * g; v[L (a)] += 2.2f * g; v[R (a)] += 2.2f * g; v[hy] -= 1.5f * g; v[nod] += .10f - .16f * g; v[r] += std::sin (t * .42f) * .8f; v[hr] += std::sin (t * .31f + 1) * 1.6f; v[ht] += std::sin (t * .23f) * .35f; v[x] += std::sin (t * .42f) * 4; v[pt] += std::sin (t * .42f) * .8f; }
        W_ = clamp (W_ + (dancing ? dt / (T * 1.4f) : -dt / 1.5f), 0, 1);
        if (B.m)
        {
            // the clock leans gently toward the drums, it never jumps
            const float rate = 1 + clamp (err * (lock < 4 ? 3.f : 1.5f), -.3f, .4f), adv = dt / T * rate; phi += adv; err -= adv - dt / T; const float ph = phi + LEAD / T; const int bt = (int) std::floor (ph);
            if (bt != beat) { beat = bt; ticks.push_back (tv + LEAD); if (dancing) { --left; if (pend && pend != B.m) start (pend); else if (left <= 0 && lock > 3) { const auto* nx = choose(); if (nx != B.m) start (nx); else left = 8; } } }
            mixT = std::min (1.f, mixT + dt / std::max (1.3f, T * 2.4f)); const float um = smooth (mixT); Pose p = act (B, ph); if (A.m && um < 1) p = mix (act (A, ph), p, um); else A = {};
            // the groove underneath everything: weight rolls side to side, knees give on the beat, shoulders answer the hips
            float* v = p.v; const float g = B.m->gr, s = std::sin (PI * ph), s2 = std::sin (PI * (ph - .16f)), cs = std::cos (2 * PI * ph);
            v[x] += 9 * g * s; v[pt] += 3.4f * g * s; v[y] += 6 * g * cs; v[r] -= 1.6f * g * s2; v[tw] += .22f * g * s2; v[L (ly)] += 6 * g * s2; v[R (ly)] -= 6 * g * s2; v[ht] += .3f * g * s2; v[nod] += .10f * g * std::cos (2 * PI * (ph - .12f));
            const float am = clamp (.62f + T * .68f, .86f, 1.04f); for (int k : { (int) x, (int) y, (int) r, (int) nod, (int) hr, (int) hx, (int) tw, (int) gx }) v[k] *= am; v[y] += kickS * 7; v[ch] += kickS * .018f;
            tg.v[L (e)] += dancing ? B.offL : offIL; tg.v[R (e)] += dancing ? B.offR : offIR; tg = mix (tg, p, smooth (W_));
            const float N = B.m->n, f = (ph - (float) B.p0) / (float) B.b, q = f - std::floor (f / N) * N; const Key* bk = B.m->k; float bd = 9; for (int i = 0; i < B.m->nk; ++i) { float d = std::abs (q - B.m->k[i].t); d = std::min (d, N - d); if (d < bd) { bd = d; bk = B.m->k + i; } } if (dancing) { lay.hL = bk->hL; lay.hR = bk->hR; }
            const int fi = (int) std::floor (f); if (fi != B.k) { B.k = fi; const int nd = (int) std::strlen (B.m->drops); if (nd) { const int d = B.m->drops[((fi % nd) + nd) % nd] - '0'; if (d && W_ > .55f) { dropW = d; dropT = LEAD; } } }
            if (W_ <= 0 && ! dancing) { B = A = {}; out.v[L (e)] -= offIL; out.v[R (e)] -= offIR; }
        }
        if (dropW && (dropT -= dt) <= 0) { land (dropW, .8f, dropW == 3 ? 1.15f : .9f); dropW = 0; }
        if (roar > 0) tg.v[m] = std::max (tg.v[m], std::min (1.f, std::sin (std::min (1.f, roar) * PI) * 1.2f));
        const int n = (int) std::ceil (dt / .005f); const float d = dt / (float) n; for (int k = 0; k < NUM; ++k) { float wn, zt; springOf (k, wn, zt); float q = out.v[k], v = vel[k]; for (int i = 0; i < n; ++i) { v += (wn * wn * (tg.v[k] - q) - 2 * zt * wn * v) * d; q += v * d; } out.v[k] = q; vel[k] = v; }
        for (int s = 0; s < 2; ++s) { const int k = s ? R (0) : L (0); out.v[k + w] = clamp (-vel[k + e] * .035f - vel[k + a] * .02f, -24, 24) + (dancing ? 0.f : std::sin (tv * .9f + (s ? 2.f : 0.f)) * 5 * (1 - W_)); }   // wrists trail the swing
        const int wh[2] { lay.hL, lay.hR }; for (int s = 0; s < 2; ++s) if (handNow[s] != wh[s] && handT[s] >= 1) { handOld[s] = handNow[s]; handNow[s] = wh[s]; handT[s] = 0; } zNow[0] = dancing ? 0 : rl.zL; zNow[1] = dancing ? 0 : rl.zR;
    }

    // ======================== 3. swamp effects
    struct Ring { float x, t, s, y = 704; }; struct Drop { float x, y, vx, vy, t, s; }; struct Puff { float side, t, l, vx, vy, s; }; struct Stink { float x, y, t, p; }; struct Ember { float x, y, v, p, s; };
    std::vector<Ring> rings, splashes; std::vector<Drop> drops; std::vector<Puff> puffs; std::vector<Stink> stinks; Ember embers[26] {}; int ringBeat = 0; P2 feet[2], handAt[2], headAt, headWas; bool haveFeet = false, haveHead = false; float hair[2] {}, hairV[2] {};
    void land (int which, float v, float big) { if (! haveFeet) return; for (int s = 0; s < 2; ++s) if (which & (1 << s)) { const P2 f = feet[s]; splashes.push_back ({ f.x, 0, (.75f + v * .5f) * big, std::min (f.y, 712.f) }); rings.push_back ({ f.x, 0, 1.1f * big }); for (int i = 0; i < 9; ++i) drops.push_back ({ f.x + rnd (-40, 40), 698, rnd (-210, 210), -rnd (160, 430) * v, 0, rnd (.4f, .95f) }); } }

    // ======================== 4. the rig: cut-outs on small meshes, bent by two to four bones
    struct Vert { float x, y, u, v, w; P2 o; }; struct Mesh { std::vector<Vert> v; std::vector<uint16_t> t; }; Mesh mesh[PARTN]; float handTurn[PARTN] {};
    static float segd (P2 p, P2 q, P2 b) { const P2 d = sub (b, q); const float f = clamp (((p.x - q.x) * d.x + (p.y - q.y) * d.y) / (d.x * d.x + d.y * d.y), 0, 1); return len ({ p.x - q.x - d.x * f, p.y - q.y - d.y * f }); }
    void buildMeshes()
    {
        for (int i = 0; i < PARTN; ++i)
        {
            const auto& p = PARTS[i]; auto& ms = mesh[i]; ms = {}; const float st = i == UPPER || i == SHIN || i == SHIN_S ? 13.f : i == TORSO || i == HEAD || i == JAW ? 18.f : 999.f; const int nx = std::max (1, (int) std::lround (p.w / st)), ny = std::max (1, (int) std::lround (p.h / st));
            for (int j = 0; j <= ny; ++j) for (int q = 0; q <= nx; ++q) { const float fx = (float) q / (float) nx, fy = (float) j / (float) ny; ms.v.push_back ({ p.x + p.w * fx, p.y + p.h * fy, p.u + p.w * fx, p.v + p.h * fy, 0, {} }); if (q && j) { const int k = j * (nx + 1) + q; for (int t : { k, k - 1, k - nx - 1, k - 1, k - nx - 2, k - nx - 1 }) ms.t.push_back ((uint16_t) t); } }
        }
        const P2 s = pt2 (PARTS[UPPER].s), en = pt2 (PARTS[UPPER].e); for (auto& q : mesh[UPPER].v) { const float cc = 1 / std::pow (segd ({ q.x, q.y }, { s.x + 54, s.y - 60 }, { s.x + 54, s.y + 60 }) + 9, 4.f), uu = 1 / std::pow (segd ({ q.x, q.y }, s, en) + 7, 4.f); q.w = cc / (cc + uu); }
        for (int i : { (int) SHIN, (int) SHIN_S }) for (auto& q : mesh[i].v) q.w = clamp ((q.y - 628) / 46, 0, 1);
        for (int i : { (int) FIST, (int) OPEN, (int) HORN, (int) POINT, (int) FLAT }) { const auto& p = PARTS[i]; const float q = ang (pt2 (p.s), pt2 (p.e)) - ang (pt2 (p.f), pt2 (p.s)); handTurn[i] = q - 360 * std::floor (q / 360 + .5f); }
    }
    static int handPart (int q) { constexpr int t[] { FIST, OPEN, HORN, POINT, FLAT }; return t[q]; }
    struct Bone { P2 a0, a1, u, v; float s, perp; P2 operator() (float px, float py) const { const float X = px - a0.x, Y = py - a0.y, al = (X * u.x + Y * u.y) * s, ac = (-X * u.y + Y * u.x) * perp; return { a1.x + v.x * al - v.y * ac, a1.y + v.y * al + v.x * ac }; } };
    static Bone bone (P2 a0, P2 b0, P2 a1, P2 b1, float perp) { const P2 d0 = sub (b0, a0), d1 = sub (b1, a1); const float l0 = len (d0), l1 = std::max (len (d1), 1.f); return { a0, a1, { d0.x / l0, d0.y / l0 }, { d1.x / l1, d1.y / l1 }, l1 / l0, perp }; }
    P2 world (P2 p) const { const float* v = out.v; return { CX + v[gx] + (p.x - CX) * v[z] * v[spin], 655 + v[gy] + (p.y - 655) * v[z] }; }
    P2 spine (float px, float py) const
    {
        const float* v = out.v; const float hh0 = PEL - py, uu = clamp (hh0 / 245, -.3f, 1.15f), lo = clamp (1 - hh0 / 120, 0, 1), an = v[r] * uu * RAD + v[pt] * lo * RAD, cv = v[r] * uu * RAD * .55f, hh = hh0 * (hh0 > 0 ? v[sq] : 1.f), g = std::exp (-std::pow ((py - 285) / 75, 2.f));
        const float dx = (px - CX) * (1 + v[ch] * g + (1 - v[sq]) * .25f) + v[tw] * 16 * std::max (0.f, uu) + v[tw] * 11 * std::max (0.f, std::cos ((px - CX) / 105)) * clamp (uu, 0, 1), cy = -hh - v[ch] * 60 * std::max (0.f, uu);
        return { CX + v[x] - cy * std::sin (cv) + dx * std::cos (an), PEL + v[y] + cy * std::cos (cv) + dx * std::sin (an) };
    }
    template <class F> void place (int i, F f) { for (auto& q : mesh[i].v) q.o = f (q); }

    // Arm: three solid pieces overlapping at round joints, so any angle is safe and nothing ever fades or thins.
    void arm (int side)
    {
        const bool right = side == 1; const float* v = out.v + (right ? R (0) : L (0)); const float twv = out.v[tw], sc = v[c] * (1 + (right ? -1.f : 1.f) * twv * .06f), aa = v[a], ee = v[e], ll = v[l], hh = v[h], raise = clamp ((aa - 40) / 80, 0, 1);
        const auto &U = PARTS[UPPER], &FA = PARTS[FORE]; static const float LU = len (sub (pt2 (PARTS[UPPER].e), pt2 (PARTS[UPPER].s))), LF = len (sub (pt2 (PARTS[FORE].e), pt2 (PARTS[FORE].s)));
        const P2 S { 530 + raise * 14, 216 - raise * 16 + v[ly] - out.v[ch] * 50 }, d1 = dirv (aa), d2 = dirv (ee); const float lu = LU * sc * (.25f + .75f * ll), lf = LF * sc * ll, wd = sc * (1 + (hh - 1) * .45f); const P2 E { S.x + d1.x * lu, S.y + d1.y * lu }, V { E.x + d2.x * lf, E.y + d2.y * lf };
        const float ar = out.v[r] * RAD, ca = std::cos (ar), sa = std::sin (ar); const P2 so = spine (right ? 2 * CX - S.x : S.x, S.y); auto post = [&] (P2 p) { float X = p.x - S.x; const float Y = p.y - S.y; if (right) X = -X; return world ({ so.x + X * ca - Y * sa, so.y + X * sa + Y * ca }); };
        const float da = std::sin (clamp (aa - 26.8f, -90, 90) * RAD) * .5f, cc = std::cos (da), ss = std::sin (da); const P2 us = pt2 (U.s); const Bone ub = bone (us, pt2 (U.e), S, E, sc), fb = bone (pt2 (FA.s), pt2 (FA.e), E, V, wd);
        place (UPPER, [&] (const Vert& q) { const P2 g = ub (q.x, q.y); const float X = (q.x - us.x) * sc, Y = (q.y - us.y) * sc; const P2 f { S.x + X * cc - Y * ss, S.y + X * ss + Y * cc }; return post ({ g.x + (f.x - g.x) * q.w, g.y + (f.y - g.y) * q.w }); });
        for (int i : { (int) FORE, (int) FORE_S }) place (i, [&] (const Vert& q) { return post (fb (q.x, q.y)); });
        const float rl = ee - aa, bd = clamp ((std::abs (rl - 360 * std::floor (rl / 360 + .5f)) - 30) / 30, 0, 1); auto fore = [&] { if (bd < 1) draw (FORE_S); if (bd > 0) draw (FORE, { 1, 1, 1, bd }); };
        auto hand = [&] (int q, float al) { const int i = handPart (q); const auto& P = PARTS[i]; const P2 d = dirv (ee + handTurn[i] + v[w]); const float Ln = len (sub (pt2 (P.e), pt2 (P.s))) * sc * hh; const Bone hb = bone (pt2 (P.s), pt2 (P.e), V, { V.x + d.x * Ln, V.y + d.y * Ln }, sc * hh); place (i, [&] (const Vert& g) { return post (hb (g.x, g.y)); }); draw (i, { 1, 1, 1, al }); const auto& o4 = mesh[i].v; handAt[side] = { (o4[0].o.x + o4[3].o.x) * .5f, (o4[0].o.y + o4[3].o.y) * .5f }; };
        auto hands = [&] { const float f = handT[side]; if (f < 1 && handOld[side] != handNow[side]) hand (handOld[side], std::min (1.f, 2 - 2 * f)), hand (handNow[side], std::min (1.f, 2 * f)); else hand (handNow[side], 1); };
        draw (UPPER); if (hh > 1.12f) { fore(); hands(); } else { hands(); fore(); }
    }
    // Leg: solid thigh and shin. K lifts the knee toward you: the thigh foreshortens and the shin hangs below it.
    float legBend = 0;
    P2 leg (int side)
    {
        const bool right = side == 1; const float* v = out.v + (right ? R (0) : L (0)); const float sx = right ? -1.f : 1.f, q = clamp (v[K], 0, 1.1f), lu = v[u], rot = v[kr] * RAD * q, cr = std::cos (rot), sr = std::sin (rot); const auto &Tp = PARTS[THIGH], &N = PARTS[SHIN]; const P2 ne = pt2 (N.e);
        const P2 hip { 597 + sx * out.v[x], 430 + out.v[y] + sx * out.v[r] * .35f - sx * out.v[pt] * 1.3f }, A0 { ne.x - v[o], ne.y - lu }, dv = sub (A0, hip); const float dd = len (dv), LL = 236, bend = dd < LL ? std::sqrt (std::max (0.f, LL * LL - dd * dd)) * .42f : 0.f; const P2 n { dv.y / dd, -dv.x / dd }; const float sg = n.x > 0 ? -1.f : 1.f;
        P2 Kp { hip.x + dv.x * .48f + n.x * sg * (bend + 13), hip.y + dv.y * .48f + n.y * sg * (bend + 13) }, An = A0;
        if (q > 0) { const P2 K1 { hip.x - 50 * cr + 2 * sr, hip.y - 50 * sr - 2 * cr }; const float kq = (v[kr] * .5f + v[kf]) * RAD; const P2 A1 { K1.x + 6 - std::sin (kq) * 122, K1.y + std::cos (kq) * 122 }; Kp = { Kp.x + (K1.x - Kp.x) * q, Kp.y + (K1.y - Kp.y) * q }; An = { An.x + (A1.x - An.x) * q, An.y + (A1.y - An.y) * q }; }
        const float lift = clamp ((lu - 30) / 120, 0, 1), fa = lift * (ang (hip, An) - 9) * .9f * RAD + q * 9 * RAD, fc = std::cos (fa), fs = std::sin (fa), td = len (sub (Kp, hip)), nr = 1 + q * .07f; auto pr = [&] (P2 p) { return world ({ right ? 2 * CX - p.x : p.x, p.y }); };
        const float ts = 34 / (td > 0 ? td : 1.f); const Bone tb = bone (pt2 (Tp.s), pt2 (Tp.e), hip, td < 34 ? P2 { hip.x + (Kp.x - hip.x) * ts, hip.y + (Kp.y - hip.y) * ts } : Kp, 1), sb = bone (pt2 (N.s), ne, Kp, An, nr);
        place (THIGH, [&] (const Vert& g) { return pr (tb (g.x, g.y)); });
        for (int i : { (int) SHIN, (int) SHIN_S }) place (i, [&] (const Vert& g) { const P2 b = sb (g.x, g.y); const float X = (g.x - ne.x) * nr, Y = (g.y - ne.y) * nr; const P2 f { An.x + X * fc - Y * fs, An.y + X * fs + Y * fc }; return pr ({ b.x + (f.x - b.x) * g.w, b.y + (f.y - b.y) * g.w }); });
        const float g = ang (Kp, An) - ang (hip, Kp); legBend = clamp ((std::max (std::abs (g - 360 * std::floor (g / 360 + .5f)), q * 90) - 38) / 30, 0, 1); const float X = 545 - ne.x, Y = 700 - ne.y; return pr ({ An.x + X * fc - Y * fs, An.y + X * fs + Y * fc });
    }
    P2 headXf (float px, float py) const
    {
        const float* v = out.v; const P2 b = spine (CX, 235); const float an = (v[r] * .7f + v[hr]) * RAD, ca = std::cos (an), sa = std::sin (an), n = v[nod], sy = 1 - .10f * std::max (0.f, n) - .05f * std::max (0.f, -n); float X = px - 672, Y = py - 160;
        const float k = std::max (0.f, len ({ X / 62, (Y + 5) / 74 }) - .95f), wgt = std::min (1.6f, k * k * 1.5f + k * .35f), fo = n > 0 ? 1 + n * .10f * clamp (-Y / 90, -1, 1) : 1 + n * .07f * clamp (Y / 90, -1, 1), fc = std::exp (-(X * X / 5200 + (Y + 5) * (Y + 5) / 8200));   // hair and beard lag, the face stays rigid
        X = X * fo + v[ht] * 15 * fc + hair[0] * wgt; Y = Y * sy - 75 + n * 9 * fc + hair[1] * wgt; return world ({ b.x + v[hx] + X * ca - Y * sa, b.y + v[hy] + n * (n > 0 ? 46.f : 20.f) + X * sa + Y * ca });
    }
    void figure()
    {
        for (int s = 0; s < 2; ++s) { const P2 q = feet[s] = leg (s); const float up = clamp ((705 - q.y) / 160, 0, 1); quad (GLOW, q.x, 706 + std::max (0.f, q.y - 705), 3.1f * (1 - up * .4f), .62f, 0, { 0, 0, 0, .62f * (1 - up * .75f) }); } haveFeet = true;
        auto arms = [&] (int zz) { for (int s = 0; s < 2; ++s) if (zNow[s] == zz) arm (s); }; arms (-1);
        for (int s = 0; s < 2; ++s) { leg (s); draw (THIGH); } place (TORSO, [&] (const Vert& q) { return world (spine (q.x, q.y)); }); draw (TORSO);
        for (int s = 0; s < 2; ++s) { leg (s); if (legBend < 1) draw (SHIN_S); if (legBend > 0) draw (SHIN, { 1, 1, 1, legBend }); } arms (0);
        place (HEAD, [&] (const Vert& q) { return headXf (q.x, q.y); }); draw (HEAD); const float mo = out.v[m];
        if (mo > .03f) { place (MOUTH, [&] (const Vert& q) { return headXf (q.x, 199 + (q.y - 199) * (.12f + mo * .88f)); }); draw (MOUTH); place (JAW, [&] (const Vert& q) { return headXf (q.x, q.y + 27 * mo); }); draw (JAW); }
        const float gl = std::min (1.25f, (dancing ? .55f + kickS * .75f : .38f + .12f * std::sin (tv * 1.2f) + .05f * std::sin (tv * 7.3f)) * out.v[z]);
        for (float ex : { 650.f, 694.f }) { const P2 q = headXf (ex, 147); quad (GLOW, q.x, q.y, .55f + .45f * gl, .36f + .3f * gl, 0, { .22f, .85f, .68f, -.75f * gl }); quad (GLOW, q.x, q.y, .42f, .16f, 0, { .8f, 1, .95f, -.8f * gl }); }
        arms (1); headAt = headXf (672, 176);
    }

    // ======================== 5. drawing
    std::vector<u32> still; int stillW = 0; float stillEn = -1, stillZ = 0, stillY = 0;
    std::shared_ptr<const Art> art; int aw = 0, ah = 0, outW = 1120, outH = 630, stride = 0; u32* D = nullptr; float S_ = 1, camY = 0, camZ = 1;
    static constexpr float SIZE = .93f, FLOOR = 655; bool stage = true;                                // he and his splashes stand a little further back, clear of the controls
    P2 screen (P2 p) const { if (stage) p = { 672 + (p.x - 672) * SIZE, FLOOR + (p.y - 705) * SIZE }; return { ((p.x - 672) * camZ + 672) * S_, ((p.y - 378 - camY) * camZ + 378) * S_ }; }
    static inline __m128i fetch (const u32* s, int st, int fu, int fv)                                  // bilinear, four 16-bit channels
    {
        const __m128i zero = _mm_setzero_si128(), r0 = _mm_unpacklo_epi8 (_mm_loadl_epi64 ((const __m128i*) s), zero), r1 = _mm_unpacklo_epi8 (_mm_loadl_epi64 ((const __m128i*) (s + st)), zero);
        __m128i q = _mm_srli_epi16 (_mm_add_epi16 (_mm_mullo_epi16 (r0, _mm_set1_epi16 ((short) (256 - fv))), _mm_mullo_epi16 (r1, _mm_set1_epi16 ((short) fv))), 8); q = _mm_mullo_epi16 (q, _mm_unpacklo_epi64 (_mm_set1_epi16 ((short) (256 - fu)), _mm_set1_epi16 ((short) fu))); return _mm_srli_epi16 (_mm_add_epi16 (q, _mm_unpackhi_epi64 (q, q)), 8);
    }
    void background (float en)
    {
        const __m128i gain = _mm_set1_epi16 ((short) (128.f * (.88f + .20f * en) / .88f)), full = _mm_set1_epi32 ((int) 0xff000000u), zero = _mm_setzero_si128(); const float inv = 1 / (S_ * camZ), t = tv; const int cells = outW / 8; static thread_local std::vector<float> wob; wob.resize ((size_t) cells + 1);
        auto ss = [] (float e0, float e1, float v) { const float q = clamp ((v - e0) / (e1 - e0), 0, 1); return q * q * (3 - 2 * q); };
        for (int i = 0; i <= cells; ++i) { const float px = ((float) (i * 8) + .5f - 672 * S_) * inv + 672; wob[(size_t) i] = std::sin (px / W * 46 + t * 2.2f) * (.0008f + en * .0022f) * H; }
        const bool same = ! still.empty() && stillW == outW && en == stillEn && camZ == stillZ && camY == stillY; const int calmRows = (int) (((.44f * H - 378 - camY) / inv) + 378 * S_);      // sky and trees do not move while he rests: keep them
        if (! same) { still.clear(); if (en == 0) { still.resize ((size_t) (outW * std::max (1, calmRows))); stillW = outW; stillEn = en; stillZ = camZ; stillY = camY; } }
        for (int j = 0; j < outH; ++j)
        {
            if (same && j < calmRows) { std::memcpy (D + (size_t) j * (size_t) stride, still.data() + (size_t) j * (size_t) outW, (size_t) outW * 4); continue; }
            const float py = ((float) j + .5f - 378 * S_) * inv + 378 + camY, v = py / H, wt = ss (.74f, .95f, v), mist = ss (.45f, .62f, v) * (1 - ss (.70f, .80f, v)); float sh = 0; if (wt > 0) sh += std::sin (v * 210 - t * 3) * (.0009f + en * .0035f) * wt * W; if (mist > 0) sh += std::sin (v * 17 + t * .35f) * .0022f * mist * W;
            const float u0 = (.5f - 672 * S_) * inv + 672 + sh - .5f; const int dx = (int) (inv * 65536); int fx = (int) (u0 * 65536); u32* d = D + (size_t) j * (size_t) stride; const int top = (W - 2) << 16, bot = (H - 2) << 16;
            for (int i = 0; i < cells; ++i, d += 8)
            {
                int fy = (int) ((py - .5f + wob[(size_t) i] * wt) * 65536); const int ey = (int) ((py - .5f + wob[(size_t) i + 1] * wt) * 65536), dy = (ey - fy) / 8;
                for (int k = 0; k < 8; k += 2)
                {
                    auto one = [&] { const int cx = std::max (0, std::min (fx, top)), cy = std::max (0, std::min (fy, bot)); fx += dx; fy += dy; return fetch (art->bg.data() + (size_t) (cy >> 16) * W + (cx >> 16), W, (cx >> 8) & 255, (cy >> 8) & 255); };
                    const __m128i p0 = one(), p1 = one(), q = _mm_srli_epi16 (_mm_mullo_epi16 (_mm_unpacklo_epi64 (p0, p1), gain), 7); _mm_storel_epi64 ((__m128i*) (d + k), _mm_or_si128 (_mm_packus_epi16 (q, zero), full));
                }
            }
            if (! same && ! still.empty() && j < calmRows) std::memcpy (still.data() + (size_t) j * (size_t) outW, D + (size_t) j * (size_t) stride, (size_t) outW * 4);
        }
    }
    struct SV { float x, y, u, v; };
    void triangle (SV p, SV q, SV g, __m128i mod, bool plain, bool light)
    {
        if (q.y < p.y) std::swap (p, q); if (g.y < p.y) std::swap (p, g); if (g.y < q.y) std::swap (q, g); const float det = (q.x - p.x) * (g.y - p.y) - (g.x - p.x) * (q.y - p.y); if (std::abs (det) < 1e-4f) return; const float id = 1 / det;
        const float ux = ((q.u - p.u) * (g.y - p.y) - (g.u - p.u) * (q.y - p.y)) * id, vx = ((q.v - p.v) * (g.y - p.y) - (g.v - p.v) * (q.y - p.y)) * id, uy = ((g.u - p.u) * (q.x - p.x) - (q.u - p.u) * (g.x - p.x)) * id, vy = ((g.v - p.v) * (q.x - p.x) - (q.v - p.v) * (g.x - p.x)) * id;
        const int y0 = std::max (0, (int) std::ceil (p.y - .5f)), y1 = std::min (outH, (int) std::ceil (g.y - .5f)), du = (int) (ux * 65536), dv = (int) (vx * 65536), mu = (aw - 2) << 16, mv = (ah - 2) << 16; const __m128i zero = _mm_setzero_si128();
        for (int yy = y0; yy < y1; ++yy)
        {
            const float yc = (float) yy + .5f; float xa = p.x + (g.x - p.x) * (yc - p.y) / (g.y - p.y), xb = yc < q.y ? p.x + (q.x - p.x) * (yc - p.y) / (q.y - p.y) : q.x + (g.x - q.x) * (yc - q.y) / (g.y - q.y); if (xa > xb) std::swap (xa, xb);
            const int x0 = std::max (0, (int) std::ceil (xa - .5f)), x1 = std::min (outW, (int) std::ceil (xb - .5f)); if (x0 >= x1) continue; const float ox = (float) x0 + .5f - p.x, oy = yc - p.y; int fu = (int) ((p.u + ux * ox + uy * oy - .5f) * 65536), fv = (int) ((p.v + vx * ox + vy * oy - .5f) * 65536); u32* d = D + (size_t) yy * (size_t) stride + x0;
            for (int i = x0; i < x1; ++i, ++d, fu += du, fv += dv)
            {
                const int cu = std::max (0, std::min (fu, mu)), cv = std::max (0, std::min (fv, mv)); const u32* s = art->atlas.data() + (size_t) (cv >> 16) * (size_t) aw + (cu >> 16); if (((s[0] | s[1] | s[aw] | s[aw + 1]) >> 24) == 0) continue;
                __m128i c4 = fetch (s, aw, (cu >> 8) & 255, (cv >> 8) & 255); if (! plain) c4 = _mm_srli_epi16 (_mm_mullo_epi16 (c4, mod), 8);
                const __m128i bk = _mm_unpacklo_epi8 (_mm_cvtsi32_si128 ((int) *d), zero); if (light) { *d = (u32) _mm_cvtsi128_si32 (_mm_packus_epi16 (_mm_add_epi16 (bk, c4), zero)) | 0xff000000u; continue; }
                const int al = _mm_extract_epi16 (c4, 3); if (al >= 254) { *d = (u32) _mm_cvtsi128_si32 (_mm_packus_epi16 (c4, zero)) | 0xff000000u; continue; } const __m128i iv = _mm_set1_epi16 ((short) (256 - al - (al >> 7)));
                *d = (u32) _mm_cvtsi128_si32 (_mm_packus_epi16 (_mm_add_epi16 (_mm_srli_epi16 (_mm_mullo_epi16 (bk, iv), 8), c4), zero)) | 0xff000000u;
            }
        }
    }
    static __m128i modOf (Mod q) { const float al = std::abs (q.a); auto f = [] (float v) { return (short) (int) (clamp (v, 0, 1) * 256.f + .5f); }; return _mm_setr_epi16 (f (q.b * al), f (q.g * al), f (q.r * al), f (al), 0, 0, 0, 0); }
    void hand (const SV& q, const Mod& c) { const float al = std::abs (c.a); sink->push_back ({ q.x, q.y, q.u / (float) aw, q.v / (float) ah, clamp (c.r, 0, 1) * al, clamp (c.g, 0, 1) * al, clamp (c.b, 0, 1) * al, c.a < 0 ? 0.f : al }); }
    void draw (int i, Mod q = { 1, 1, 1, 1 })
    {
        const __m128i mod = modOf (q); const bool plain = q.r == 1 && q.g == 1 && q.b == 1 && q.a == 1; const auto& ms = mesh[i]; static thread_local std::vector<SV> sv; sv.resize (ms.v.size()); for (size_t k = 0; k < sv.size(); ++k) { const P2 p = screen (ms.v[k].o); sv[k] = { p.x, p.y, ms.v[k].u, ms.v[k].v }; }
        if (sink) { for (auto t : ms.t) hand (sv[t], q); return; }
        for (size_t k = 0; k + 2 < ms.t.size(); k += 3) triangle (sv[ms.t[k]], sv[ms.t[k + 1]], sv[ms.t[k + 2]], mod, plain, false);
    }
    void quad (int i, float px, float py, float sx, float sy, float rot, Mod q)
    {
        if (std::abs (q.a) < .004f) return; const auto& p = PARTS[i]; const float cs = std::cos (rot), sn = std::sin (rot); SV v[4]; for (int k = 0; k < 4; ++k) { const float fx = k == 1 || k == 2 ? 1.f : 0.f, fy = k > 1 ? 1.f : 0.f, aa = (p.x + p.w * fx - p.s[0]) * sx, bb = (p.y + p.h * fy - p.s[1]) * sy; const P2 g = screen ({ px + aa * cs - bb * sn, py + aa * sn + bb * cs }); v[k] = { g.x, g.y, p.u + p.w * fx, p.v + p.h * fy }; }
        if (sink) { for (int t : { 0, 1, 2, 0, 2, 3 }) hand (v[t], q); return; }
        const __m128i mod = modOf (q); triangle (v[0], v[1], v[2], mod, false, q.a < 0); triangle (v[0], v[2], v[3], mod, false, q.a < 0);
    }
};
