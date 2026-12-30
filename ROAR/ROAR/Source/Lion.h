// The living lion. Plain C++ (no JUCE) so it can be tested on its own.
// Pixels are 0xAARRGGBB, not premultiplied, in the painting's own 1344 x 756 space.
#pragma once
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <cstring>
#if defined(__SSE2__) || defined(_M_X64)
 #include <emmintrin.h>
 #define LION_SSE 1
#endif

struct Lion
{
    using u32 = uint32_t;
    struct Img { int w = 0, h = 0; std::vector<u32> px; };

    static constexpr int W = 1344, H = 756, BX = 500, BY = 320, EX = 520, EY = 236, STEP = 8;
    static constexpr int GW = W / STEP + 2, GH = H / STEP + 2;

    // Everything is driven by gain reduction. mouth follows each peak of the voice, glow and wind follow a little slower,
    // mean (brow, stare) follows the whole phrase.
    struct Pose { float mouth = 0, mean = 0, wind = 0, glow = 0; };

    void setArt (Img base, const Img& rim, Img maneSmall, Img jawI, Img mouthI, Img fangsI, Img muzzleI, Img eyesI)
    {
        clean = std::move (base); jaw = std::move (jawI); mouth = std::move (mouthI); fangs = std::move (fangsI);
        muzzle = std::move (muzzleI); eyes = std::move (eyesI);
        for (int i = 0; i < W * H; ++i) clean.px[(size_t) i] = (clean.px[(size_t) i] & 0xffffffu) | ((rim.px[(size_t) i] & 0xffu) << 24);
        canvas = clean.px;
        mane.assign ((size_t) (GW * GH), 0.f);
        for (int y = 0; y < GH; ++y) for (int x = 0; x < GW; ++x)
        {
            int sx = std::min (x, maneSmall.w - 1), sy = std::min (y, maneSmall.h - 1);
            mane[(size_t) (y * GW + x)] = float (maneSmall.px[(size_t) (sy * maneSmall.w + sx)] & 0xffu) / 255.f;
        }
        buildStatics();
        lastRoar = lastGlow = -10.f;
        uint32_t s = 77;
        for (auto& e : embers) { e.x = rnd (s) * W; e.y = rnd (s) * H; e.v = .4f + rnd (s); e.ph = rnd (s) * 6.28f; e.size = .7f + 1.5f * rnd (s) * rnd (s); }
    }

    bool ready() const { return ! canvas.empty(); }

    void advance (float dt, const Pose& p)
    {
        dt = std::min (dt, .1f);
        phase += dt * (1.5f + 5.2f * p.wind);
        gustT += dt * (.5f + 1.7f * p.wind);
        shake += dt * 71.f;
        for (auto& e : embers)
        {
            e.x += dt * e.v * (6.f + 520.f * p.wind * p.wind + 90.f * p.wind);
            e.y -= dt * e.v * (10.f + 60.f * p.wind) + dt * 22.f * std::sin (e.ph + gustT * 2.3f) * p.wind;
            if (e.x > W + 8) { e.x = -8; } if (e.y < -8) e.y = H + 8;
        }
    }

