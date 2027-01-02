#pragma once
#include <juce_dsp/juce_dsp.h>
#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"
#include "NAM/container.h"
#include "NAM/convnet.h"
#include "NAM/linear.h"
#include "NAM/lstm.h"
#include "NAM/sequential.h"
#include "NAM/wavenet/model.h"
// Each network type registers itself from its own object file. Naming them here stops the linker from throwing those files away.
inline void keepNamTypes() { auto& r = nam::ConfigParserRegistry::instance(); const auto add = [&r] (const char* n, nam::ConfigParserFunction f) { if (! r.has (n)) r.registerParser (n, std::move (f)); }; add ("WaveNet", nam::wavenet::create_config); add ("LSTM", nam::lstm::create_config); add ("ConvNet", nam::convnet::create_config); add ("Linear", nam::linear::create_config); add ("Sequential", nam::sequential::create_config); add ("SlimmableContainer", nam::container::create_config); }
#include "Dsp.h"
#include "PedNet.h"
#include <regex>
// Plays a .nam capture (A2 or the older A1) as cleanly as possible: runs the network at the exact rate it was trained at through
// 32-tap Kaiser-windowed resamplers, blocks DC, matches loudness, and fades between captures so swaps never click.
class SincStream {
public:
    void setup (double from, double to) { ratio = from / to; const double cut = std::min (1.0, to / from) * 0.955; tab.assign ((size_t) ((P + 1) * T), 0.0f); const double beta = 8.0; const auto I0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        for (int p = 0; p <= P; ++p) { double sum = 0; for (int i = 0; i < T; ++i) { const double x = (i - (T / 2 - 1)) - (double) p / P, w = x / (T / 2); const double k = std::abs (w) >= 1 ? 0 : I0 (beta * std::sqrt (1 - w * w)) / I0 (beta); const double a = juce::MathConstants<double>::pi * x * cut; const double v = (std::abs (a) < 1e-9 ? 1.0 : std::sin (a) / a) * cut * k; tab[(size_t) (p * T + i)] = (float) v; sum += v; } for (int i = 0; i < T; ++i) tab[(size_t) (p * T + i)] /= (float) sum; }
        reset(); }
    void reset() { hist.assign ((size_t) (T * 2), 0.0f); w = 0; pos = 0; }
    static constexpr int latencyIn = 16;
    template <class Out> void push (float x, Out&& out) { hist[(size_t) w] = hist[(size_t) (w + T)] = x; w = (w + 1) % T; while (pos < 1.0) { const double f = pos * P; const int p = (int) f; const float a = (float) (f - p); const float* h = &hist[(size_t) w]; const float* t0 = &tab[(size_t) (p * T)]; const float* t1 = t0 + T; float s0 = 0, s1 = 0; for (int i = 0; i < T; ++i) { s0 += h[i] * t0[i]; s1 += h[i] * t1[i]; } out (s0 + a * (s1 - s0)); pos += ratio; } pos -= 1.0; }
private:
    static constexpr int T = 32, P = 256; std::vector<float> tab, hist; double ratio = 1, pos = 0; int w = 0;
};

// A player's own .nam capture used inside a pedal
struct NamNet : tk::Net { std::unique_ptr<nam::DSP> dsp; void reset() override { dsp->Reset (48000, 64); dsp->prewarm(); }
    void run (const float* in, float* out, int n) override { NAM_SAMPLE a[64], b[64]; for (int i = 0; i < n; ++i) a[i] = in[i]; NAM_SAMPLE* ip = a; NAM_SAMPLE* op = b; dsp->process (&ip, &op, n); for (int i = 0; i < n; ++i) out[i] = (float) b[i]; } };
