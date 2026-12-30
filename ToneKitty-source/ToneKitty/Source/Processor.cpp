#include "Processor.h"
#include "BinaryData.h"
#include "Editor.h"
#include "Presets.h"
#include "Gear.h"
using namespace juce;
static const char* ampIds[9] = { "gain", "bass", "mid", "treble", "presence", "depth", "master", "bright", "boost" };
static const char* micIds[8] = { "mic", "x", "y", "dist", "angle", "level", "pan", "flip" };
AudioProcessorValueTreeState::ParameterLayout KittyProcessor::layout() {
    AudioProcessorValueTreeState::ParameterLayout l; const auto f = [&l] (String id, String name, float lo, float hi, float def, String unit = {}) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi), def, AudioParameterFloatAttributes().withLabel (unit))); };
    const auto b = [&l] (String id, String name, bool d) { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, d)); }; const auto c = [&l] (String id, String name, StringArray s, int d) { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, s, d)); };
    f ("input", "Input", -24, 24, 0, "dB"); f ("output", "Output", -36, 24, 0, "dB"); f ("gate", "Gate", 0, 1, 0.35f); f ("hum", "Noise Cancel", 0, 1, 0.5f); c ("inch", "Input Channel", { "Left", "Right", "Both" }, 0); c ("quality", "Quality", { "Eco", "Normal", "Purrfect" }, 1); b ("lite", "Lite captures", false);
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "tune", 1 }, "Transpose", -12, 12, 0, AudioParameterIntAttributes().withLabel ("st"))); f ("double", "Doubler", 0, 1, 0); b ("sync", "Sync Delays To Tempo", false); b ("click", "Metronome", false); f ("clickbpm", "Metronome Tempo", 40, 240, 120, "BPM"); b ("eqon", "Master EQ On", true); { const char* h[] = { "62 Hz", "125 Hz", "250 Hz", "500 Hz", "1 kHz", "2 kHz", "4 kHz", "8 kHz", "16 kHz" }; for (int i = 0; i < 9; ++i) f ("eq" + String (i + 1), String ("Master EQ ") + h[i], -12, 12, 0, "dB"); }
    StringArray an, cn, mn, pn { "Empty" }; for (auto& a : gear::amps()) an.add (String (a.brand) + " " + a.model); for (auto& a : gear::cabs()) cn.add (a.name); for (auto& p : gear::pedals()) pn.add (String (p.brand) + " " + p.model); for (int i = 0; i < 8; ++i) mn.add (tk::micModels()[i].name);
    c ("amp", "Amp", an, 3); b ("ampon", "Amp On", true); const char* nm[] = { "Amp Gain", "Amp Bass", "Amp Mid", "Amp Treble", "Amp Presence", "Amp Depth", "Amp Master" }; for (int i = 0; i < 7; ++i) f (ampIds[i], nm[i], 0, 1, 0.5f); b ("bright", "Amp Bright", false); b ("boost", "Amp Channel", false);
    f ("tight", "Djent Tight", 0, 1, .5f); f ("chug", "Djent Chug", 0, 1, .5f); f ("clank", "Djent Clank", 0, 1, .5f); f ("agate", "Djent Gate", 0, 1, .4f);
    f ("watts", "Iron Watts", 0, 1, 1.0f); b ("preboost", "Iron Pre Boost", false);
    c ("cab", "Cab", cn, 0); b ("cabon", "Cab On", true); f ("fade", "Mic A/B Fade", 0, 1, 0.35f); f ("room", "Room", 0, 1, 0.08f); f ("lowcut", "Low Cut", 20, 300, 60, "Hz"); f ("highcut", "High Cut", 3000, 20000, 13000, "Hz"); b ("align", "Align Mics", true);
    for (int m = 0; m < 2; ++m) { const String p = m ? "b_" : "a_", n = m ? "Mic B " : "Mic A "; c (p + "mic", n + "Type", mn, m ? 4 : 0); f (p + "x", n + "X", 0, 1, m ? 0.80f : 0.205f); f (p + "y", n + "Y", 0, 1, 0.26f); f (p + "dist", n + "Distance", 0, 1, m ? 0.15f : 0.08f); f (p + "angle", n + "Angle", 0, 1, 0); f (p + "level", n + "Level", -24, 12, 0, "dB"); f (p + "pan", n + "Pan", -1, 1, 0); b (p + "flip", n + "Phase Flip", false); }
    for (int s = 0; s < tk::kSlots; ++s) { const String p = "s" + String (s + 1) + "_", n = (s < tk::kFront ? "Pedal " + String (s + 1) : "Post " + String (s + 1 - tk::kFront)) + " "; c (p + "type", n + "Type", pn, 0); b (p + "on", n + "On", true); for (int k = 0; k < 8; ++k) f (p + "k" + String (k + 1), n + "Knob " + String (k + 1), 0, 1, 0.5f); }
    return l;
}
KittyProcessor::KittyProcessor() : AudioProcessor (BusesProperties().withInput ("Guitar", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)), state (*this, nullptr, "ToneKitty", layout()) {
    for (int i = 0; i < 9; ++i) ap[i] = state.getRawParameterValue (ampIds[i]);
    for (int i = 0; i < 9; ++i) eqP[i] = state.getRawParameterValue ("eq" + String (i + 1));
    for (int m = 0; m < 2; ++m) for (int i = 0; i < 8; ++i) micP[m][i] = state.getRawParameterValue (String (m ? "b_" : "a_") + micIds[i]);
    for (int s = 0; s < tk::kSlots; ++s) { const String p = "s" + String (s + 1) + "_"; slotP[s].v[0] = state.getRawParameterValue (p + "type"); slotP[s].v[1] = state.getRawParameterValue (p + "on"); for (int k = 0; k < 8; ++k) slotP[s].v[2 + k] = state.getRawParameterValue (p + "k" + String (k + 1)); }
    for (size_t a = 0; a < (size_t) tk::kAmps; ++a) { const auto& d = gear::amps()[a].def; for (size_t k = 0; k < 9; ++k) ampMem[a][k] = d[k]; }
    PropertiesFile::Options o; o.applicationName = "ToneKitty"; o.filenameSuffix = "settings"; o.folderName = "ToneKitty"; o.osxLibrarySubFolder = "Application Support"; settings = std::make_unique<PropertiesFile> (o);
    for (int a = 0; a < tk::kAmps; ++a) { const auto p = settings->getValue ("capture_" + String (a)); if (p.isNotEmpty()) captures[(size_t) a] = File (p); }
    for (int t = 0; t < tk::kNumPedals; ++t) { const auto p = settings->getValue ("pedcap_" + String (t)); if (p.isNotEmpty()) { pedFiles[t].addTokens (p, "|", ""); for (int i = pedFiles[t].size(); --i >= 0;) if (! File (pedFiles[t][i]).existsAsFile()) pedFiles[t].remove (i); } }
    for (auto& m : cc) m = -1; for (int i = 0; i < 128; ++i) { const auto id = settings->getValue ("cc_" + String (i)); if (id.isNotEmpty()) cc[(size_t) i] = paramIndex (id); }
    startTimerHz (30);
}
static float namDrive (const tk::AmpKnobs&); static float namOut (const tk::AmpKnobs&);
KittyProcessor::~KittyProcessor() { *alive = false; stopTimer(); pool.removeAllJobs (true, 4000); delete rigNew.load(); delete rigOld.load(); }
// Loads the captures behind the current amp and drive pedals. Done off the audio thread; the audio thread swaps them in at a silent moment.
void KittyProcessor::fetchCaptures (bool now) {
    delete rigOld.exchange (nullptr); const int a = (int) P ("amp"); if (tk::hasCaps (a) && a != rigAsked) { rigAsked = a; if (now) { delete rigNew.exchange (nullptr); rig = std::make_unique<tk::CapRig> (a, BinaryData::nets_bin); } else pool.addJob ([this, a] { delete rigNew.exchange (new tk::CapRig (a, BinaryData::nets_bin)); }); }
    for (int s = 0; s < tk::kFront; ++s) { pedals[s].collect(); const int t = (int) slotP[s].v[0]->load() - 1; if (tk::Pedal::canLoad (t) && pedAsked[s] != t + 1 && pedFiles[t].size() > 0) { pedAsked[s] = t + 1; const auto fl = pedFiles[t]; const auto job = [this, s, t, fl] { String e; auto* p = NamBox::loadPedal (t, fl, e); if (p == nullptr) p = tk::makePedNets (t, BinaryData::nets_bin); if (e.isNotEmpty()) { const ScopedLock l (pedLock); pedError = e; } if (p != nullptr) pedals[s].offer (p); }; if (now) job(); else pool.addJob ([job] { job(); }); }
        if (tk::Pedal::canLoad (t) && pedAsked[s] != t + 1) { pedAsked[s] = t + 1; if (tk::pedCap (t) == nullptr) { pedals[s].offer (new tk::PedNets()); continue; } if (now) pedals[s].offer (tk::makePedNets (t, BinaryData::nets_bin)); else pool.addJob ([this, s, t] { pedals[s].offer (tk::makePedNets (t, BinaryData::nets_bin)); }); } }
}
void KittyProcessor::core (float* x, int n, const tk::AmpKnobs& k, int ai, bool aon) {
    if (! conv48) { core48 (x, n, k, ai, aon); return; }
    int c = 0; for (int i = 0; i < n; ++i) up.push (x[i], [&] (float v) { cIn[(size_t) c++] = v; }); core48 (cIn.data(), c, k, ai, aon); for (int i = 0; i < c; ++i) dn.push (cIn[(size_t) i], [&] (float v) { cFifo[cW++ & 32767] = v; }); for (int i = 0; i < n; ++i) x[i] = cR != cW ? cFifo[cR++ & 32767] : 0.0f;
}
void KittyProcessor::core48 (float* x, int n, const tk::AmpKnobs& k, int ai, bool aon) {
    for (int s = 0; s < tk::kFront; ++s) if (! lateFx (s)) pedals[s].process (x, nullptr, n); // echoes and reverbs wait until after the gate
    if (! aon) return; std::copy (x, x + n, dry48.data());
    if (namBox.wantsBuiltIn()) {
        if (ampNow != ai) { ampFade.t = 0; if (ampFade.v < .002f || ampNow < 0) { if (tk::hasCaps (ai)) { if ((rig == nullptr || rig->amp != ai) && rigOld.load() == nullptr) if (auto* r = rigNew.exchange (nullptr); r != nullptr) { if (r->amp == ai) { rigOld = rig.release(); rig.reset (r); } else rigOld = r; } if (rig != nullptr && rig->amp == ai) ampNow = ai; } else { ampNow = ai; amp.select (ai); } } } else ampFade.t = 1;
        if (ampNow == ai) { if (tk::hasCaps (ai)) { rig->set (k); rig->process (x, n); } else { amp.set (k); amp.process (x, n); } for (int i = 0; i < n; ++i) x[i] *= ampFade.next(); } // on a change: quick dip, swap, back up
        else { if (ampNow >= 0 && ampFade.v > .002f) { if (tk::hasCaps (ampNow)) { if (rig != nullptr) rig->process (x, n); } else amp.process (x, n); } for (int i = 0; i < n; ++i) x[i] *= ampFade.next(); }
    }
    namBox.process (dry48.data(), x, n, namDrive (k), namOut (k)); namEq (x, n, k);
}
bool KittyProcessor::isBusesLayoutSupported (const BusesLayout& l) const { const auto i = l.getMainInputChannelSet(), o = l.getMainOutputChannelSet(); return (i == AudioChannelSet::mono() || i == AudioChannelSet::stereo()) && (o == AudioChannelSet::stereo() || (o == AudioChannelSet::mono() && i == AudioChannelSet::mono())); }
void KittyProcessor::prepareToPlay (double sr, int b) {
    fs = sr; block = jmax (16, b); const auto n = (size_t) block; clean.assign (n, 0); gPre = gPost = ma = mbuf = gN = clean; tmp.setSize (2, block);
    osNow = -1; conv48 = std::abs (sr - coreFs) > 1; const int cb = conv48 ? (int) std::ceil (block * coreFs / sr) + 16 : block; cIn.assign ((size_t) cb + 64, 0); dry48 = cIn; cFifo.assign (1 << 15, 0); cR = cW = 0; coreLat = 0; if (conv48) { up.setup (sr, coreFs); dn.setup (coreFs, sr); for (int i = 0; i < 4; ++i) cFifo[cW++ & 32767] = 0; coreLat = (int) std::lround (16 + 16 * sr / coreFs + 4); } ampFade.rate (coreFs, 4); ampFade.snap (1); ampNow = -1; for (int i = 0; i < tk::kSlots; ++i) { pedals[i].prepare (i < tk::kFront ? coreFs : sr); } for (auto& l : late) l.prepare (sr); room.prepare (sr); jazz.prepare (sr); hum.prepare (sr); if (! guard.learned()) { MemoryBlock mb; if (mb.fromBase64Encoding (settings->getValue ("noise"))) { std::vector<float> v (mb.getSize() / 4); std::memcpy (v.data(), mb.getData(), v.size() * 4); if (! v.empty() && std::abs (v.back() - (float) sr) < 1) guard.restore (v); } } guard.prepare (sr); gate.prepare (sr); djGate.prepare (sr); namBox.prepare (coreFs, cb); fetchCaptures (true); inHp.hp (sr, 18); inHp.reset(); tune.prepare (sr); dbl.prepare (sr); dbl.setMode (true); dblLine.size ((int) (sr * .08)); tuneMix.rate (sr, 12); tuneMix.snap (P ("tune") != 0 ? 1.f : 0.f); dblAmt.rate (sr, 40); dblAmt.snap (0); airV = 99; for (auto& c : eqB) for (auto& b : c) b.reset(); for (auto& v : eqV) v = 99;
    for (auto* s : { &inG, &outG, &gl[0], &gl[1], &gr[0], &gr[1], &cabMix }) s->rate (sr, 20.0f); inG.snap (Decibels::decibelsToGain (P ("input"))); outG.snap (0); cabMix.snap (P ("cabon"));
    dsp::ProcessSpec sp { sr, (uint32) block, 1 }; for (auto& c : conv) c.prepare (sp); cabKey[0] = cabKey[1] = {}; refreshCab (true); for (int c = 0; c < 2; ++c) { loC[c].reset(); hiC[c].reset(); } loCv = hiCv = -1; latencyNow = -1; loadedKey = {}; env = heatEnv = 0;
}
void KittyProcessor::refreshCab (bool) {
    const int cab = (int) P ("cab"); const bool al = P ("align") > .5f;
    for (int m = 0; m < 2; ++m) {
        String key; if (irs[(size_t) m].existsAsFile()) key = "F" + irs[(size_t) m].getFullPathName(); else { key << cab << "|" << (int) al << "|" << fs; for (int i = 0; i < 5; ++i) key << "|" << String (micP[m][i]->load(), 3); }
        if (key == cabKey[m]) continue; cabKey[m] = key;
        if (irs[(size_t) m].existsAsFile()) { conv[m].loadImpulseResponse (irs[(size_t) m], dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no, (size_t) (fs * 0.2), dsp::Convolution::Normalise::yes); continue; }
        tk::MicPos p; p.mic = (int) micP[m][0]->load(); p.dist = micP[m][3]->load(); p.angle = micP[m][4]->load(); p.align = al; float best = 9; const float x = micP[m][1]->load(), y = micP[m][2]->load(); int i = 0; for (auto& s : gear::cabs()[(size_t) cab].speakers) { const float dx = (x - s.x) / s.rx, dy = (y - s.y) / s.ry, r = std::sqrt (dx * dx + dy * dy); if (r < best) { best = r; p.spkIndex = i; } ++i; } p.r = jmin (1.25f, best);
        auto h = tk::makeCabIR (cab, p, fs); AudioBuffer<float> ir (1, (int) h.size()); ir.copyFrom (0, 0, h.data(), (int) h.size()); conv[m].loadImpulseResponse (std::move (ir), fs, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
    }
}
// With a capture loaded the amp's own knobs still work: Gain drives the capture, tone knobs shape around it, Master sets level.
static float namDrive (const tk::AmpKnobs& k) { return tk::db ((k.gain - .5f) * 30.0f); }
static float namOut (const tk::AmpKnobs& k) { return tk::db (k.master < .01f ? -80.f : (k.master - .5f) * 24.0f); }
void KittyProcessor::namEq (float* x, int n, const tk::AmpKnobs& k) {
    const float t = namBox.wantsBuiltIn() ? 0.0f : 1.0f; const float v[4] = { t * (k.bass - .5f) * 20, t * (k.mid - .5f) * 16, t * (k.treble - .5f) * 18, t * (k.presence - .5f) * 14 }; if (std::memcmp (v, nq, sizeof v) != 0) { std::memcpy (nq, v, sizeof v); nEq[0].ls (coreFs, 150, v[0]); nEq[1].peak (coreFs, 650, .7, v[1]); nEq[2].hs (coreFs, 2000, v[2]); nEq[3].hs (coreFs, 4200, v[3]); }
    if (v[0] == 0 && v[1] == 0 && v[2] == 0 && v[3] == 0) return; for (int i = 0; i < n; ++i) x[i] = nEq[3] (nEq[2] (nEq[1] (nEq[0] (x[i]))));
}
void KittyProcessor::processBlock (AudioBuffer<float>& buf, MidiBuffer& midi) {
    for (const auto m : midi) { const auto g = m.getMessage(); if (! g.isController()) continue; const int n = g.getControllerNumber(); const int lp = learn.exchange (-1); if (lp >= 0) { for (auto& c : cc) if (c == lp) c = -1; cc[(size_t) n] = lp; } const int t = cc[(size_t) n]; if (isPositiveAndBelow (t, getParameters().size())) getParameters()[t]->setValueNotifyingHost ((float) g.getControllerValue() / 127.f); } midi.clear();
    ScopedNoDenormals nd; const int total = buf.getNumSamples(), nIn = getTotalNumInputChannels(), nOut = getTotalNumOutputChannels(); if (total == 0) return;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) bpm = pos->getIsPlaying() ? pos->getBpm().orFallback (0.0) : 0.0;
    const int q = (int) P ("quality"); if (q != osNow) { osNow = q; amp.prepare (coreFs, q + 2); if (ampNow >= 0) amp.select (ampNow); }
    inG.t = Decibels::decibelsToGain (P ("input")); outG.t = Decibels::decibelsToGain (P ("output") - 6.f) /* 6 dB of built-in headroom so nothing slams the track */; hum.setAmount (jmin (1.f, P ("hum") * 3)); guard.setAmount (P ("hum")); gate.setKnob (P ("gate"));
    const int inch = (int) P ("inch"), ai = (int) P ("amp"); const bool aon = P ("ampon") > .5f; const float fade = P ("fade"), rm = P ("room"); cabMix.t = P ("cabon");
    tk::AmpKnobs k; k.gain = ap[0]->load(); k.bass = ap[1]->load(); k.mid = ap[2]->load(); k.treble = ap[3]->load(); k.presence = ap[4]->load(); k.depth = ap[5]->load(); k.master = ap[6]->load(); k.bright = ap[7]->load() > .5f; k.boost = ap[8]->load() > .5f; k.watts = P ("watts"); k.pre = P ("preboost") > .5f; k.tight = P ("tight"); k.chug = P ("chug"); k.clank = P ("clank"); djGate.setKnob (ai == tk::kDjent ? P ("agate") : 0.f);
    for (int s = 0; s < tk::kSlots; ++s) { float kn[8]; for (int i = 0; i < 8; ++i) kn[i] = slotP[s].v[2 + i]->load(); pedals[s].setTempo (P ("sync") > .5f ? (float) (bpm.load() > 30 ? bpm.load() : P ("click") > .5f ? P ("clickbpm") : 0.f) : 0.f); pedals[s].set (lateFx (s) ? -1 : (int) slotP[s].v[0]->load() - 1, slotP[s].v[1]->load() > .5f, kn); if (s < tk::kFront) { late[s].setTempo (P ("sync") > .5f ? (float) (bpm.load() > 30 ? bpm.load() : P ("click") > .5f ? P ("clickbpm") : 0.f) : 0.f); late[s].set (lateFx (s) ? (int) slotP[s].v[0]->load() - 1 : -1, slotP[s].v[1]->load() > .5f, kn); } }
    { const float rk[8] = { .10f, .06f, .5f, rm * rm * 1.1f, 0, 0, 0, 0 }; room.set (tk::pVerb, rm > .01f, rk); const float jk[8] = { .34f, k.depth, .5f, 0, 0, 0, 0, 0 }; jazz.set (tk::pChorus, ai == 17 && aon && k.depth > .02f, jk); }
    for (int m = 0; m < 2; ++m) { const float a = m == 0 ? std::cos (fade * MathConstants<float>::halfPi) : std::sin (fade * MathConstants<float>::halfPi); const float g = a * Decibels::decibelsToGain (micP[m][5]->load()) * (micP[m][7]->load() > .5f ? -1.f : 1.f), pn = (micP[m][6]->load() + 1) * .25f * MathConstants<float>::pi; gl[m].t = g * std::cos (pn) * 1.4142f; gr[m].t = g * std::sin (pn) * 1.4142f; }
    { const float l = P ("lowcut"), h = P ("highcut"); if (l != loCv) { loCv = l; for (auto& b : loC) b.hp (fs, l); } if (h != hiCv) { hiCv = h; for (auto& b : hiC) b.lp (fs, h); } }
    float pkI = 0, pkL = 0, pkR = 0, gmin = 0; double eOut = 0; bool clip = false;
    for (int st = 0; st < total;) {
        const int n = jmin (block, total - st); const float* a = buf.getReadPointer (0, st); const float* b = nIn > 1 ? buf.getReadPointer (1, st) : a; float* x = ma.data();
        for (int i = 0; i < n; ++i) { const float v = inch == 0 ? a[i] : inch == 1 ? b[i] : 0.5f * (a[i] + b[i]); x[i] = inHp (std::isfinite (v) ? v : 0.0f) * inG.next(); pkI = jmax (pkI, std::abs (x[i])); }
        guard.listen (x, gN.data(), n); hum.idle = guard.silent(); hum.process (x, n); guard.clean (x, gN.data(), n); { int w = tunW.load(); for (int i = 0; i < n; ++i) { tun[(size_t) w] = x[i]; w = (w + 1) & 8191; } tunW = w; }
        gate.detect (x, gPre.data(), gPost.data(), n); for (int i = 0; i < n; ++i) gPost[(size_t) i] *= gN[(size_t) i]; for (int i = 0; i < n; ++i) { x[i] *= gPre[(size_t) i]; const float av = std::abs (x[i]); env += (av - env) * (av > env ? 0.01f : 0.00012f); } gmin = jmax (gmin, gPost[(size_t) (n - 1)]);
        if (const int lf = listenLeft.load(); lf > 0) { float m = listenPk; for (int i = 0; i < n; ++i) m = jmax (m, std::abs (x[i]) / jmax (1e-6f, inG.v)); listenPk = m; const int k = lf - n; listenLeft = jmax (0, k); if (k <= 0) listenResult = m; }
        { const float ts = P ("tune"); tuneMix.t = ts != 0 ? 1.f : 0.f; if (ts != 0) tune.setSemis (ts); if (tuneMix.v > 1e-4f || ts != 0) { if (ts != airV) { airV = ts; air.hs (fs, 2600, ts < 0 ? -ts * .30f : 0.f); } for (int i = 0; i < n; ++i) { const float m = tuneMix.next(); x[i] = x[i] * (1 - m) + m * air (tune.process (x[i])); } } }
        // Gate shut and everything rung out: nothing downstream can make a sound, so skip the heavy work until you play again
        { float mx = 0; for (int i = 0; i < n; ++i) mx = jmax (mx, gPost[(size_t) i]); asleep = mx <= 0 ? asleep + n : 0; } const bool nap = asleep > (int) (fs * .45);
        if (nap) FloatVectorOperations::clear (x, n);
        if (! nap && ai == tk::kDjent) { djGate.detect (x, mbuf.data(), clean.data(), n); for (int i = 0; i < n; ++i) { x[i] *= mbuf[(size_t) i]; gPost[(size_t) i] *= clean[(size_t) i]; } }
        if (! nap) core (x, n, k, ai, aon);
        for (int i = 0; i < n; ++i) x[i] *= gPost[(size_t) i];
        float* L = tmp.getWritePointer (0); float* R = tmp.getWritePointer (1); std::copy (x, x + n, L); std::copy (x, x + n, R);
        for (int m = 0; m < 2; ++m) { float* c = m == 0 ? L : R; const bool unused = nap || cabMix.v < 1e-4f || (std::abs (gl[m].t) + std::abs (gr[m].t) < 1e-4f && std::abs (gl[m].v) + std::abs (gr[m].v) < 1e-4f); if (unused) { FloatVectorOperations::clear (c, n); if (! convIdle[m]) { convIdle[m] = true; conv[m].reset(); } continue; } convIdle[m] = false; dsp::AudioBlock<float> bl (&c, 1, (size_t) n); dsp::ProcessContextReplacing<float> cx (bl); conv[m].process (cx); }
        for (int i = 0; i < n; ++i) { const float ca = L[i], cb = R[i]; const float cm = cabMix.next(); float l = ca * gl[0].next() + cb * gl[1].next(), r = ca * gr[0].next() + cb * gr[1].next(); l = hiC[0] (loC[0] (l)); r = hiC[1] (loC[1] (r)); L[i] = l * cm + x[i] * (1 - cm); R[i] = r * cm + x[i] * (1 - cm); }
        { dblAmt.t = P ("double"); if (dblAmt.t > .005f || dblAmt.v > .001f) { // second take: its own drifting timing and pitch, panned against the first
            for (int i = 0; i < n; ++i) { const float a = dblAmt.next(), mono = .5f * (L[i] + R[i]); dblPh += 1.f / (float) fs; if (dblPh > .35f) { dblPh = 0; dblTo = Random::getSystemRandom().nextFloat(); dbl.setSemis ((Random::getSystemRandom().nextFloat() - .5f) * .11f); } dblT += (dblTo - dblT) * (float) (1.4 / fs); dblLine.push (dbl.process (mono)); const float w = dblLine.at ((float) fs * (.011f + .010f * dblT)); L[i] = L[i] * (1 - a * .12f) - w * a * .10f; R[i] = R[i] * (1 - a) + w * a * 1.06f; } } }
        room.process (L, R, n); jazz.process (L, R, n); for (int s = 0; s < tk::kFront; ++s) if (lateFx (s) || late[s].kind() >= 0) late[s].process (L, R, n); for (int s = tk::kFront; s < tk::kSlots; ++s) pedals[s].process (L, R, n);
        if (P ("eqon") > .5f) for (int b = 0; b < 9; ++b) { const float v = eqP[b]->load(); if (v != eqV[b]) { eqV[b] = v; for (auto& c : eqB) c[b].peak (fs, 62.5 * std::pow (2.0, b), 1.05, v); } if (std::abs (v) < .05f) continue; for (int i = 0; i < n; ++i) { L[i] = eqB[0][b] (L[i]); R[i] = eqB[1][b] (R[i]); } }
        float* o0 = buf.getWritePointer (0, st); float* o1 = nOut > 1 ? buf.getWritePointer (1, st) : nullptr;
        for (int i = 0; i < n; ++i) { const float g = outG.next(); float l = L[i] * g, r = R[i] * g; if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0; } if (o1 != nullptr) { o0[i] = l; o1[i] = r; } else o0[i] = 0.7071f * (l + r) * 0.7071f; pkL = jmax (pkL, std::abs (l)); pkR = jmax (pkR, std::abs (r)); eOut += l * l + r * r; if (std::abs (l) > 1.0f || std::abs (r) > 1.0f) clip = true; }
        st += n;
    }
    if (P ("click") > .5f) { const double inc = P ("clickbpm") / 60.0 / fs; for (int i = 0; i < total; ++i) { clickPh += inc; if (clickPh >= 1) { clickPh -= 1; clickEnv = 1; beatN = (beatN + 1) & 3; } if (clickEnv > .001f) { const float v = clickEnv * .22f * std::sin ((float) clickPh * (float) (60.0 / P ("clickbpm")) * 6.2832f * (beatN == 0 ? 1760.f : 1175.f)); clickEnv *= (float) std::exp (-1 / (fs * .012)); for (int c = 0; c < nOut; ++c) buf.addSample (c, i, v); } } }
    if (clip) clipped = true; const auto hold = [] (std::atomic<float>& a, float v) { if (v > a.load()) a = v; }; hold (inPeak, pkI); hold (outPeakL, pkL); hold (outPeakR, pkR); playEnv = env; gateOpen = gmin; humLock = guard.learned();
    const float rms = (float) std::sqrt (eOut / (2.0 * total)); heatEnv += (rms - heatEnv) * (1 - std::exp (-(float) total / (float) (fs * 0.35))); heat = heatEnv;
}
void KittyProcessor::timerCallback() {
    if (const float r = listenResult.exchange (-1.f); r >= 0 && r > .002f) setParam ("input", jlimit (-24.f, 24.f, Decibels::gainToDecibels (.45f / r)));
    for (int i = 0; i < 128; ++i) { const int t = cc[(size_t) i]; if (t != ccSaved[(size_t) i]) { ccSaved[(size_t) i] = t; if (isPositiveAndBelow (t, getParameters().size())) if (auto* w = dynamic_cast<AudioProcessorParameterWithID*> (getParameters()[t])) settings->setValue ("cc_" + String (i), w->paramID); } }
    if (const int v = guard.version.load(); v != noiseSaved) { noiseSaved = v; const auto d = guard.save(); if (! d.empty()) settings->setValue ("noise", MemoryBlock (d.data(), d.size() * 4).toBase64Encoding()); }
    refreshCab (false); fetchCaptures (false); namBox.collect(); const int a = (int) P ("amp"); const bool lite = P ("lite") > .5f; const auto f = captures[(size_t) a]; const String key = f.existsAsFile() ? String (a) + "|" + f.getFullPathName() + (lite ? "|l" : "|f") : String ("none");
    if (key != wantKey || (key != "none" && loadedKey.isEmpty() && pool.getNumJobs() == 0)) {
        wantKey = key; loadedKey = key; captureError = {};
        if (key == "none") { if (loadedAmp >= 0 || namBox.sounding()) namBox.offer (nullptr); loadedAmp = -1; loadedName = {}; }
        else { const double r = coreFs; const int b = (int) dry48.size(); auto al = alive; pool.addJob ([this, f, r, b, lite, a, key, al] { String err; auto u = NamBox::load (f, r, b, lite, err); auto* raw = u.release(); MessageManager::callAsync ([this, raw, err, a, key, al] { std::unique_ptr<NamBox::Unit> un (raw); if (! *al || key != wantKey) return; if (un == nullptr) { captureError = err; namBox.offer (nullptr); loadedAmp = -1; loadedName = {}; return; } loadedName = un->name; loadedAmp = a; un->amp = a; namBox.offer (std::move (un)); }); }); }
    }
    const int lat = coreLat + (int) std::lround (namBox.latency() * fs / coreFs); if (lat != latencyNow) { latencyNow = lat; setLatencySamples (lat); }
}
void KittyProcessor::setCapture (int a, const File& f) { captures[(size_t) a] = f; settings->setValue ("capture_" + String (a), f.getFullPathName()); settings->saveIfNeeded(); wantKey = {}; }
void KittyProcessor::setPedCaptures (int t, const StringArray& f) { if (! tk::Pedal::canLoad (t)) return; pedFiles[t] = f; const String k = "pedcap_" + String (t); if (f.isEmpty()) settings->removeValue (k); else settings->setValue (k, f.joinIntoString ("|")); settings->saveIfNeeded(); for (int s = 0; s < tk::kFront; ++s) if ((int) slotP[s].v[0]->load() - 1 == t) pedAsked[s] = 0; }
void KittyProcessor::clearCapture (int a) { captures[(size_t) a] = File(); settings->removeValue ("capture_" + String (a)); settings->saveIfNeeded(); captureError = {}; }
void KittyProcessor::setUserIR (int m, const File& f) { irs[(size_t) m] = f; }
void KittyProcessor::setParam (const String& id, float v) { if (auto* p = state.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); } }
void KittyProcessor::selectAmp (int n) { const int o = (int) P ("amp"); if (n == o) return; for (size_t i = 0; i < 9; ++i) ampMem[(size_t) o][i] = ap[i]->load(); setParam ("amp", (float) n); for (size_t i = 0; i < 9; ++i) setParam (ampIds[i], ampMem[(size_t) n][i]); }
int KittyProcessor::getNumPrograms() { return (int) presets::all().size(); } const String KittyProcessor::getProgramName (int i) { return isPositiveAndBelow (i, getNumPrograms()) ? String (presets::all()[(size_t) i].name) : String(); }
void KittyProcessor::setCurrentProgram (int i) { if (i != program || presetName == "Default") applyPreset (i); }
void KittyProcessor::applyPreset (int i) {
    if (! isPositiveAndBelow (i, getNumPrograms())) return; const auto& p = presets::all()[(size_t) i]; program = i; presetName = p.name;
    setParam ("amp", (float) p.amp); for (int k = 0; k < 9; ++k) setParam (ampIds[k], p.knobs[k]); setParam ("cab", (float) p.cab); setParam ("fade", p.fade); setParam ("room", p.room); setParam ("gate", p.gate); setParam ("output", p.out); setParam ("ampon", 1); setParam ("cabon", 1); for (auto* id : { "tight", "chug", "clank" }) setParam (id, .5f); setParam ("watts", 1.0f); setParam ("preboost", p.amp == tk::kIron ? 1.0f : 0.0f); if (p.amp == tk::kDjent) setParam ("agate", .5f); setParam ("tune", 0); setParam ("double", 0); for (int e = 0; e < 9; ++e) setParam ("eq" + String (e + 1), 0); setParam ("lowcut", p.low); setParam ("highcut", p.high);
    const auto& sp = gear::cabs()[(size_t) p.cab].speakers; for (int m = 0; m < 2; ++m) { const String q = m ? "b_" : "a_"; const auto& mc = p.mics[m]; const auto& s = sp[(size_t) (m == 0 ? 0 : jmin ((int) sp.size() - 1, 1))]; setParam (q + "mic", (float) mc.type); setParam (q + "x", s.x + s.rx * mc.r * 0.8f); setParam (q + "y", s.y + s.ry * mc.r * 0.6f); setParam (q + "dist", mc.dist); setParam (q + "angle", mc.angle); setParam (q + "level", 0); setParam (q + "pan", 0); setParam (q + "flip", 0); }
    int f = 0, b = tk::kFront; std::array<const presets::Ped*, tk::kSlots> at {}; for (auto& d : p.peds) { if ((d.type < tk::pCopy || d.type >= tk::pWhammy) && d.type != tk::pChorus) { if (f < tk::kFront) at[(size_t) f++] = &d; } else if (b < tk::kSlots) at[(size_t) b++] = &d; }
    for (int s = 0; s < tk::kSlots; ++s) { const String q = "s" + String (s + 1) + "_"; const auto* d = at[(size_t) s]; setParam (q + "type", d != nullptr ? (float) d->type + 1 : 0); setParam (q + "on", 1); for (int k = 0; k < 8; ++k) setParam (q + "k" + String (k + 1), d != nullptr && k < (int) d->k.size() ? d->k[(size_t) k] : .5f); }
}
void KittyProcessor::getStateInformation (MemoryBlock& mb) {
    auto t = state.copyState(); t.setProperty ("preset", presetName, nullptr); t.setProperty ("program", program, nullptr); for (int i = 0; i < tk::kAmps; ++i) if (captures[(size_t) i] != File()) t.setProperty ("cap" + String (i), captures[(size_t) i].getFullPathName(), nullptr); for (int i = 0; i < 2; ++i) if (irs[(size_t) i] != File()) t.setProperty ("ir" + String (i), irs[(size_t) i].getFullPathName(), nullptr);
    if (auto x = t.createXml()) copyXmlToBinary (*x, mb);
}
void KittyProcessor::setStateInformation (const void* d, int n) {
    if (auto x = getXmlFromBinary (d, n)) if (x->hasTagName (state.state.getType())) { auto t = ValueTree::fromXml (*x); presetName = t.getProperty ("preset", "Default"); program = t.getProperty ("program", 0); for (int i = 0; i < tk::kAmps; ++i) if (t.hasProperty ("cap" + String (i))) captures[(size_t) i] = File (t["cap" + String (i)].toString()); for (int i = 0; i < 2; ++i) irs[(size_t) i] = t.hasProperty ("ir" + String (i)) ? File (t["ir" + String (i)].toString()) : File(); state.replaceState (t); for (auto* a : getParameters()) if (auto* r = dynamic_cast<RangedAudioParameter*> (a)) if (auto* v = state.getRawParameterValue (r->paramID)) { const float n = r->convertTo0to1 (v->load()); if (std::abs (n - r->getValue()) > 1e-6f) r->setValueNotifyingHost (n); } }
}
int KittyProcessor::paramIndex (const String& id) const { if (auto* p = state.getParameter (id)) return p->getParameterIndex(); return -1; }
int KittyProcessor::ccFor (int p) const { for (int i = 0; i < 128; ++i) if (cc[(size_t) i] == p) return i; return -1; }
void KittyProcessor::forget (int p) { for (int i = 0; i < 128; ++i) if (cc[(size_t) i] == p) { cc[(size_t) i] = -1; settings->removeValue ("cc_" + String (i)); } }
void KittyProcessor::flipAB() { MemoryBlock now; getStateInformation (now); if (other.getSize() > 0) setStateInformation (other.getData(), (int) other.getSize()); other = now; onB = ! onB; }
void KittyProcessor::copyTunerAudio (std::vector<float>& v, double& r) { v.resize (4096); r = fs; const int w = tunW.load(); for (int i = 0; i < 4096; ++i) v[(size_t) i] = tun[(size_t) ((w - 4096 + i + 8192) & 8191)]; }
AudioProcessorEditor* KittyProcessor::createEditor() { return new KittyEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KittyProcessor(); }