    // stride in pixels
    void render (u32* dst, int stride, const Pose& p)
    {
        updateCanvas (p.mouth, p.glow);
        updateGrid (p);
        const float gl = clamp01 (p.glow);
        const int amb = (int) (256.f * (.86f + .14f * std::min (1.f, gl * 2.f + p.mean * .5f)));
        const int rimG = (int) (gl * 215.f);
        for (int gy = 0; gy < (H + STEP - 1) / STEP; ++gy)
            for (int y = gy * STEP; y < std::min (H, (gy + 1) * STEP); ++y)
            {
                const int fy = y - gy * STEP;
                u32* d = dst + (size_t) y * (size_t) stride;
                for (int gx = 0; gx < W / STEP; ++gx)
                {
                    const Node *a = &grid[(size_t) (gy * GW + gx)], *b = a + GW;
                    auto mix = [fy] (int u, int v) { return u + (v - u) * fy / STEP; };
                    int sx = mix (a[0].x, b[0].x), ex = mix (a[1].x, b[1].x), sy = mix (a[0].y, b[0].y), ey = mix (a[1].y, b[1].y);
                    int sl = mix (a[0].l, b[0].l), el = mix (a[1].l, b[1].l);
                    const int ix = (ex - sx) / STEP, iy = (ey - sy) / STEP, il = (el - sl) / STEP;
                    const int lx = sx + ix * STEP, ly = sy + iy * STEP, top = ((W - 2) << 16), bot = ((H - 2) << 16);
                    u32* o = d + gx * STEP;
                   #if LION_SSE
                    if (std::min (sx, lx) > 0 && std::min (sy, ly) > 0 && std::max (sx, lx) < top && std::max (sy, ly) < bot)
                    {
                        const __m128i zero = _mm_setzero_si128(), mint = _mm_setr_epi16 (190, 255, 118, 0, 190, 255, 118, 0), am = _mm_set1_epi16 ((short) amb), full = _mm_set1_epi32 ((int) 0xff000000u);
                        auto fetch = [&] (int fx, int fyy) {
                            const u32* c = canvas.data() + (size_t) (fyy >> 16) * W + (fx >> 16);
                            const int u = (fx >> 8) & 255, v = (fyy >> 8) & 255;
                            const __m128i r0 = _mm_unpacklo_epi8 (_mm_loadl_epi64 ((const __m128i*) c), zero), r1 = _mm_unpacklo_epi8 (_mm_loadl_epi64 ((const __m128i*) (c + W)), zero);
                            __m128i q = _mm_srli_epi16 (_mm_add_epi16 (_mm_mullo_epi16 (r0, _mm_set1_epi16 ((short) (256 - v))), _mm_mullo_epi16 (r1, _mm_set1_epi16 ((short) v))), 8);
                            q = _mm_mullo_epi16 (q, _mm_unpacklo_epi64 (_mm_set1_epi16 ((short) (256 - u)), _mm_set1_epi16 ((short) u)));
                            return _mm_srli_epi16 (_mm_add_epi16 (q, _mm_unpackhi_epi64 (q, q)), 8); };
                        for (int i = 0; i < STEP; i += 2)
                        {
                            const __m128i p0 = fetch (sx, sy), p1 = fetch (sx + ix, sy + iy);
                            const int g0 = (sl >> 6) + ((_mm_extract_epi16 (p0, 3) * rimG) >> 8), g1 = ((sl + il) >> 6) + ((_mm_extract_epi16 (p1, 3) * rimG) >> 8);
                            const __m128i px = _mm_srli_epi16 (_mm_mullo_epi16 (_mm_unpacklo_epi64 (p0, p1), am), 8);
                            const __m128i gg = _mm_slli_epi16 (_mm_unpacklo_epi64 (_mm_set1_epi16 ((short) std::min (1000, g0)), _mm_set1_epi16 ((short) std::min (1000, g1))), 6);
                            const __m128i lit = _mm_mulhi_epu16 (gg, _mm_slli_epi16 (mint, 2));
                            _mm_storel_epi64 ((__m128i*) (o + i), _mm_or_si128 (_mm_packus_epi16 (_mm_add_epi16 (px, lit), zero), full));
                            sx += ix * 2; sy += iy * 2; sl += il * 2;
                        }
                        continue;
                    }
                   #endif
                    for (int i = 0; i < STEP; ++i, sx += ix, sy += iy, sl += il) o[i] = shadePixel (sx, sy, sl >> 6, amb, rimG);
                }
            }
        if (p.wind > .01f || gl > .01f) drawEmbers (dst, stride, .25f + .75f * p.wind);
    }

private:
    struct Node { int x, y, l; };
    struct Ember { float x, y, v, ph, size; };
    Img clean, jaw, mouth, fangs, muzzle, eyes;
    std::vector<u32> canvas;
    std::vector<float> mane, rad, tx, ty, nz, nz2, brow, snout, bloom;
    std::vector<Node> grid;
    Ember embers[46] {};
    float lastRoar = -10, lastGlow = -10, phase = 0, gustT = 0, shake = 0;

