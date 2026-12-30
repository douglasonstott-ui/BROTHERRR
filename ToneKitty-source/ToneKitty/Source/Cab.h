#pragma once
#include "Dsp.h"
#include <complex>
#include <random>
namespace tk {
constexpr int kCabPts = 14;
inline const double* cabHz() { static const double f[kCabPts] = { 60, 100, 160, 250, 400, 700, 1200, 2000, 3000, 4200, 5500, 7000, 9000, 12500 }; return f; }
struct Speaker { const char* name; float d[kCabPts]; float ripple; };     // difference from the measured reference curve
struct CabModel { int spk; bool open; float size, res, thump, box, edge; int spkB; unsigned seed; };
struct MicModel { const char* name; float d[kCabPts]; float prox; float offAxis; };
inline const Speaker* speakers() { static const Speaker s[] = {
    { "Vintage Purrty",  { 0,0,0,0,0,0,0,0,0,0,0,0,0,0 }, 1.0f },
    { "Greentail 25",    { -1.5f,-1,.5f,1.5f,1.5f,1,2,2,-1,-2.5f,-3,-3,-3,-3 }, 1.1f },
    { "G12T-75 Lives",   { 1,1.5f,1,.3f,-.7f,-1,-.4f,-1,-.5f,1,1.5f,1,.5f,0 }, .7f },
    { "Alnico Blue Paw", { -2.5f,-2,-.5f,.5f,1,1.5f,1.5f,2,0,1,2.5f,3.5f,3,2 }, 1.2f },
    { "Fe-Fane 50",      { 1,.5f,0,.5f,1,1.5f,1,.5f,-1.5f,-2,-.5f,2,3,3 }, .7f },
    { "EV-Purr 12L",     { 2,1.5f,.5f,0,.5f,1.5f,2,1,-2,-3,-1.5f,2,4,4 }, .5f },
    // bass drivers: target responses from how these cabinet types behave (extension, voice-coil roll-off, horn), not a measured unit
    { "Ampaw Ten", { 7.5f, -1.5f, -4.6f, -3.8f, -3.4f, 0.1f, 3.6f, 1.9f, -4.5f, -7.9f, -13.2f, -9.8f, -3.5f, -2.0f }, 0.7f },
    { "Fifteen Pounder", { 9.5f, 0.0f, -4.1f, -3.3f, -2.4f, -0.4f, 1.1f, -1.6f, -11.0f, -15.9f, -20.2f, -15.8f, -9.5f, -8.0f }, 0.6f },
    { "Neo Ten + Horn", { 6.5f, -2.5f, -6.1f, -5.3f, -3.9f, 0.1f, 2.6f, 0.4f, -5.5f, -6.4f, -7.7f, 1.2f, 12.5f, 15.0f }, 0.5f },
    { "Deep Twelve + Horn", { 8.5f, -1.0f, -5.1f, -3.8f, -2.4f, 0.1f, 1.6f, -1.1f, -7.0f, -7.9f, -9.2f, -0.8f, 10.5f, 13.0f }, 0.5f },
    { "Void Twelve", { 6.5f, -2.0f, -5.6f, -5.8f, -4.4f, 0.1f, 3.6f, 1.9f, -4.0f, -5.9f, -10.2f, -5.8f, 1.5f, 2.0f }, 0.6f } }; return s; }
inline const std::array<CabModel, 25>& cabModels() { static const std::array<CabModel, 25> c = { {
    { 0,false,12, 78, 1.5f, 0.5f,.9f, 0, 11 }, { 2,false,12, 92, 0.5f, 0.0f,1, 2, 12 }, { 1,false,12, 95, 0.0f, 0.5f,1.1f, 1, 13 }, { 3,true,12,  88,-1.0f,-0.5f,.6f, 3, 14 }, { 3,true,12,  98,-2.0f, 0.0f,.8f, 3, 15 },
    { 3,true,10, 105,-1.0f, 1.0f,.8f, 3, 16 }, { 3,true,12,  92,-1.0f, 0.5f,.7f, 3, 17 }, { 0,false,12, 82, 1.0f, 1.2f,.9f, 0, 18 }, { 0,false,12, 74, 1.2f,-0.6f,.8f, 0, 19 }, { 0,false,12, 85, 0.5f, 0.8f,1, 0, 20 },
    { 0,false,12, 76, 1.6f,-0.8f,.8f, 0, 21 }, { 0,false,12, 80, 1.2f,-1.0f,.9f, 0, 22 }, { 1,false,12, 88, 0.6f, 0.6f,1, 0, 23 }, { 4,false,12, 82, 0.6f, 0.5f,.7f, 4, 24 }, { 5,true,12,  80, 0.5f, 0.0f,.5f, 5, 25 },
    { 4,true,12,  90,-0.8f,-0.6f,.6f, 4, 26 }, { 1,true,12,  92,-0.6f, 0.6f,.8f, 0, 27 }, { 2,false,12, 84, 1.0f, 0.2f,1, 2, 28 }, { 0,false,12, 84, 0.8f, 0.6f,.9f, 0, 29 }, { 6,false,10, 66, 1.0f, 0.6f,.6f, 6, 30 },
    { 7,false,15, 56, 1.0f, 0.6f,.5f, 7, 31 }, { 8,false,10, 54, 0.6f, 0.0f,.4f, 8, 32 }, { 9,false,12, 50, 1.2f, 0.4f,.4f, 9, 33 }, { 10,false,12, 58, 0.8f,-0.4f,.5f, 10, 34 }, { 7,false,15, 46, 1.6f, 0.0f,.5f, 9, 35 } } }; return c; }
inline const MicModel* micModels() { static const MicModel m[] = { // relative to the dynamic used in the reference measurement
    { "Fur-57",          { 0,0,0,0,0,0,0,0,0,0,0,0,0,0 }, 1.0f, 1.0f },
    { "Purr SM-7B",      { 3,2,1,.5f,.5f,1,1.5f,.5f,-1.5f,-2.5f,-2.5f,-1,-1,-2 }, .7f, .9f },
    { "Sendhisser 421",  { 3,2.5f,1.5f,.5f,0,-.5f,0,.5f,1,1,.5f,1.5f,3,3 }, .8f, .8f },
    { "Sendhisser 906",  { -1,-.5f,0,.5f,1,1,.5f,-.5f,.5f,1.5f,0,-1,-1,-3 }, .9f, 1.0f },
    { "Meower 121",      { 4,3.5f,2,1,1,1.5f,2,1,-2.5f,-5,-5.5f,-3.5f,-1,-1.5f }, 1.8f, .6f },
    { "Mewmann U87",     { 3,1.5f,.5f,0,.5f,1,1,0,-2,-2.5f,-1,3,6,7 }, .8f, .5f },
    { "AKitty 414",      { 3.5f,2,.5f,-.5f,0,.5f,.5f,0,-1.5f,-2,-.5f,4,7,8 }, .8f, .5f },
    { "Purrdynamic 160", { 1,1,.5f,.5f,1,1.5f,1.5f,1,-.5f,-2,-2,.5f,2,1 }, 1.2f, .7f } }; return m; }
struct MicPos { int mic = 0; float r = .35f, dist = .1f, angle = 0; int spkIndex = 0; bool align = false; };

inline double logInterp (const float* v, double f) { const double* h = cabHz(); if (f <= h[0]) return v[0]; for (int i = 1; i < kCabPts; ++i) if (f < h[i]) { const double t = std::log (f / h[i - 1]) / std::log (h[i] / h[i - 1]), s = t * t * (3 - 2 * t); return v[i - 1] + (v[i] - v[i - 1]) * s; } return v[kCabPts - 1]; }
inline void fft (std::vector<std::complex<double>>& a, bool inv) { const size_t n = a.size(); for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); } for (size_t l = 2; l <= n; l <<= 1) { const double an = 2 * kPi / (double) l * (inv ? 1 : -1); std::vector<std::complex<double>> w (l / 2); for (size_t k = 0; k < l / 2; ++k) w[k] = std::polar (1.0, an * (double) k); for (size_t i = 0; i < n; i += l) for (size_t k = 0; k < l / 2; ++k) { const auto u = a[i + k], v = a[i + k + l / 2] * w[k]; a[i + k] = u + v; a[i + k + l / 2] = u - v; } } if (inv) for (auto& x : a) x /= (double) n; }

