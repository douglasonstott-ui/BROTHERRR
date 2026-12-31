#pragma once
// A player's own captures of one amp. One file, or a whole pack recorded at different gain settings: the pack is sorted into channels
// ("RED - MODERN", "RED - VINTAGE"...) and gain positions by its file names, so the Gain knob walks through real recordings.
#include "NamBox.h"
#include "CapAmp.h"
namespace capset {
struct Set { juce::StringArray files; juce::String chA, chB; bool cab = false; bool empty() const { return files.isEmpty(); } };
struct Item { juce::String file, group; float pos = -1; };
inline Item parse (const juce::String& path) {
    Item it; it.file = path; const auto nm = juce::File (path).getFileNameWithoutExtension(); const auto st = nm.toLowerCase().toStdString(); std::smatch m; float v = -1; bool ten = true;
    static const std::regex full ("(?:gain|drive|volume|vol|preamp)[ _@=:-]*(max|min|noon|[0-9]+(?:[.,][0-9]+)?)(?![0-9])"), brief ("(?:^|[ _-])(?:g|d|v)[ _@=:-]?([0-9]+(?:[.,][0-9]+)?)(?![0-9a-z])");
    const auto take = [&] { const auto q = m[1].str(); if (q == "max") v = 1; else if (q == "min") v = 0; else if (q == "noon") v = .5f; else { v = juce::String (q).replaceCharacter (',', '.').getFloatValue(); ten = false; } };
    if (std::regex_search (st, m, full)) take(); else if (std::regex_search (st, m, brief)) take(); else { it.group = nm.trim(); return it; }
    it.pos = ten ? v : v + 100; // 100+ = a number still to be scaled by the pack's own largest value
    auto g = nm.substring (0, (int) m.position (0)) + " " + nm.substring ((int) (m.position (0) + m.length (0))); g = g.replaceCharacters ("_-", "  "); while (g.contains ("  ")) g = g.replace ("  ", " "); it.group = g.trim(); return it;
}
inline std::vector<Item> parseAll (const juce::StringArray& files) {
    std::vector<Item> v; float top = 10; for (auto& f : files) { v.push_back (parse (f)); if (v.back().pos >= 100) top = juce::jmax (top, v.back().pos - 100); } if (top > 12.5f) top = top > 24.5f ? 100.f : top; else if (top > 10) top = top > 11.05f ? 12.f : 11.f;
    for (auto& i : v) if (i.pos >= 100) i.pos = juce::jlimit (0.f, 1.f, (i.pos - 100) / top); return v;
}
// Channels with at least two gain settings. A pack whose names say nothing about gain becomes one channel, ordered from cleanest to dirtiest.
inline juce::StringArray channels (const juce::StringArray& files) { const auto v = parseAll (files); juce::StringArray g, out; for (auto& i : v) if (i.pos >= 0) g.addIfNotAlreadyThere (i.group); for (auto& n : g) { juce::Array<float> p; for (auto& i : v) if (i.pos >= 0 && i.group == n) p.addIfNotAlreadyThere (i.pos); if (p.size() > 1) out.add (n); } if (out.isEmpty()) out.add ("All of them"); out.sortNatural(); return out; }
inline void choose (Set& s) {
    const auto c = channels (s.files); const auto score = [] (const juce::String& n, bool lead) { static const char* hot[] = { "modern", "lead", "high", "boost", "red", "burn", "crunch", "ch3", "channel 3", "od" }; static const char* cool[] = { "clean", "rhythm", "vintage", "orange", "green", "ch1", "channel 1", "normal" }; int q = 0; const auto l = n.toLowerCase(); for (int i = 0; i < 10; ++i) if (l.contains (hot[i])) q += i < 2 ? 3 : 1; for (int i = 0; i < 8; ++i) if (l.contains (cool[i])) q -= 2; return lead ? q : -q; };
    s.chA = s.chB = {}; int a = 0, b = 0; for (int i = 1; i < c.size(); ++i) { if (score (c[i], true) > score (c[b], true)) b = i; } if (c.size() == 1) { s.chA = c[0]; return; } a = b == 0 ? 1 : 0; for (int i = 0; i < c.size(); ++i) if (i != b && score (c[i], false) > score (c[a], false)) a = i; s.chA = c[a]; s.chB = c[b];
}
inline juce::StringArray pick (const Set& s, const juce::String& ch, std::vector<float>& pos, int most) {
    const auto v = parseAll (s.files); std::vector<Item> q; for (auto& i : v) if (ch == "All of them" || (i.group == ch && i.pos >= 0)) q.push_back (i); std::stable_sort (q.begin(), q.end(), [] (auto& a, auto& b) { return a.pos < b.pos; });
    if (ch != "All of them") q.erase (std::unique (q.begin(), q.end(), [] (auto& a, auto& b) { return std::abs (a.pos - b.pos) < .012f; }), q.end()); juce::StringArray f; pos.clear(); const int n = (int) q.size(), k = juce::jmin (n, most); for (int i = 0; i < k; ++i) { const auto& it = q[(size_t) (k == 1 ? 0 : (i * (n - 1) + (k - 1) / 2) / (k - 1))]; f.add (it.file); pos.push_back (ch == "All of them" ? -1.f : it.pos); } return f;
}
// How it behaves on a fixed test noise: level, how squashed it is, and whether a speaker is part of the recording (no real amp output is this dark up top)
struct Probe { float level, dirt, ratio; bool cab; };
inline Probe probe (tk::Net& n) {
    Probe p {}; float e[2]; double hi = 0, mid = 0; for (int q = 0; q < 2; ++q) { n.reset(); juce::Random r (4); float z = 0, a[32], b[32]; double t = 0; tk::Biquad h1, h2, m1, m2; h1.hp (48000, 8500, .7); h2.hp (48000, 8500, .7); m1.hp (48000, 900, .7); m2.lp (48000, 3000, .7); for (int k = 0; k < 420; ++k) { for (auto& s : a) { z = .97f * z + .05f * (r.nextFloat() * 2 - 1); s = z * (q ? 1.4f : .14f); } n.run (a, b, 32); if (k > 100) for (float s : b) { t += s * s; if (q) { const float u = h2 (h1 (s)), w = m2 (m1 (s)); hi += u * u; mid += w * w; } } } e[q] = (float) (10 * std::log10 (t / (319 * 32) + 1e-12)); }
    n.reset(); p.level = e[1]; p.dirt = 20 - (e[1] - e[0]); p.ratio = (float) (10 * std::log10 ((hi + 1e-12) / (mid + 1e-12))); p.cab = p.ratio < -26; return p;
}
// Builds the playable amp. Slow (loads and measures every network), so only ever called from the worker thread.
inline tk::CapRig* build (int amp, const Set& s, bool lite, bool& cab, juce::String& err) {
    auto sp = std::make_unique<tk::CapAmpSpec>(); *sp = {}; sp->pre = -1; sp->boostIn = 9; sp->credit = ""; std::vector<std::unique_ptr<tk::Net>> nets; int cabs = 0, all = 0;
    for (int b = 0; b < 2; ++b) { const auto ch = b ? s.chB : s.chA; if (ch.isEmpty()) continue; std::vector<float> pos; const auto f = pick (s, ch, pos, tk::kSnaps); struct One { std::unique_ptr<NamNet> n; Probe p; float pos; }; std::vector<One> v;
        for (int i = 0; i < f.size(); ++i) { auto u = NamBox::load (juce::File (f[i]), 48000, 64, lite, err); if (u == nullptr) return nullptr; if (u->resample) { err = "A pack has to be 48 kHz captures"; return nullptr; } One o; o.n = std::make_unique<NamNet>(); o.n->dsp = std::move (u->dsp); o.p = probe (*o.n); o.pos = pos[(size_t) i]; cabs += o.p.cab; ++all; v.push_back (std::move (o)); }
        if (v.empty()) continue; if (v[0].pos < 0) { std::sort (v.begin(), v.end(), [] (auto& x, auto& y) { return x.p.dirt < y.p.dirt; }); for (size_t i = 0; i < v.size(); ++i) v[i].pos = v.size() == 1 ? .5f : .1f + .8f * (float) i / (float) (v.size() - 1); }
        for (size_t i = 0; i < v.size(); ++i) { (b ? sp->b : sp->a)[i] = tk::CapSnap { (int) nets.size(), v[i].pos, 0, juce::jlimit (-40.f, 40.f, tk::kOwnLevel - v[i].p.level), false }; nets.push_back (std::move (v[i].n)); } (b ? sp->nB : sp->nA) = (int) v.size(); }
    if (sp->nA == 0) { err = "No captures in there I can read"; return nullptr; } cab = cabs * 2 > all; return new tk::CapRig (amp, std::move (sp), std::move (nets));
}
// Brings downloads in: unpacks zips, copies the captures into ToneKitty's own folder so clearing out Downloads later breaks nothing
inline juce::StringArray import (const juce::StringArray& in, const juce::File& dir) {
    juce::StringArray out; dir.createDirectory(); const auto put = [&] (juce::String name) { return dir.getChildFile (juce::File::createLegalFileName (name.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false)).replaceCharacter ('|', '_')); };
    for (auto& p : in) { const juce::File f (p); if (f.hasFileExtension ("zip")) { juce::ZipFile z (f); for (int i = 0; i < z.getNumEntries() && out.size() < 80; ++i) { const auto* e = z.getEntry (i); if (e == nullptr || ! e->filename.endsWithIgnoreCase (".nam") || e->filename.contains ("__MACOSX") || e->uncompressedSize > 60000000) continue; std::unique_ptr<juce::InputStream> s (z.createStreamForEntry (i)); if (s == nullptr) continue; const auto t = put (e->filename); juce::MemoryBlock mb; s->readIntoMemoryBlock (mb, 60000000); if (t.replaceWithData (mb.getData(), mb.getSize())) out.addIfNotAlreadyThere (t.getFullPathName()); } }
        else if (f.hasFileExtension ("nam") && f.existsAsFile()) { const auto t = put (f.getFileName()); if (t == f || f.copyFileTo (t)) out.addIfNotAlreadyThere (t.getFullPathName()); } }
    return out;
}
}