    static float clamp01 (float v) { return std::max (0.f, std::min (1.f, v)); }
    static float smooth (float a, float b, float v) { float t = clamp01 ((v - a) / (b - a)); return t * t * (3 - 2 * t); }
    static float rnd (uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float (s & 0xffffff) / 16777216.f; }
    static float bump (float x, float y, float cx, float cy, float rx, float ry) { x = (x - cx) / rx; y = (y - cy) / ry; return std::exp (-(x * x + y * y)); }

    static constexpr u32 m = 0x00ff00ffu;                                        // red+blue, or alpha+green, two channels at a time
    static inline u32 lerp2 (u32 p, u32 q, u32 f) { return ((p * (256u - f) + q * f) >> 8) & m; }
    inline u32 shadePixel (int fx, int fy, int light, int amb, int rimG) const
    {
        fx = std::max (0, std::min (fx, ((W - 1) << 16) - 1)); fy = std::max (0, std::min (fy, ((H - 1) << 16) - 1));
        const u32* s = canvas.data() + (size_t) (fy >> 16) * W + (fx >> 16);
        const u32 u = (u32) (fx >> 8) & 255u, v = (u32) (fy >> 8) & 255u;
        const u32 rb = lerp2 (lerp2 (s[0] & m, s[1] & m, u), lerp2 (s[W] & m, s[W + 1] & m, u), v);
        const u32 ag = lerp2 (lerp2 ((s[0] >> 8) & m, (s[1] >> 8) & m, u), lerp2 ((s[W] >> 8) & m, (s[W + 1] >> 8) & m, u), v);
        const int g = light + (((int) (ag >> 16) * rimG) >> 8);
        const int R = std::min (255, (((int) (rb >> 16) * amb) >> 8) + ((g * 118) >> 8));
        const int G = std::min (255, (((int) (ag & 255u) * amb) >> 8) + ((g * 255) >> 8));
        const int B = std::min (255, (((int) (rb & 255u) * amb) >> 8) + ((g * 190) >> 8));
        return 0xff000000u | (u32) R << 16 | (u32) G << 8 | (u32) B;
    }

    static u32 over (u32 d, u32 s, float extra = 1.f)
    {
        const int a = (int) (float (s >> 24) * extra + .5f); if (a <= 0) return d;
        auto ch = [&] (int sh) { int x = (int) ((d >> sh) & 255), y = (int) ((s >> sh) & 255); return (u32) (x + (y - x) * a / 255) << sh; };
        const u32 rim = (u32) ((int) (d >> 24) * (255 - a) / 255) << 24;           // new skin does not inherit the old rim light
        return rim | ch (16) | ch (8) | ch (0);
    }
    static u32 columnSample (const Img& im, int x, float y)                       // vertical-only resample
    {
        if (y < 0 || y >= (float) (im.h - 1)) return 0;
        const int i = (int) y, f = (int) ((y - (float) i) * 256.f);
        const u32 p = im.px[(size_t) (i * im.w + x)], q = im.px[(size_t) ((i + 1) * im.w + x)];
        const int pa = (int) (p >> 24), qa = (int) (q >> 24);
        if (pa == 0 && qa == 0) return 0;
        const int wp = pa * (256 - f), wq = qa * f, w = std::max (1, wp + wq);
        auto ch = [&] (int sh) { return (u32) (((int) ((p >> sh) & 255) * (wp >> 4) + (int) ((q >> sh) & 255) * (wq >> 4)) / std::max (1, w >> 4)) << sh; };
        return (u32) (w >> 8) << 24 | (std::min (ch (16), 0xff0000u) & 0xff0000u) | (std::min (ch (8), 0xff00u) & 0xff00u) | std::min (ch (0), 0xffu);
    }