#include "CabData.inc"
inline double curveAt (const short* v, double f) { const double t = std::log (std::min (20000.0, std::max (20.0, f)) / 20.0) / std::log (1000.0) * 255.0; const int i = std::min (254, (int) t); return 0.1 * (v[i] + (v[i + 1] - v[i]) * (t - i)); }
// What a mic hears = the measured cabinet, changed the way the measurements change as the mic moves out from the dust cap
inline double cabMagDb (int cab, const CabModel& c, const MicPos& p, double f) {
    const auto& m = micModels()[p.mic]; const auto bell = [f] (double f0, double w) { const double o = std::log2 (f / f0) / w; return std::exp (-o * o); }; const auto sh = [f] (double f0, double w) { return 1.0 / (1.0 + std::pow (f0 / f, w)); };
    double d = curveAt (cabCurve[cab][0], f); static const int meas[8] = { -1, 0, -1, 1, -1, 2, 3, -1 }; d += meas[p.mic] >= 0 ? curveAt (micMeasured[meas[p.mic]], f) : p.mic == 0 ? 0.0 : logInterp (m.d, f);
    // sideways: cap (0 cm) -> cone (5 cm) -> edge (12 cm and beyond). Brightest on the cap, darker and thicker all the way out
    const double cm = p.r * 13.0 * c.size / 12.0 * 12.0 / std::max (10.0f, c.size), inches = p.dist * 12.0, spread = 1.0 / (1.0 + inches / 14.0); const double a = curveAt (cabCurve[cab][1], f), b = curveAt (cabCurve[cab][2], f); d += spread * (cm < 5 ? a * cm / 5 : a + (b - a) * std::min (1.35, (cm - 5) / 7));
    // backwards: the cap's beam spreads out, so bite and fizz fall away and the body of the cab takes over; most of the proximity thump goes too
    const double back = 1 - std::exp (-inches / 5.0); d += back * (-5.5 * sh (2300, 1.7) - 5.0 * sh (4800, 2.4) + 2.6 * bell (230, 1.3) - 1.8 * m.prox * (1 - sh (95, 2.5)));
    d += p.angle * m.offAxis * 1.3 * curveAt (tiltCurve, f); return d;
}
// Minimum-phase impulse response with physically placed cone-edge and floor reflections and true arrival time.
inline std::vector<float> makeCabIR (int cabIndex, const MicPos& p, double fs, float roomAmt = 0.0f) {
    const auto& c = cabModels()[(size_t) cabIndex]; const size_t N = 8192, L = (size_t) (fs * 0.0425);
    std::vector<std::complex<double>> a (N); double lvl = 0, wsum = 0;
    for (size_t k = 0; k <= N / 2; ++k) { const double f = std::max (8.0, (double) k * fs / (double) N); double d = cabMagDb (cabIndex, c, p, f); if (f < 30) d -= 24 * std::log2 (30 / f); d = std::max (d, -80.0); if (f > 90 && f < 6000) { const double w = 1 / f; lvl += w * std::pow (10, d / 10); wsum += w; } a[k] = d * std::log (10.0) / 20; if (k > 0 && k < N / 2) a[N - k] = a[k]; }
    fft (a, true); for (size_t i = 1; i < N / 2; ++i) { a[i] *= 2; a[N - i] = 0; } fft (a, false); for (auto& x : a) x = std::exp (x); fft (a, true);
    const double nrm = 1.0 / std::sqrt (lvl / wsum); std::vector<double> h (L, 0.0), o (L + 64, 0.0); for (size_t i = 0; i < L; ++i) h[i] = a[i].real() * nrm * (i > L * 3 / 4 ? 0.5 + 0.5 * std::cos (kPi * (double) (i - L * 3 / 4) / (double) (L / 4)) : 1.0);
    const double dm = 0.02 + p.dist * 0.305, base = p.align ? 0.0 : dm / 343.0 * fs; const auto add = [&] (double delay, double g, double lpf) { double z = 0; const double k = 1 - std::exp (-2 * kPi * lpf / fs); const int di = (int) delay; const double fr = delay - di; for (size_t i = 0; i + (size_t) di + 1 < L; ++i) { z += k * (h[i] - z); o[i + (size_t) di] += g * z * (1 - fr); o[i + (size_t) di + 1] += g * z * fr; } };
    { const int di = (int) base; const double fr = base - di; for (size_t i = 0; i + (size_t) di + 1 < L; ++i) { o[i + (size_t) di] += h[i] * (1 - fr); o[i + (size_t) di + 1] += h[i] * fr; } }
    const double fl = std::sqrt (dm * dm + 0.36) - dm; add (base + fl / 343 * fs, 0.42 * dm / (dm + fl), 2600); (void) roomAmt;            // floor
    std::vector<float> r (L); for (size_t i = 0; i < L; ++i) r[i] = (float) o[i]; return r;
}
}