class NamBox {
public:
    struct Unit { std::unique_ptr<nam::DSP> dsp; double rate = 48000; float gain = 1.0f; juce::String path, name; int amp = -1; bool lite = false; bool resample = false; int maxB = 0; };
    void prepare (double sr, int block) { fs = sr; blk = juce::jmax (32, block); mb.assign ((size_t) (blk * 6 + 512), 0.0f); mo = mb; fifo.assign (1 << 15, 0.0f); dcb.set (sr, 9.0); fade.rate (sr, 6.0f); fade.snap (active != nullptr ? 1.0f : 0.0f); if (active != nullptr) { setup (*active); } resetStream(); }
    // message / worker thread
    static std::unique_ptr<Unit> load (const juce::File& f, double hostRate, int block, bool lite, juce::String& err) {
        try { keepNamTypes(); auto u = std::make_unique<Unit>(); nam::DspLoadOptions o; o.prewarm = false;
           #if JUCE_WINDOWS
            const std::filesystem::path p (f.getFullPathName().toWideCharPointer());
           #else
            const std::filesystem::path p (f.getFullPathName().toStdString());
           #endif
            u->dsp = nam::get_dsp (p, o); if (u->dsp == nullptr) { err = "That file isn't a NAM capture I can read."; return {}; }
            if (u->dsp->NumOutputChannels() != 1 || u->dsp->NumInputChannels() != 1) { err = "Only mono captures work in the amp slot."; return {}; }
            u->rate = u->dsp->GetExpectedSampleRate() > 0 ? u->dsp->GetExpectedSampleRate() : 48000.0; u->path = f.getFullPathName(); u->name = f.getFileNameWithoutExtension(); u->lite = lite;
            if (auto* s = dynamic_cast<nam::SlimmableModel*> (u->dsp.get())) s->SetSlimmableSize (lite ? 0.0 : 1.0);
            if (u->dsp->HasLoudness()) u->gain = (float) juce::Decibels::decibelsToGain (juce::jlimit (-30.0, 30.0, -23.0 - u->dsp->GetLoudness()));
            u->resample = std::abs (u->rate - hostRate) > 1.0; const int mb = (int) std::ceil (juce::jmax (32, block) * std::max (1.0, u->rate / hostRate)) + 8; u->maxB = mb; u->dsp->Reset (u->rate, mb); u->dsp->prewarm();
            if (! u->dsp->HasLoudness()) { std::vector<NAM_SAMPLE> i ((size_t) mb), o2 ((size_t) mb); double e = 0; long n = 0; juce::Random r (4); float z = 0; for (int b = 0; b < (int) (u->rate / mb); ++b) { for (auto& v : i) { z = 0.97f * z + 0.05f * (r.nextFloat() * 2 - 1); v = z * 1.4f; } NAM_SAMPLE* ip = i.data(); NAM_SAMPLE* op = o2.data(); u->dsp->process (&ip, &op, mb); for (auto v : o2) { e += v * v; ++n; } } u->gain = (float) juce::Decibels::decibelsToGain (juce::jlimit (-30.0, 24.0, -23.0 - 10 * std::log10 (e / (double) n + 1e-12))); u->dsp->Reset (u->rate, mb); u->dsp->prewarm(); }
            return u;
        } catch (const std::exception& e) { err = juce::String ("Couldn't load that capture: ") + e.what(); return {}; } catch (...) { err = "Couldn't load that capture."; return {}; }
    }
    // Several captures of one pedal, each at another setting. The drive position comes from the file name when it says one
    // (gain 6, drive@3, D7...), otherwise they are spread over the knob from cleanest to dirtiest.
    static float drivePos (const juce::String& path, juce::String& rest) { const auto nm = juce::File (path).getFileNameWithoutExtension().toLowerCase(); static const std::regex re ("(?:overdrive|drive|gain|distortion|dist|sustain|fuzz|drv|od|g|d)[ _@=:-]*(max|min|noon|[0-9]+(?:[.,][0-9]+)?)(?![0-9])"); std::smatch m; const auto st = nm.toStdString(); rest = nm; if (! std::regex_search (st, m, re)) return -1; rest = nm.substring (0, (int) m.position (0)) + nm.substring ((int) (m.position (0) + m.length (0))); const auto q = m[1].str(); return q == "max" ? 1.f : q == "min" ? 0.f : q == "noon" ? .5f : juce::String (q).replaceCharacter (',', '.').getFloatValue() / 10.f; }
    // A pack made at every drive AND every tone setting: keep the row whose other knobs sit nearest the middle, thinned to eight drive settings
    static juce::StringArray best (juce::StringArray files) { files.sortNatural(); if (files.size() <= 1) return files; juce::StringArray rows; std::vector<juce::StringArray> in; for (auto& f : files) { juce::String k; const bool hit = drivePos (f, k) >= 0; if (! hit) k = "?"; int i = rows.indexOf (k); if (i < 0) { i = rows.size(); rows.add (k); in.push_back ({}); } in[(size_t) i].add (f); }
        size_t most = 0; for (auto& r : in) most = juce::jmax (most, (size_t) r.size()); if (most > 1) { std::vector<float> mid; for (auto& r : rows) { double t = 0; int n = 0; juce::String num; for (auto p = r.getCharPointer();;) { const auto c = p.getAndAdvance(); if ((c >= '0' && c <= '9') || c == '.') num << juce::String::charToString (c); else { if (num.containsAnyOf ("0123456789")) { t += num.getDoubleValue(); ++n; } num = {}; } if (c == 0) break; } mid.push_back (n ? (float) (t / n) : 0.f); } float lo = 1e9f, hi = -1e9f; for (size_t i = 0; i < in.size(); ++i) if ((size_t) in[i].size() == most) { lo = juce::jmin (lo, mid[i]); hi = juce::jmax (hi, mid[i]); } int b = -1; for (size_t i = 0; i < in.size(); ++i) if ((size_t) in[i].size() == most && (b < 0 || std::abs (mid[i] - .5f * (lo + hi)) < std::abs (mid[(size_t) b] - .5f * (lo + hi)))) b = (int) i; files = in[(size_t) b]; }
        if (files.size() > 8) { juce::StringArray t; for (int i = 0; i < 8; ++i) t.add (files[i * (files.size() - 1) / 7]); files = t; } return files; }
    static tk::PedNets* loadPedal (int type, juce::StringArray files, juce::String& err) {
        struct One { std::unique_ptr<NamNet> n; float pos, dirt, gain; }; std::vector<One> v; bool named = true; files = best (files);
        for (auto& f : files) { auto u = load (juce::File (f), 48000, 64, false, err); if (u == nullptr) return nullptr; One o; o.n = std::make_unique<NamNet>(); o.n->dsp = std::move (u->dsp); o.n->reset(); o.pos = -1;
            { const auto nm = juce::File (f).getFileNameWithoutExtension().toLowerCase(); static const std::regex re ("(?:overdrive|drive|gain|dist|distortion|sustain|fuzz|drv|od|g|d)[ _@=:-]*(max|min|[0-9]+(?:[.,][0-9]+)?)(?![0-9])"); std::smatch m; const auto st = nm.toStdString(); if (std::regex_search (st, m, re)) { const auto q = m[1].str(); o.pos = q == "max" ? 1.f : q == "min" ? 0.f : juce::String (q).replaceCharacter (',', '.').getFloatValue() / 10.f; if (o.pos > 1.f) o.pos = o.pos <= 10.f ? o.pos / 10.f : -1; } }
            float e[2]; for (int q = 0; q < 2; ++q) { o.n->reset(); juce::Random r (4); float z = 0, a[32], b[32]; double t = 0; for (int k = 0; k < 1200; ++k) { for (auto& s : a) { z = .97f * z + .05f * (r.nextFloat() * 2 - 1); s = z * (q ? 1.8f : .18f); } o.n->run (a, b, 32); if (k > 100) for (float s : b) t += s * s; } e[q] = (float) (10 * std::log10 (t / (1100 * 32) + 1e-12)); } o.n->reset(); o.dirt = 20 - (e[1] - e[0]); o.gain = juce::jlimit (-40.f, 40.f, -17.f - e[1]); if (o.pos < 0) named = false; v.push_back (std::move (o)); }
        if (v.empty()) return nullptr; if (named) for (size_t i = 0; i < v.size(); ++i) for (size_t j = 0; j < i; ++j) if (std::abs (v[i].pos - v[j].pos) < .02f) named = false;
        std::sort (v.begin(), v.end(), [&] (auto& a, auto& b) { return named ? a.pos < b.pos : a.dirt < b.dirt; }); if (! named) for (size_t i = 0; i < v.size(); ++i) v[i].pos = v.size() == 1 ? .5f : (float) i / (float) (v.size() - 1);
        auto* p = new tk::PedNets(); p->type = type; p->own = std::make_unique<tk::PedCapSpec>(); p->own->n = (int) v.size(); for (size_t i = 0; i < v.size(); ++i) { p->own->s[i] = { (int) i, v[i].pos, v[i].gain, false, .5f }; p->nets.push_back (std::move (v[i].n)); } p->spec = p->own.get(); return p;
    }
    void offer (std::unique_ptr<Unit> u) { const juce::SpinLock::ScopedLockType l (lock); pending = std::move (u); hasPending = true; }
    void collect() { std::unique_ptr<Unit> t; { const juce::SpinLock::ScopedLockType l (lock); t = std::move (trash); } }
    bool sounding() const { return fade.v > 0.0005f; }
    int latency() const { return active != nullptr && active->resample ? lat : 0; }
    // blends capture output over x (which already holds the built-in amp output). `in` is the clean signal.
    bool wantsBuiltIn() const { return fade.v < 0.9995f; }
    void process (const float* in, float* x, int n, float drive, float outGain) {
        if (hasPending.load()) { fade.t = 0; if (fade.v < 0.001f) { const juce::SpinLock::ScopedTryLockType l (lock); if (l.isLocked() && trash == nullptr) { trash = std::move (active); active = std::move (pending); hasPending = false; resetStream(); fade.v = 0; dcb.reset(); } } }
        if (! hasPending.load()) fade.t = active != nullptr ? 1.0f : 0.0f;
        if (active == nullptr) { fade.v = 0; return; }
        const float g = active->gain * outGain;
        for (int p = 0; p < n;) { const int m = juce::jmin (n - p, blk); if (! active->resample) { for (int i = 0; i < m; ++i) mb[(size_t) i] = in[p + i] * drive; runModel (m); for (int i = 0; i < m; ++i) emit (x[p + i], mo[(size_t) i] * g); }
            else { int c = 0; for (int i = 0; i < m; ++i) up.push (in[p + i] * drive, [&] (float v) { mb[(size_t) c++] = v; }); runModel (c); for (int i = 0; i < c; ++i) dn.push (mo[(size_t) i], [&] (float v) { fifo[(size_t) (fw++ & 32767)] = v; }); for (int i = 0; i < m; ++i) { const float v = fr != fw ? fifo[(size_t) (fr++ & 32767)] : 0.0f; emit (x[p + i], v * g); } }
            p += m; }
    }
    std::unique_ptr<Unit> active;
private:
    inline void emit (float& x, float v) { fade.next(); x = x * (1 - fade.v) + fade.v * dcb.hp (v); }
    void runModel (int c) { for (int q = 0; q < c;) { const int k = juce::jmin (c - q, active->maxB); NAM_SAMPLE* ip = mb.data() + q; NAM_SAMPLE* op = mo.data() + q; active->dsp->process (&ip, &op, k); q += k; } }
    void setup (Unit& u) { u.resample = std::abs (u.rate - fs) > 1.0; u.maxB = (int) std::ceil (blk * std::max (1.0, u.rate / fs)) + 8; u.dsp->Reset (u.rate, u.maxB); u.dsp->prewarm(); }
    void resetStream() { fr = fw = 0; if (active != nullptr && active->resample) { up.setup (fs, active->rate); dn.setup (active->rate, fs); const int pre = 4; for (int i = 0; i < pre; ++i) fifo[(size_t) (fw++ & 32767)] = 0; lat = (int) std::lround (16 + 16 * fs / active->rate + pre); } }
    double fs = 48000; int blk = 512, lat = 0; unsigned fr = 0, fw = 0; std::vector<NAM_SAMPLE> mb, mo; std::vector<float> fifo; SincStream up, dn; tk::OnePole dcb; tk::Smooth fade; juce::SpinLock lock; std::unique_ptr<Unit> pending, trash; std::atomic<bool> hasPending { false };
};