    static u32 sample (const Img& im, float x, float y)
    {
        if (x < 0 || y < 0 || x >= (float) (im.w - 1) || y >= (float) (im.h - 1)) return 0;
        const int i = (int) x, j = (int) y, u = (int) ((x - (float) i) * 256.f), v = (int) ((y - (float) j) * 256.f);
        const u32* p = im.px.data() + j * im.w + i; const u32 q[4] = { p[0], p[1], p[im.w], p[im.w + 1] };
        if (((q[0] | q[1] | q[2] | q[3]) >> 24) == 0) return 0;
        const int k[4] = { (256 - u) * (256 - v), u * (256 - v), (256 - u) * v, u * v }; int a = 0, R = 0, G = 0, B = 0;
        for (int n = 0; n < 4; ++n) { const int w = (k[n] >> 6) * (int) (q[n] >> 24) >> 4; a += w; R += w * (int) ((q[n] >> 16) & 255); G += w * (int) ((q[n] >> 8) & 255); B += w * (int) (q[n] & 255); }
        if (a <= 0) return 0;
        return (u32) std::min (255, (a + 32) >> 6) << 24 | (u32) (R / a) << 16 | (u32) (G / a) << 8 | (u32) (B / a);
    }

    void updateCanvas (float roar, float glow)
    {
        if (std::abs (roar - lastRoar) > .0015f)
        {
            lastRoar = roar;
            // The painting itself is the 82 % pose. Below it the jaw shuts, above it the jaw drops further.
            const float D = roar < .82f ? -152.f * std::pow (1.f - roar / .82f, 1.12f) : 30.f * (roar - .82f) / .18f;
            const float s = std::max (.02f, (150.f + D) / 150.f), lip = 612.f + D, shut = clamp01 (-D / 152.f), fangLift = 46.f * shut;
            // Foreshortening: an open jaw points at you, a shut one faces you. So as it shuts it gets broader and deeper, with a second,
            // darker layer of beard behind it for a heavy, square chin.
            const float deep = 1.f + .42f * shut, deep2 = 1.f + .86f * shut;
            const int bw = jaw.w, bh = jaw.h;
            auto jawAt = [&] (float gx, float gy, float w, float d)
            {
                const float xs = 668.f + (gx - 668.f) / w, side = clamp01 ((std::abs (xs - 668.f) - 58.f) / 12.f);
                float ys; const float k = D * side / 182.f, base = D * (1.f - side);                            // undo y + D * weight(y), a ramp, in closed form
                ys = (gy - base + k * 468.f) / (1.f + k);
                if (ys < 468.f) ys = gy - base; else if (ys > 650.f) ys = gy - D;
                if (ys > 634.f) ys = 634.f + (ys - 634.f) / d;
                const u32 c = sample (jaw, xs - (float) BX, ys - (float) BY);
                const float rim = std::min (gx - (float) BX, (float) (BX + jaw.w) - gx) / 18.f;            // never end on a hard edge
                return rim >= 1.f ? c : (c & 0xffffffu) | (u32) (float (c >> 24) * std::max (0.f, rim)) << 24;
            };
            for (int x = 0; x < bw; ++x)
                for (int y = 0; y < bh; ++y)
                {
                    const float gx = (float) (x + BX), gy = (float) (y + BY);
                    u32 c = clean.px[(size_t) ((y + BY) * W + x + BX)];
                    if (gy < 455.f && muzzle.px[(size_t) (y * bw + x)] >> 24 == 255u) { canvas[(size_t) ((y + BY) * W + x + BX)] = c; continue; }
                    const float down = smooth (lip - 4.f, lip + 44.f, gy);       // lips keep their width, the chin under them squares off
                    if (gy < lip + 4.f) c = over (c, columnSample (mouth, x, 462.f + (gy - 462.f) / s - (float) BY));
                    if (shut > .02f && gy > lip + 12.f)
                    {
                        u32 m = jawAt (gx, gy, 1.f + .50f * shut * down, deep2);
                        if (m >> 24) { m = (m & 0xff000000u) | (((m & 0xfefefeu) >> 1) + ((m & 0xf0f0f0u) >> 4)); c = over (c, m, std::min (1.f, shut * 1.6f) * smooth (lip + 14.f, lip + 48.f, gy)); }
                    }
                    c = over (c, jawAt (gx, gy, 1.f + shut * (.04f + .26f * down), deep));
                    c = over (c, columnSample (fangs, x, gy + fangLift - (float) BY));
                    c = over (c, muzzle.px[(size_t) (y * bw + x)]);
                    canvas[(size_t) ((y + BY) * W + x + BX)] = c;
                }
            lastGlow = -10.f;
        }
        if (std::abs (glow - lastGlow) > .004f)
        {
            lastGlow = glow;
            const float lit = smooth (0.f, .30f, glow);
            for (int y = 0; y < eyes.h; ++y) for (int x = 0; x < eyes.w; ++x)
            {
                const size_t i = (size_t) ((y + EY) * W + x + EX);
                if (y + EY >= BY) continue;
                const u32 a = eyes.px[(size_t) (y * eyes.w + x)], b = clean.px[i];
                auto ch = [&] (int sh) { float p = (float) ((a >> sh) & 255), q = (float) ((b >> sh) & 255); return (u32) (p + (q - p) * lit) << sh; };
                canvas[i] = (b & 0xff000000u) | ch (16) | ch (8) | ch (0);
            }
        }
    }

