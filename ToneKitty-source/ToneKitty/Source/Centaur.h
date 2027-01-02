#pragma once
// Circuit-level Klon Centaur. Component values, network layout and op-amp limits follow Jatin Chowdhury's KlonCentaur / ChowCentaur
// (BSD 3-Clause, Copyright (c) 2020 jatinchowdhury18, see THIRD_PARTY.txt); solver written for ToneKitty.
// The whole pedal moves with GAIN, clean path included, as on the real one, so there is nothing to crossfade.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
namespace tk {
// A linear RC network driven by one voltage, solved by nodal analysis and stepped with the trapezoidal rule
template <int NC, int NY> struct RcNet {
    struct El { int a, b; double v; }; double v[NC] {}, u1 = 0, P[NC][NC], Q[NC], Cy[NY][NC], Dy[NY]; // v = P v + Q (u + u1), y = Cy v + Dy u
    void reset() { for (double& q : v) q = 0; u1 = 0; }
    // node 0 = ground, node 1 = input. probe: output = (V[a] - V[b]) * g
    void build (double fs, int nodes, const std::vector<El>& rs, const std::array<El, NC>& cs, const std::array<El, NY>& probe) {
        constexpr int M = 24; const int n = nodes, m = n + 1 + NC; static thread_local double A[M][2 * M]; for (auto& r : A) for (double& q : r) q = 0; // unknowns: node voltages, source current, cap currents
        const auto st = [&] (int a, int b, double g) { A[a][a] += g; A[b][b] += g; A[a][b] -= g; A[b][a] -= g; }; for (int i = 0; i < n; ++i) A[i][i] += 1e-13; for (auto& r : rs) st (r.a, r.b, 1 / r.v);
        for (int j = 0; j < m; ++j) A[0][j] = 0; A[0][0] = 1; const auto src = [&] (int row, int a, int b) { A[row][a] += 1; A[row][b] -= 1; if (a) A[a][row] += 1; if (b) A[b][row] -= 1; }; src (n, 1, 0); for (int c = 0; c < NC; ++c) src (n + 1 + c, cs[(size_t) c].a, cs[(size_t) c].b);
        for (int i = 0; i < m; ++i) A[i][m + i] = 1; for (int i = 0; i < m; ++i) { int p = i; for (int r = i + 1; r < m; ++r) if (std::abs (A[r][i]) > std::abs (A[p][i])) p = r; for (int j = 0; j < 2 * m; ++j) std::swap (A[i][j], A[p][j]); const double d = 1 / A[i][i]; for (int j = 0; j < 2 * m; ++j) A[i][j] *= d; for (int r = 0; r < m; ++r) if (r != i) { const double f = A[r][i]; if (f != 0) for (int j = 0; j < 2 * m; ++j) A[r][j] -= f * A[i][j]; } }
        const auto inv = [&] (int r, int c) { return A[r][m + c]; }; double Ac[NC][NC], Bc[NC]; const double h = .5 / fs; for (int i = 0; i < NC; ++i) { const double k = h / cs[(size_t) i].v; for (int j = 0; j < NC; ++j) Ac[i][j] = k * inv (n + 1 + i, n + 1 + j); Bc[i] = k * inv (n + 1 + i, n); } // cap current = unknown, positive charging
        double W[NC][2 * NC + 1]; for (int i = 0; i < NC; ++i) { for (int j = 0; j < NC; ++j) { W[i][j] = (i == j) - Ac[i][j]; W[i][NC + j] = (i == j) + Ac[i][j]; } W[i][2 * NC] = Bc[i]; }
        for (int i = 0; i < NC; ++i) { const double d = 1 / W[i][i]; for (double& q : W[i]) q *= d; for (int r = 0; r < NC; ++r) if (r != i) { const double f = W[r][i]; for (int j = 0; j < 2 * NC + 1; ++j) W[r][j] -= f * W[i][j]; } } for (int i = 0; i < NC; ++i) { for (int j = 0; j < NC; ++j) P[i][j] = W[i][NC + j]; Q[i] = W[i][2 * NC]; }
        for (int y = 0; y < NY; ++y) { const auto& p = probe[(size_t) y]; for (int j = 0; j < NC; ++j) Cy[y][j] = (inv (p.a, n + 1 + j) - inv (p.b, n + 1 + j)) * p.v; Dy[y] = (inv (p.a, n) - inv (p.b, n)) * p.v; }
    }
    inline void step (double u, double* y) { double w[NC]; for (int i = 0; i < NC; ++i) { double s = Q[i] * (u + u1); for (int j = 0; j < NC; ++j) s += P[i][j] * v[j]; w[i] = s; } for (int i = 0; i < NC; ++i) v[i] = w[i]; u1 = u; for (int k = 0; k < NY; ++k) { double s = Dy[k] * u; for (int j = 0; j < NC; ++j) s += Cy[k][j] * v[j]; y[k] = s; } }
};
class Centaur {
public:
    void prepare (double rate) { fs = rate; table(); gain = -1; treble = -1; reset(); }
    void reset() { pre.reset(); ff2.reset(); z1 = z2 = vc9 = vc10 = zs = zt = 0; ti = 0; }
    void set (float g, float t) {
        g = std::min (.999f, std::max (.001f, g)); if (g != gain) { gain = g; const double G = g; using E = typename RcNet<3, 2>::El; using F = typename RcNet<4, 1>::El;
            // 1 input, C3 to 2 (the amp's + input); 2 - (C5 || 10k) - 3 - gain pot - ground; 2 - 1.5k - 4 - (15k || C16) - ground. Current in the 15k feeds the mixer
            pre.build (fs, 5, { E { 2, 3, 10e3 }, E { 3, 0, std::max (50., G * 100e3) }, E { 2, 4, 1.5e3 }, E { 4, 0, 15e3 } }, { E { 1, 2, .1e-6 }, E { 2, 3, 68e-9 }, E { 4, 0, 1e-6 } }, { E { 2, 0, 1 }, E { 4, 0, 1 / 15e3 } });
            // the clean path, through the second half of the gain pot
            ff2.build (fs, 8, { F { 1, 2, 5.1e3 }, F { 2, 0, 1.5e3 }, F { 3, 0, 1e3 }, F { 2, 4, std::max (1., G * 100e3) }, F { 4, 0, std::max (1., (1 - G) * 100e3) }, F { 4, 0, 27e3 }, F { 5, 0, 12e3 }, F { 6, 7, 22e3 }, F { 7, 0, 47e3 } }, { F { 1, 2, 68e-9 }, F { 2, 3, 390e-9 }, F { 4, 6, 2.2e-9 }, F { 4, 5, 27e-9 } }, { F { 7, 0, 1 / 47e3 } });
            const double R10 = (1 - G) * 100e3 + 2e3, R11 = 15e3, R12 = 422e3, C7 = 82e-9, C8 = 390e-12, K = 2 * fs; const double a0 = C7 * C8 * R10 * R11 * R12, a1 = C7 * R10 * R11 + C8 * R12 * (R10 + R11), a2 = R10 + R11, b1 = C7 * R11 * R12 + a1, b2 = R12 + a2; const double d = 1 / (a0 * K * K + a1 * K + a2);
            A1 = 2 * (a2 - a0 * K * K) * d; A2 = (a0 * K * K - a1 * K + a2) * d; B0 = (a0 * K * K + b1 * K + b2) * d; B1 = 2 * (b2 - a0 * K * K) * d; B2 = (a0 * K * K - b1 * K + b2) * d; }
        if (t != treble) { treble = t; const double C = 3.9e-9, G1 = 1e-5, G2 = 1 / (1.8e3 + (1 - (double) t) * 1e4), G3 = 1 / (4.7e3 + (double) t * 1e4), K = 2 * fs; /* inverting shelf */ const double b0 = C * (G1 + G2), b1 = G1 * (G2 + G3), a0 = C * (G3 + G1), a1 = G1 * (G2 + G3); const double d = 1 / (a0 * K + a1); tB0 = (b0 * K + b1) * d; tB1 = (b1 - b0 * K) * d; tA = (a1 - a0 * K) * d; }
    }
    // volts in, volts out
    inline double tick (double x) {
        ti += (x - ti) * hpK; x = std::clamp (x - ti, -4.5, 4.5); double p[2], c; pre.step (x, p); ff2.step (x, &c);
        double y = B0 * p[0] + z1; z1 = B1 * p[0] - A1 * y + z2; z2 = B2 * p[0] - A2 * y; y = std::clamp (y, -4.5, 4.5);
        // germanium pair behind 1uF + 1k, loaded by 1uF into the mixer's input resistor
        const double rc = .5 / (fs * 1e-6), ga = 1 / (1e3 + rc), gb = 1 / (47e3 + rc); const double v = diode ((ga * (y - vc9) + gb * vc10) / (ga + gb)); const double i9 = ga * (y - vc9 - v), i10 = gb * (v - vc10); vc9 += 2 * rc * i9; vc10 += 2 * rc * i10;
        zs += (392e3 * (i10 + p[1] + c) - zs) * sumK; const double s = std::clamp (zs, -13.1, 11.7); const double o = tB0 * s + zt; zt = tB1 * s - tA * o; return std::clamp (o, -11.7, 13.1);
    }
private:
    RcNet<3, 2> pre; RcNet<4, 1> ff2; double fs = 192000, z1 = 0, z2 = 0, vc9 = 0, vc10 = 0, zs = 0, zt = 0, ti = 0, A1 = 0, A2 = 0, B0 = 1, B1 = 0, B2 = 0, tB0 = 1, tB1 = 0, tA = 0, hpK = .0001, sumK = .01; float gain = -1, treble = -1;
    static constexpr int N = 8192; static constexpr double top = 10; std::vector<float> tab; double tabFs = 0;
    // v + R * 2 Is sinh (v / Vt) = s solved once into a table (finer near zero: index goes with the square root)
    void table() { hpK = 1 - std::exp (-1 / (fs * .101)); sumK = 1 - std::exp (-1 / (fs * 392e3 * 820e-12)); if (tabFs == fs) return; tabFs = fs; const double rc = .5 / (fs * 1e-6), R = 1 / (1 / (1e3 + rc) + 1 / (47e3 + rc)), Is = 15e-6, Vt = .02585; tab.resize (N + 2); double v = 0; for (int i = 0; i < N + 2; ++i) { const double q = (double) i / N, s = top * q * q; for (int k = 0; k < 60; ++k) { const double f = v + R * 2 * Is * std::sinh (v / Vt) - s, d = 1 + R * 2 * Is / Vt * std::cosh (v / Vt); const double e = f / d; v -= e; if (std::abs (e) < 1e-13) break; } tab[(size_t) i] = (float) (i ? v / std::sqrt (s) : 0); } }
    inline double diode (double s) const { const double a = std::min (std::abs (s), top * .9999), r = std::sqrt (a), q = r * (N / 3.16227766016838); const int i = (int) q; const double f = q - i, v = r * ((double) tab[(size_t) i] * (1 - f) + (double) tab[(size_t) i + 1] * f); return s < 0 ? -v : v; }
};
}