    static float noise1 (float x) { const float f = std::floor (x), t = x - f; auto h = [] (float n) { float v = std::sin (n * 127.1f + 3.7f) * 43758.547f; return (v - std::floor (v)) * 2 - 1; };
                                    return h (f) + (h (f + 1) - h (f)) * t * t * (3 - 2 * t); }

    void buildStatics()
    {
        const size_t n = (size_t) (GW * GH);
        for (auto* v : { &rad, &tx, &ty, &nz, &nz2, &brow, &snout, &bloom }) v->assign (n, 0.f);
        grid.assign (n, {});
        for (int y = 0; y < GH; ++y) for (int x = 0; x < GW; ++x)
        {
            const size_t i = (size_t) (y * GW + x);
            const float X = (float) (x * STEP), Y = (float) (y * STEP), dx = X - 667.f, dy = (Y - 320.f) * 1.1f, r = std::sqrt (dx * dx + dy * dy) + 1.f;
            const float th = std::atan2 (dy, dx);
            rad[i] = r; tx[i] = -dy / r; ty[i] = dx / r;                            // across the strand
            nz[i] = noise1 (th * 5.f + 40.f + r * .0015f) * 1.6f + noise1 (th * 11.f + 90.f) * .55f; // each lock has its own timing
            nz2[i] = noise1 (th * 10.f + 7.f);
            brow[i] = bump (X, Y, 612, 238, 52, 24) + bump (X, Y, 722, 238, 52, 24);
            snout[i] = bump (X, Y, 668, 408, 118, 66);
            auto eye = [&] (float ex, float ey) { const float d = std::sqrt ((X - ex) * (X - ex) + (Y - ey) * (Y - ey) * 1.5f);
                return 1.10f * std::exp (-d * d / (30.f * 30.f)) + .42f * std::exp (-d / 52.f) + .13f * std::exp (-d / 170.f); };
            bloom[i] = eye (567, 273) + eye (767, 271);
        }
    }

    void updateGrid (const Pose& p)
    {
        const float q = clamp01 (1.f - p.mean / .82f), e = clamp01 ((p.mean - .82f) / .18f), mq = clamp01 (1.f - p.mouth / .82f), me = clamp01 ((p.mouth - .82f) / .18f), w = clamp01 (p.wind), g = clamp01 (p.glow);
        const float zoom = 1.f - .016f * p.mean - .008f * p.mouth;
        const float tremX = e * w * 1.5f * std::sin (shake), tremY = e * w * 1.2f * std::sin (shake * 1.31f + 1.f);
        const float flick = .93f + .07f * std::sin (gustT * 9.f) * std::sin (gustT * 5.3f + 1.f);
        const float amp = 24.f * std::pow (w, .8f), lean = 29.f * w * w + 7.f * w;
        for (int y = 0; y < GH; ++y) for (int x = 0; x < GW; ++x)
        {
            const size_t i = (size_t) (y * GW + x);
            const float X = (float) (x * STEP), Y = (float) (y * STEP);
            float dx = 0, dy = 0;
            const float m = mane[i];
            if (m > .003f && w > 0.f)
            {
                const float reach = m * std::min (1.35f, (rad[i] - 150.f) / 330.f);
                const float ph = rad[i] * .0145f - phase + nz[i];
                const float wave = std::sin (ph) + .26f * std::sin (ph * 1.9f + nz2[i] * 2.f + 1.f);
                const float gust = .62f + .38f * std::sin (X * .0052f + Y * .0021f - gustT * 2.1f + nz2[i] * .7f);
                dx = reach * (amp * wave * tx[i] + lean * gust);
                dy = reach * (amp * wave * ty[i] - lean * .26f * gust);
            }
            dy += brow[i] * (-8.f * q + 5.5f * e) + snout[i] * (6.f * mq - 6.f * me);
            const float face = 1.f - m;
            dx += tremX * face; dy += tremY * face;
            const float sx = 667.f + (X - 667.f) * zoom - dx, sy = 380.f + (Y - 380.f) * zoom - dy;
            float light = bloom[i] * (.25f * g + .75f * g * g) * flick;
            if (g > .25f && Y > 90 && Y < 330)                                      // light torn off the eyes by the wind
            {
                const float t = (g - .25f) / .75f;
                auto trail = [&] (float ex, float ey, float dir) {
                    const float u = (X - ex) * dir, v = Y - (ey - u * .34f) - (6.f + u * .06f) * std::sin (u * .045f - gustT * 7.f + dir);
                    if (u < -14.f) return 0.f;
                    const float wd = 9.f + std::max (0.f, u) * .035f, up = std::max (0.f, u);
                    return std::exp (-v * v / (wd * wd)) * std::exp (-up / (30.f + 85.f * t)) * smooth (-14.f, 8.f, u); };
                light += .62f * t * flick * (trail (560, 270, -1.f) + trail (774, 268, 1.f));
            }
            grid[i] = { (int) (sx * 65536.f), (int) (sy * 65536.f), (int) (std::min (2.2f, light) * 255.f * 64.f) };
        }
    }

    void drawEmbers (u32* dst, int stride, float level)
    {
        for (const auto& e : embers)
        {
            const float tw = level * (.55f + .45f * std::sin (e.ph + gustT * 6.f * e.v));
            const int r = (int) (e.size * 2.f) + 1, cx = (int) e.x, cy = (int) e.y;
            for (int y = std::max (0, cy - r); y <= std::min (H - 1, cy + r); ++y)
                for (int x = std::max (0, cx - 2 * r); x <= std::min (W - 1, cx + 2 * r); ++x)
                {
                    const float ddx = ((float) x - e.x) * .6f, ddy = (float) y - e.y + ((float) x - e.x) * .2f;
                    const float f = tw * std::exp (-(ddx * ddx + ddy * ddy) / (e.size * e.size));
                    if (f < .02f) continue;
                    u32& d = dst[(size_t) y * (size_t) stride + (size_t) x];
                    const int R = std::min (255, (int) ((d >> 16) & 255) + (int) (f * 255)), G = std::min (255, (int) ((d >> 8) & 255) + (int) (f * 142)), B = std::min (255, (int) (d & 255) + (int) (f * 84));
                    d = 0xff000000u | (u32) R << 16 | (u32) G << 8 | (u32) B;
                }
        }
    }
};
