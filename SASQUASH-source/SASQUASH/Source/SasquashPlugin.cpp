// SASQUASH: drum bus plugin. Parameters, audio hook-up and window. Same controls, colours and layout as ROAR.
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_opengl/juce_opengl.h>
#include "BinaryData.h"
#include "Engine.h"
#include "Squatch.h"
#include "Presets.h"

using namespace juce;

//==============================================================================
struct Meters { std::atomic<float> inL { 0 }, inR { 0 }, outL { 0 }, outR { 0 }, gr { 0 }; std::atomic<uint32_t> beat { 0 }; };

class SquashProcessor : public AudioProcessor
{
public:
    AudioProcessorValueTreeState apvts; Meters meters; Ear ear;
    std::atomic<int> preset { 0 }, move { -1 }, listenLeft { 0 }, listenCount { 0 }; std::atomic<float> listenPeak { 0 }; float listenHits[512] {}; std::atomic<bool> half { false }, useGpu { true }; std::atomic<uint32> lastAudio { 0 };
    int uiWidth = 1120;

    SquashProcessor() : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo()).withOutput ("Output", AudioChannelSet::stereo())), apvts (*this, nullptr, "SASQUASH", layout())
    {
        for (const auto& m : map()) live.push_back ({ apvts.getRawParameterValue (m.id), m.index, m.scale });
        bypassParam = apvts.getParameter ("bypass");
    }

    struct Map { const char* id; int index; float scale; };
    static const std::vector<Map>& map()
    {
        using namespace sq;
        static const std::vector<Map> m { { "input", INPUT, 1 }, { "mode", MODE, 1 }, { "mix", MIX, .01f }, { "output", OUTPUT, 1 }, { "thump", THUMP, .01f }, { "sizzle", SIZZLE, .01f }, { "drive", DRIVE, 1 },
            { "s_thr", S_THR, 1 }, { "s_ratio", S_RATIO, 1 }, { "s_att", S_ATT, 1 }, { "s_rel", S_REL, 1 }, { "s_hpf", S_HPF, 1 }, { "s_make", S_MAKE, 1 },
            { "a_thr", A_THR, 1 }, { "a_ratio", A_RATIO, 1 }, { "a_att", A_ATT, 1 }, { "a_rel", A_REL, 1 }, { "a_knee", A_KNEE, 1 }, { "a_thrust", A_THRUST, 1 }, { "a_type", A_OLD, 1 }, { "a_make", A_MAKE, 1 },
            { "p_punchy", P_PUNCH, .01f }, { "p_classic", P_CLASSIC, .01f }, { "p_low", P_LOW, .01f }, { "p_high", P_HIGH, .01f }, { "p_trans", P_TRANS, .01f }, { "p_sat", P_SAT, .01f }, { "p_trim", P_MAKE, 1 },
            { "bypass", BYPASS, 1 }, { "match", MATCH, 1 } };
        return m;
    }

    static AudioProcessorValueTreeState::ParameterLayout layout()
    {
        AudioProcessorValueTreeState::ParameterLayout l; using Text = std::function<String (float, int)>;
        auto num = [&l] (const char* id, const String& name, float lo, float hi, float def, Text t, float mid = 0) { NormalisableRange<float> r (lo, hi, 0.f); if (mid > 0) r.setSkewForCentre (mid); l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes().withStringFromValueFunction (t))); };
        auto pick = [&l] (const char* id, const String& name, StringArray s, int def) { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, s, def)); };
        const Text pc = [] (float v, int) { return String (roundToInt (v)) + "%"; }, dB = [] (float v, int) { return (v > .04f ? "+" : "") + String (std::abs (v) < .05f ? 0.f : v, 1) + " dB"; };
        pick ("mode", "Mode", { "Swamp", "Stomp", "Pit" }, 0);
        num ("input", "Input", -18, 18, 0, dB); num ("mix", "Mix", 0, 100, 100, pc); num ("output", "Output", -24, 12, 0, dB); num ("thump", "Thump", 0, 100, 0, pc); num ("sizzle", "Sizzle", 0, 100, 0, pc); num ("drive", "Desk Drive", 0, 36, 0, dB);
        num ("s_thr", "Swamp Threshold", -40, 0, -22, dB); pick ("s_ratio", "Swamp Ratio", { "1.5:1", "2:1", "3:1", "4:1", "5:1", "10:1", "20:1", "X" }, 3); pick ("s_att", "Swamp Attack", { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "20 ms", "30 ms" }, 6); pick ("s_rel", "Swamp Release", { "0.1 s", "0.3 s", "0.4 s", "0.6 s", "0.8 s", "1.2 s", "AUTO" }, 6);
        num ("s_hpf", "Swamp Low Cut", 20, 300, 20, [] (float v, int) { return v < 21.5f ? String ("OFF") : String (roundToInt (v)) + " Hz"; }, 95); num ("s_make", "Swamp Makeup", 0, 18, 2, dB);
        num ("a_thr", "Stomp Threshold", -40, 0, -22, dB); pick ("a_ratio", "Stomp Ratio", { "1.5:1", "2:1", "3:1", "4:1", "6:1", "10:1", "LIMIT" }, 3); pick ("a_att", "Stomp Attack", { "0.03 ms", "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 5);
        num ("a_rel", "Stomp Release", .05f, 2, .1f, [] (float v, int) { return v < 1 ? String (roundToInt (v * 1000)) + " ms" : String (v, 2) + " s"; }, .35f); pick ("a_knee", "Stomp Knee", { "HARD", "MED", "SOFT" }, 1); pick ("a_thrust", "Stomp Thrust", { "NORM", "MED", "LOUD" }, 2); pick ("a_type", "Stomp Type", { "NEW", "OLD" }, 0); num ("a_make", "Stomp Makeup", 0, 18, 1.5f, dB);
        num ("p_punchy", "Pit Punchy", 0, 100, 40, pc); num ("p_classic", "Pit Classic", 0, 100, 30, pc); num ("p_low", "Pit Low", 0, 100, 30, pc); num ("p_high", "Pit High", 0, 100, 30, pc);
        num ("p_trans", "Pit Trans Shaper", -100, 100, 25, [] (float v, int) { return std::abs (v) < 1.f ? String ("OFF") : String (v > 0 ? "SNAP " : "CALM ") + String (roundToInt (std::abs (v))); }); num ("p_sat", "Pit Saturation", 0, 100, 25, pc); num ("p_trim", "Pit Trim", -12, 12, 0, dB);
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "match", 1 }, "Match Loudness", false)); l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
        return l;
    }

    void applyPreset (int i)
    {
        preset = i; const auto& pr = presets()[(size_t) i];
        for (auto* base : getParameters())
            if (auto* p = dynamic_cast<RangedAudioParameter*> (base))
            {
                const auto id = p->getParameterID(); if (id == "bypass" || id == "match" || (id == "input" && i != 0)) continue;              // a preset never undoes what LISTEN set
                float v = p->getDefaultValue(); for (auto& kv : pr.v) if (id == String (kv.first)) v = p->convertTo0to1 (kv.second);
                p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture();
            }
    }

    const String getName() const override { return "SASQUASH"; }
    bool acceptsMidi() const override { return false; } bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return .25; }
    int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; } void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; } void changeProgramName (int, const String&) override {}
    AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }
    bool isBusesLayoutSupported (const BusesLayout& b) const override
    {
        const auto i = b.getMainInputChannelSet(), o = b.getMainOutputChannelSet();
        return (i == AudioChannelSet::mono() || i == AudioChannelSet::stereo()) && (o == AudioChannelSet::stereo() || (o == AudioChannelSet::mono() && i == o));
    }
    void prepareToPlay (double rate, int maxBlock) override
    {
        for (const auto& q : live) engine->set (q.index, q.value->load() * q.scale);
        engine->prep (rate); setLatencySamples (engine->lat); spare.setSize (1, jmax (32, maxBlock));
        low[0].lp (200, .541, rate); low[1].lp (200, 1.307, rate); low[0].clear(); low[1].clear(); blockLen = jmax (1, roundToInt (rate * Ear::BLK)); blockAt = 0; loPk = hiPk = 0; fall = std::exp (-1.f / (float) (rate * .25));
    }
    void releaseResources() override {}
    void reset() override { engine->reset(); }

    void processBlock (AudioBuffer<float>& b, MidiBuffer&) override
    {
        ScopedNoDenormals nd; const int n = b.getNumSamples(), in = getMainBusNumInputChannels(), out = getMainBusNumOutputChannels(); if (n == 0 || out == 0) return;
        for (const auto& q : live) engine->set (q.index, q.value->load (std::memory_order_relaxed) * q.scale);                                  // cheap: unchanged values do nothing
        for (int at = 0; at < n;)
        {
            const int m = jmin (n - at, spare.getNumSamples()); float* l = b.getWritePointer (0) + at; float* r;
            if (out > 1) { r = b.getWritePointer (1) + at; if (in < 2) FloatVectorOperations::copy (r, l, m); } else { r = spare.getWritePointer (0); FloatVectorOperations::copy (r, l, m); }
            hear (l, r, m); level (meters.inL, l, m); level (meters.inR, r, m); engine->process (l, r, m); level (meters.outL, l, m); level (meters.outR, r, m);
            if (out == 1) for (int i = 0; i < m; ++i) l[i] = .5f * (l[i] + r[i]);
            at += m;
        }
        meters.gr = jmax (meters.gr.load (std::memory_order_relaxed), (float) engine->grOut); engine->grOut = 0; meters.beat.fetch_add (1, std::memory_order_relaxed); lastAudio.store (Time::getMillisecondCounter(), std::memory_order_relaxed);
    }
    void processBlockBypassed (AudioBuffer<float>& b, MidiBuffer& m) override { processBlock (b, m); }

    bool hasEditor() const override { return true; } AudioProcessorEditor* createEditor() override;
    void getStateInformation (MemoryBlock& d) override
    {
        auto t = apvts.copyState(); t.setProperty ("preset", preset.load(), nullptr); t.setProperty ("move", move.load(), nullptr); t.setProperty ("half", half.load(), nullptr); t.setProperty ("width", uiWidth, nullptr); t.setProperty ("gpu", useGpu.load(), nullptr);
        if (auto x = t.createXml()) copyXmlToBinary (*x, d);
    }
    void setStateInformation (const void* d, int n) override
    {
        if (auto x = getXmlFromBinary (d, n)) if (x->hasTagName (apvts.state.getType()))
        { auto t = ValueTree::fromXml (*x); preset = jlimit (0, (int) presets().size() - 1, (int) t.getProperty ("preset", 0)); move = jlimit (-1, Squatch::N_DANCE + Squatch::N_IDLE - 1, (int) t.getProperty ("move", -1)); half = (bool) t.getProperty ("half", false); useGpu = (bool) t.getProperty ("gpu", true); uiWidth = jlimit (672, 2240, (int) t.getProperty ("width", 1120)); apvts.replaceState (t); }
    }
    float typicalHit() const                                                    // three hits out of four are no louder than this. One stray rimshot does not fool it
    {
        const int n = listenCount.load(); float top = 0; for (int i = 0; i < n; ++i) top = jmax (top, listenHits[i]); std::vector<float> h; for (int i = 0; i < n; ++i) { const float v = listenHits[i]; if (v > top * .1f && (i == 0 || v >= listenHits[i - 1]) && (i == n - 1 || v > listenHits[i + 1])) h.push_back (v); }
        if (h.empty()) return jmax (top, listenPeak.load()); std::sort (h.begin(), h.end()); return h[(size_t) ((float) (h.size() - 1) * .75f)];
    }
    std::atomic<float>* value (const String& id) { return apvts.getRawParameterValue (id); }

private:
    struct Live { std::atomic<float>* value; int index; float scale; }; std::vector<Live> live; AudioProcessorParameter* bypassParam = nullptr; AudioBuffer<float> spare;
    std::unique_ptr<sq::Engine> engine { std::make_unique<sq::Engine>() }; sq::Biquad low[2]; int blockLen = 96, blockAt = 0; int slotAt = 0; float slotPk = 0, loPk = 0, hiPk = 0, fall = .9999f;
    void hear (const float* l, const float* r, int n)                            // the sasquatch's ears: low end under 200 Hz, before any processing
    {
        float top = 0; for (int i = 0; i < n; ++i)
        {
            const sq::V v = low[1] (low[0] (sq::V (l[i], r[i]))); loPk = jmax (loPk, (float) std::abs (v.a() + v.b()) * .5f); const float a = jmax (std::abs (l[i]), std::abs (r[i])); hiPk = jmax (hiPk, a); top = jmax (top, a);
            if (++blockAt >= blockLen) { ear.push (std::isfinite (loPk) ? loPk : 0.f, std::isfinite (hiPk) ? hiPk : 0.f); blockAt = 0; loPk = hiPk = 0; }
        }
        if (! std::isfinite (top)) { low[0].clear(); low[1].clear(); }
        if (const int left = listenLeft.load(); left > 0 && (top > .0003f || listenPeak.load() > 0)) { const float was = listenPeak.load(); listenPeak = jmax (was, top); if (was <= 0) { slotPk = 0; slotAt = 0; } slotPk = jmax (slotPk, top); slotAt += n; if (slotAt >= blockLen * 8) { const int c = listenCount.load(); if (c < 512) { listenHits[c] = slotPk; listenCount = c + 1; } slotAt = 0; slotPk = 0; } listenLeft = jmax (0, left - n); }          // starts counting at the first hit
    }
    void level (std::atomic<float>& m, const float* x, int n) { const auto r = FloatVectorOperations::findMinAndMax (x, n); const float p = jmax (-r.getStart(), r.getEnd()); m = jmax (p, m.load (std::memory_order_relaxed) * std::pow (fall, (float) n * 1.f)); }
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SquashProcessor)
};

//==============================================================================
namespace ui
{
    const Colour night { 0xff0b0710 }, plum { 0xff24101f }, magenta { 0xffa83a78 }, violet { 0xff7a68b8 }, mint { 0xff7dffc0 }, mintDim { 0xff4f8f78 }, bone { 0xffead9b4 }, ember { 0xffff8e54 }, dust { 0xffb9a9b8 };

    inline Typeface::Ptr face()
    {
        static Typeface::Ptr b = Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
        return b;
    }
    inline Font font (float h, bool = false, float kern = .06f) { return Font (FontOptions (face()).withHeight (h).withKerningFactor (kern)); }

    inline void glowPath (Graphics& g, const Path& p, Colour c, float w, float amount)
    {
        for (int i = 3; i >= 1; --i) { g.setColour (c.withAlpha (.10f * amount)); g.strokePath (p, PathStrokeType (w + (float) i * 3.2f, PathStrokeType::curved, PathStrokeType::rounded)); }
        g.setColour (c); g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
    }
    // a fang, root at (0,0), tip at (0,-len)
    inline Path fang (float len, float w, float bend = .18f)
    {
        Path p; p.startNewSubPath (-w * .5f, 0); p.quadraticTo (-w * .52f, -len * .55f, w * bend, -len); p.quadraticTo (w * .62f, -len * .5f, w * .5f, 0); p.quadraticTo (0, w * .28f, -w * .5f, 0); p.closeSubPath(); return p;
    }
    inline void boneFill (Graphics& g, const Path& p, bool lit)
    {
        auto b = p.getBounds(); g.setGradientFill (ColourGradient (Colour (0xfffff6dc), b.getX(), b.getCentreY(), Colour (0xffa57f55), b.getRight(), b.getCentreY(), false)); g.fillPath (p);
        g.setColour (lit ? mint.withAlpha (.9f) : Colours::black.withAlpha (.75f)); g.strokePath (p, PathStrokeType (1.f));
    }
}

//==============================================================================
// Art is unpacked once, the first time any window opens. Later windows open instantly.
static std::shared_ptr<const Squatch::Art> sharedArt()
{
    static const auto art = []
    {
        auto load = [] (const void* d, int n) { auto m = ImageFileFormat::loadFrom (d, (size_t) n).convertedToFormat (Image::ARGB); Squatch::Img o; o.w = m.getWidth(); o.h = m.getHeight(); o.px.resize ((size_t) (o.w * o.h)); const Image::BitmapData b (m, Image::BitmapData::readOnly); for (int y = 0; y < o.h; ++y) for (int x = 0; x < o.w; ++x) o.px[(size_t) (y * o.w + x)] = b.getPixelColour (x, y).getARGB(); return o; };
        return Squatch::makeArt (load (BinaryData::squatch_color_jpg, BinaryData::squatch_color_jpgSize), load (BinaryData::squatch_alpha_png, BinaryData::squatch_alpha_pngSize), load (BinaryData::swamp_jpg, BinaryData::swamp_jpgSize));
    }();
    return art;
}

// Holds the sasquatch. With a graphics card the window's renderer draws him and this does nothing but lend him out. Without one, it draws him itself on a low priority thread.
class SquatchView : public Component, private Thread, private AsyncUpdater
{
public:
    explicit SquatchView (SquashProcessor& pr) : Thread ("SASQUASH dancer"), proc (pr)
    {
        setInterceptsMouseClicks (false, false); sas.shuffle ((uint32_t) Time::getMillisecondCounter() * 2654435761u); sas.setArt (sharedArt()); settings();
        if (Time::getMillisecondCounter() - proc.lastAudio.load() < 400) sas.catchUp (proc.ear);                                                  // drums are playing: arrive already dancing
    }
    ~SquatchView() override { halt(); }
    void software (bool on) { if (on == isThreadRunning()) return; if (on) { setOpaque (true); px.resize ((size_t) (Squatch::W * Squatch::H)); draw (.001f); startThread (Priority::low); } else { halt(); setOpaque (false); } repaint(); }
    void paint (Graphics& g) override { if (! isThreadRunning()) return; wantedWidth = roundToInt ((float) getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor()); const ScopedLock sl (lock); g.setImageResamplingQuality (Graphics::mediumResamplingQuality); g.drawImage (im[front], getLocalBounds().toFloat()); }
    Squatch::View look() const { const ScopedLock sl (brain); return sas.view(); }
    void settings() { sas.wanted = proc.move.load(); sas.half = proc.half.load(); }
    std::atomic<bool> isShowingNow { true }; Squatch sas; CriticalSection brain;
private:
    SquashProcessor& proc; Image im[2]; std::vector<uint32_t> px; int front = 0; CriticalSection lock; std::atomic<int> wantedWidth { 1120 };
    void halt() { signalThreadShouldExit(); notify(); stopThread (2000); cancelPendingUpdate(); }
    void handleAsyncUpdate() override { repaint(); }
    void draw (float dt)
    {
        sas.setOutput (wantedWidth.load()); sas.render (px.data(), Squatch::W, dt); const int w = sas.width(), h = sas.height(), back = 1 - front; Image next; { const ScopedLock sl (lock); next = im[back]; }
        if (next.getWidth() != w) next = Image (Image::ARGB, w, h, false, SoftwareImageType());
        { Image::BitmapData b (next, Image::BitmapData::writeOnly); for (int y = 0; y < h; ++y) std::memcpy (b.getLinePointer (y), px.data() + (size_t) y * Squatch::W, (size_t) w * 4); }
        const ScopedLock sl (lock); im[back] = next; front = back;
    }
    void run() override
    {
        double last = Time::getMillisecondCounterHiRes(); float cost = 4;
        while (! threadShouldExit())
        {
            wait (100); if (threadShouldExit()) break;                           // woken by the screen's own refresh
            const double t = Time::getMillisecondCounterHiRes(), since = t - last; bool idle; { const ScopedLock sl (brain); idle = sas.resting(); }
            if (since < (idle ? 30. : jlimit (14., 31., cost * 2.4))) continue;  // 60 frames a second unless the machine really cannot
            last = t; const float dt = (float) jmin (.09, since * .001); if (! isShowingNow.load()) continue;
            settings(); { const ScopedLock sl (brain); sas.step (dt, proc.ear); } const double d0 = Time::getMillisecondCounterHiRes(); draw (dt); cost += ((float) (Time::getMillisecondCounterHiRes() - d0) - cost) * .1f; triggerAsyncUpdate();
        }
    }
    VBlankAttachment vblank { this, [this] { notify(); } };
};

//==============================================================================
class Knob : public Slider
{
public:
    enum Style { big, mini };
    Knob (SquashProcessor& p, const String& id, const String& labelText, Style st, const String& tip) : style (st), name (labelText)
    {
        setSliderStyle (RotaryHorizontalVerticalDrag); setTextBoxStyle (NoTextBox, true, 0, 0); setRotaryParameters (MathConstants<float>::pi * 1.24f, MathConstants<float>::pi * 2.76f, true);
        setTooltip (tip); setMouseDragSensitivity (230); setBufferedToImage (true); setTitle (labelText); setWantsKeyboardFocus (false);
        param = p.apvts.getParameter (id); att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, *this);
        setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue())); setVelocityModeParameters (.6, 1, .06, true, ModifierKeys::shiftModifier);
        bip = getMinimum() < 0;
    }
    bool dimmed = false;
    void mouseEnter (const MouseEvent& e) override { Slider::mouseEnter (e); over = true; repaint(); }
    void mouseExit (const MouseEvent& e) override { Slider::mouseExit (e); over = false; repaint(); }
    void startedDragging() override { held = true; repaint(); } void stoppedDragging() override { held = false; repaint(); }
    bool hitTest (int, int y) override { return y < getHeight(); }

    void paint (Graphics& g) override
    {
        const float lab = style == big ? 21.f : 16.f; auto b = getLocalBounds().toFloat(); auto text = b.removeFromBottom (lab);
        const float R = jmin (b.getWidth(), b.getHeight()) * .5f - (style == big ? 5.f : 4.f), cx = b.getCentreX(), cy = b.getCentreY(); const Point<float> c (cx, cy);
        const float t = (float) valueToProportionOfLength (getValue()), a0 = getRotaryParameters().startAngleRadians, a1 = getRotaryParameters().endAngleRadians, a = a0 + t * (a1 - a0), mid = (a0 + a1) * .5f;
        const float op = dimmed ? .45f : 1.f; const bool on = std::abs (bip ? t - .5f : t) > .003f;
        // ring
        Path bg; bg.addCentredArc (cx, cy, R, R, 0, a0, a1, true); g.setColour (Colours::black.withAlpha (.65f)); g.strokePath (bg, PathStrokeType (5.f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (ui::violet.withAlpha (.28f * op)); g.strokePath (bg, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        if (on) { Path arc; arc.addCentredArc (cx, cy, R, R, 0, bip ? jmin (mid, a) : a0, bip ? jmax (mid, a) : a, true); ui::glowPath (g, arc, ui::mint.withMultipliedAlpha (op), style == big ? 3.f : 2.4f, held ? 1.9f : 1.f); }
        // body: dark hide with a light rim
        const float r = R - (style == big ? 7.f : 5.5f); auto disc = Rectangle<float> (r * 2, r * 2).withCentre (c);
        g.setColour (Colours::black.withAlpha (.5f)); g.fillEllipse (disc.translated (0, 2.5f).expanded (1.5f));
        g.setGradientFill (ColourGradient (Colour (0xff4b2743), cx - r * .5f, cy - r, Colour (0xff120a16), cx + r * .3f, cy + r, false)); g.fillEllipse (disc);
        g.setGradientFill (ColourGradient (Colour (0xff2b1629), cx, cy - r * .7f, Colour (0xff1b0f1f), cx, cy + r * .8f, false)); g.fillEllipse (disc.reduced (r * .17f));
        g.setGradientFill (ColourGradient ((held || over ? ui::mint : Colour (0xffb98fc0)).withAlpha (.75f * op), cx, cy - r, Colours::transparentBlack, cx, cy + r * .5f, false)); g.drawEllipse (disc.reduced (.6f), 1.3f);
        // one bold pointer: a fang
        auto f = ui::fang (r * .84f, jmax (6.f, r * .30f), .1f); f.applyTransform (AffineTransform::translation (0, -r * .12f).rotated (a).translated (cx, cy));
        if (dimmed) { g.setColour (ui::dust.withAlpha (.5f)); g.fillPath (f); } else ui::boneFill (g, f, held);
        // name, or the value while touched
        const bool showV = over || held; g.setFont (ui::font (style == big ? 19.f : 14.5f, false, .09f));
        g.setColour (Colours::black.withAlpha (.8f)); auto s = showV ? param->getCurrentValueAsText() : name;
        g.drawText (s, text.translated (1, 1.2f), Justification::centred, false); g.setColour ((showV ? ui::mint : ui::bone).withMultipliedAlpha (op)); g.drawText (s, text, Justification::centred, false);
    }
private:
    Style style; String name; RangedAudioParameter* param; bool over = false, held = false, bip = false; std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

//==============================================================================
class Toggle : public Button
{
public:
    Toggle (SquashProcessor& p, const String& id, const String& t, const String& tip) : Button (t) { setClickingTogglesState (true); setTooltip (tip); att = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, id, *this); setWantsKeyboardFocus (false); }
    void paintButton (Graphics& g, bool over, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.f); const bool on = getToggleState();
        g.setColour (Colours::black.withAlpha (.6f)); g.fillRoundedRectangle (b, 4.f); if (on) { g.setColour (ui::mint.withAlpha (.22f)); g.fillRoundedRectangle (b, 4.f); }
        g.setColour (on ? ui::mint : ui::violet.withAlpha (over ? .9f : .5f)); g.drawRoundedRectangle (b, 4.f, 1.2f);
        g.setFont (ui::font (14.f, false, .1f)); g.setColour (on ? ui::mint : (over ? ui::bone : ui::dust)); g.drawText (getName(), b, Justification::centred, false);
    }
private:
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> att;
};

// pick one of several (Swamp / Stomp / Pit)
class Choice : public Component, public SettableTooltipClient
{
public:
    Choice (SquashProcessor& p, const String& id, bool vert, const String& tip, float textSize) : vertical (vert), size (textSize), param (*dynamic_cast<AudioParameterChoice*> (p.apvts.getParameter (id))),
        att (param, [this] (float v) { index = roundToInt (v); repaint(); }) { att.sendInitialUpdate(); setTooltip (tip); setTitle (param.getName (40)); }
    bool dimmed = false;
    void mouseDown (const MouseEvent& e) override { att.setValueAsCompleteGesture ((float) at (e)); }
    void mouseMove (const MouseEvent& e) override { hover = at (e); repaint(); } void mouseExit (const MouseEvent&) override { hover = -1; repaint(); }
    void paint (Graphics& g) override
    {
        const int n = param.choices.size(); g.setFont (ui::font (size, false, .08f));
        for (int i = 0; i < n; ++i)
        {
            auto b = (vertical ? Rectangle<float> (0, (float) getHeight() * (float) i / (float) n, (float) getWidth(), (float) getHeight() / (float) n) : Rectangle<float> ((float) getWidth() * (float) i / (float) n, 0, (float) getWidth() / (float) n, (float) getHeight())).reduced (1.f);
            const bool on = i == index; const float op = dimmed ? .45f : 1.f;
            g.setColour (Colours::black.withAlpha (.6f)); g.fillRoundedRectangle (b, 3.5f); if (on) { g.setColour (ui::mint.withAlpha (.2f * op)); g.fillRoundedRectangle (b, 3.5f); }
            g.setColour ((on ? ui::mint : ui::violet.withAlpha (i == hover ? .9f : .4f)).withMultipliedAlpha (op)); g.drawRoundedRectangle (b, 3.5f, on ? 1.3f : 1.f);
            g.setColour ((on ? ui::mint : (i == hover ? ui::bone : ui::dust)).withMultipliedAlpha (op)); g.drawText (param.choices[i].toUpperCase(), b, Justification::centred, false);
        }
    }
private:
    bool vertical; float size; int index = 0, hover = -1; AudioParameterChoice& param; ParameterAttachment att;
    int at (const MouseEvent& e) const { const int n = param.choices.size(); return jlimit (0, n - 1, vertical ? e.y * n / jmax (1, getHeight()) : e.x * n / jmax (1, getWidth())); }
};

class LevelBar : public Component
{
public:
    LevelBar (std::atomic<float>& a, std::atomic<float>& b, const char* t) : l (a), r (b), text (t) { setInterceptsMouseClicks (false, false); }
    bool gpu = false; static float conv (float v) { return jlimit (0.f, 1.f, 1.f + Decibels::gainToDecibels (v, -60.f) / 54.f); }
    void tick() { if (gpu) return; const float a = conv (l), b = conv (r); if (std::abs (a - x) + std::abs (b - y) > .004f) { x = a; y = b; repaint(); } }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat(); g.setFont (ui::font (12.f)); g.setColour (ui::dust); g.drawText (text, b.removeFromBottom (15), Justification::centred, false);
        for (int i = 0; i < (gpu ? 0 : 2); ++i)
        {
            auto c = Rectangle<float> (b.getCentreX() - 5.f + (float) i * 5.5f, b.getY(), 4.f, b.getHeight()); g.setColour (Colours::black.withAlpha (.65f)); g.fillRect (c); const float v = i ? y : x;
            if (v > 0) { g.setGradientFill (ColourGradient (v >= .999f ? ui::ember : ui::mint, c.getX(), c.getY(), Colour (0xff6b2a5c), c.getX(), c.getBottom(), false)); g.fillRect (c.withTop (c.getBottom() - c.getHeight() * v)); }
        }
    }
private:
    std::atomic<float>&l, &r; const char* text; float x = 0, y = 0;
};

//==============================================================================
struct SquashLook : LookAndFeel_V4
{
    SquashLook()
    {
        setColour (PopupMenu::backgroundColourId, Colour (0xff160c18)); setColour (PopupMenu::textColourId, ui::bone); setColour (PopupMenu::headerTextColourId, ui::mint); setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff4a2145)); setColour (PopupMenu::highlightedTextColourId, ui::mint);
        setColour (TooltipWindow::backgroundColourId, Colour (0xf0160c18)); setColour (TooltipWindow::textColourId, ui::bone); setColour (TooltipWindow::outlineColourId, ui::violet);
    }
    Font getPopupMenuFont() override { return ui::font (18.f, false, .03f); }
};

class PresetBox : public Button
{
public:
    explicit PresetBox (SquashProcessor& p) : Button ("Presets"), proc (p) { setTooltip ("Presets"); setWantsKeyboardFocus (false);
        onClick = [this] {
            PopupMenu m, sub; String folder; const auto& all = presets();
            for (int i = 0; i <= (int) all.size(); ++i)
            { if (i == (int) all.size() || folder != all[(size_t) i].folder) { if (folder.isNotEmpty()) m.addSubMenu (folder, sub); sub = {}; if (i == (int) all.size()) break; folder = all[(size_t) i].folder; } (folder.isEmpty() ? m : sub).addItem (i + 1, all[(size_t) i].name, true, proc.preset == i); }
            m.setLookAndFeel (&getLookAndFeel()); SafePointer<PresetBox> safe (this);
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()), [safe] (int r) { if (safe && r > 0) { safe->proc.applyPreset (r - 1); safe->repaint(); } }); }; }
    void paintButton (Graphics& g, bool over, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.f); g.setColour (Colours::black.withAlpha (.65f)); g.fillRoundedRectangle (b, 4.f); g.setColour (over ? ui::mint : ui::violet.withAlpha (.6f)); g.drawRoundedRectangle (b, 4.f, 1.2f);
        g.setFont (ui::font (17.f, false, .04f)); g.setColour (ui::bone); g.drawText (presets()[(size_t) proc.preset.load()].name, b.reduced (10, 0), Justification::centredLeft, true);
        Path a; a.addTriangle (b.getRight() - 17, b.getCentreY() - 3, b.getRight() - 7, b.getCentreY() - 3, b.getRight() - 12, b.getCentreY() + 3); g.setColour (ui::mint); g.fillPath (a);
    }
private:
    SquashProcessor& proc;
};

//==============================================================================
// What he hears, scrolling past: all the drums in violet, the low end he dances to in front, a fang for every hit, a dot for every beat.
class Timeline : public Component, public SettableTooltipClient
{
public:
    Timeline() { setTooltip ("The last four seconds of drums. The bright part is the low end he dances to, the fangs are the hits he felt, and the dots are his beat."); }
    bool gpu = false; void show (const Squatch::View& v) { const bool words = v.move != q.move || v.dancing != q.dancing || v.halved != q.halved || roundToInt (v.bpm) != roundToInt (q.bpm); q = v; if (! gpu) repaint(); else if (words) repaint (0, 0, getWidth(), 22); }
    static void frame (Graphics& g, Rectangle<float> b) { g.setColour (Colours::black.withAlpha (.62f)); g.fillRoundedRectangle (b, 4.f); g.setColour (ui::violet.withAlpha (.45f)); g.drawRoundedRectangle (b.reduced (.5f), 4.f, 1.f); }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat(); auto put = [&] (const String& s, Rectangle<float> r, Colour c, Justification j) { g.setColour (Colours::black.withAlpha (.85f)); g.drawText (s, r.translated (1.2f, 1.5f), j, false); g.setColour (c); g.drawText (s, r, j, false); };
        auto top = b.removeFromTop (20).reduced (4, 0); g.setFont (ui::font (17.f, false, .05f)); put (q.move >= 0 ? String (Squatch::MOVES[q.move].name).toUpperCase() : String ("WAITING FOR DRUMS"), top, q.move >= 0 ? ui::bone : ui::dust, Justification::centredLeft);
        if (q.dancing) put (String (roundToInt (q.bpm)) + " BPM" + (q.halved ? ", HALF TIME" : ""), top, ui::mint, Justification::centredRight);
        if (gpu) return; b.removeFromTop (2); frame (g, b);
        auto in = b.reduced (5, 3); const float base = in.getBottom() - 7, hgt = base - in.getY() - 6, dx = in.getWidth() / (float) Squatch::View::COLS; auto shape = [&] (const float* v) { Path p; p.startNewSubPath (in.getX(), base); for (int i = 0; i < Squatch::View::COLS; ++i) p.lineTo (in.getX() + ((float) i + .5f) * dx, base - jmax (v[i], i > 0 ? v[i - 1] * .8f : 0.f) * hgt); p.lineTo (in.getRight(), base); p.closeSubPath(); return p; };
        g.setColour (ui::violet.withAlpha (.42f)); g.fillPath (shape (q.all)); auto lo = shape (q.low); g.setGradientFill (ColourGradient (ui::mint, 0, in.getY() + 4, Colour (0xff6b2a5c), 0, base, false)); g.fillPath (lo);
        for (int i = 0; i < q.nm; ++i) { auto f = ui::fang (12.f, 8.f, .05f); const float x = in.getX() + q.marks[i] * in.getWidth(); g.setColour (ui::bone.withAlpha (.22f)); g.fillRect (x - .5f, in.getY() + 10, 1.f, base - in.getY() - 10); f.applyTransform (AffineTransform::rotation (MathConstants<float>::pi).translated (x, in.getY() + 1)); ui::boneFill (g, f, false); }
        g.setColour (ui::dust.withAlpha (.35f)); g.fillRect (in.getX(), base, in.getWidth(), 1.f); g.setColour (ui::mint); for (int i = 0; i < q.nt; ++i) g.fillEllipse (Rectangle<float> (4.5f, 4.5f).withCentre ({ in.getX() + jmin (1.f, q.ticks[i]) * in.getWidth(), base + 4.5f }));
    }
private:
    Squatch::View q;
};

//==============================================================================
// Gain reduction, swamp style: a cattail leans across a root arch. Fireflies light up as it passes them, the water glows, and something surfaces when you really lean on it.
class SwampMeter : public Component, public SettableTooltipClient
{
public:
    struct State                                                                 // the needle's spring, the held number, and whatever lives in the water
    {
        float pos = 0, vel = 0, hold = 0, eyes = 0, t = 0;
        void step (float gr, float dt)
        {
            for (int i = 0; i < 2; ++i) { const float w0 = gr > pos ? 30.f : 9.f; vel += ((gr - pos) * w0 * w0 - 2 * .82f * w0 * vel) * dt * .5f; pos = jmax (0.f, pos + vel * dt * .5f); } if (gr <= 0 && pos < .02f && std::abs (vel) < .05f) pos = vel = 0;
            const float e = pos > 12 ? 1.f : 0.f; eyes += (e - eyes) * (1 - std::exp (-dt / (e > eyes ? .25f : .9f))); if (eyes < .01f) eyes = 0; hold = pos > hold ? pos : hold + (pos - hold) * (1 - std::exp (-dt / .35f)); t += dt * (pos > 0 || eyes > 0 ? 1.f : 0.f);
        }
    };
    bool gpu = false;
    SwampMeter() { setTooltip ("Gain reduction. The cattail leans left as the drums get squeezed, and each firefly it passes lights up. Past 12 dB, something in the water wakes up."); }
    void feed (float gr, float dt) { st.step (gr, dt); if (st.pos > 0 || st.eyes > 0 || shown > 0) repaint(); shown = st.pos + st.eyes; }
    void resized() override { still = {}; }
    void paint (Graphics& g) override
    {
        if (gpu) return; const float pos = st.pos, vel = st.vel, hold = st.hold, eyes = st.eyes, t = st.t; const float s = (float) getWidth() / 440.f; const auto scale = jmax (1.f, g.getInternalContext().getPhysicalPixelScaleFactor()); if (still.isNull() || stillScale != scale) { stillScale = scale; still = Image (Image::RGB, roundToInt ((float) getWidth() * scale), roundToInt ((float) getHeight() * scale), true); Graphics q (still); q.addTransform (AffineTransform::scale (scale * s)); backdrop (q); }
        g.drawImage (still, getLocalBounds().toFloat()); g.addTransform (AffineTransform::scale (s)); const float lit = jlimit (0.f, 1.f, pos / 14);
        // water answers the squeeze
        g.setGradientFill (ColourGradient (ui::mint.withAlpha (.05f + .34f * lit), 220, 104, ui::mint.withAlpha (0.f), 220 + 190, 104, true)); g.fillRect (0.f, 92.f, 440.f, 26.f);
        for (int i = 0; i < 3; ++i) { const float f = std::fmod (t * .55f + (float) i / 3, 1.f); g.setColour (ui::mint.withAlpha ((1 - f) * .5f * lit)); g.drawEllipse (Rectangle<float> (30 + 200 * f, 4 + 15 * f).withCentre ({ 220, 103 }), 1.f); }
        for (int i = 0; i < 15; ++i) { const float m = (float) i * 1.5f, lit1 = hold > .05f ? jlimit (0.f, 1.f, (hold - m) * .9f + .35f) : 0.f, fl = .84f + .16f * std::sin (t * (5.f + (float) (i % 4)) + (float) i * 2.1f); firefly (g, at (m, i % 2 ? 99.f : 84.f) + Point<float> (std::sin (t * 1.3f + (float) i * 1.7f) * 2.2f, std::cos (t * 1.7f + (float) i * 2.3f) * 1.8f), lit1 * fl, i % 2 ? .75f : 1.f, t * 34.f + (float) i); }
        if (eyes > 0) for (float e : { -1.f, 1.f }) { const Point<float> c (172 + e * 9, 103 - eyes * 5); g.setColour (ui::night); g.fillEllipse (Rectangle<float> (17, 12).withCentre (c.translated (0, 2))); g.setGradientFill (ColourGradient (ui::mint.withAlpha (.5f * eyes), c, ui::mint.withAlpha (0.f), c.translated (13, 0), true)); g.fillEllipse (Rectangle<float> (26, 26).withCentre (c)); g.setColour (Colour (0xffd9ffee).withAlpha (eyes)); g.fillEllipse (Rectangle<float> (7.5f, 5.5f * eyes).withCentre (c)); g.setColour (ui::night); g.fillRect (Rectangle<float> (1.4f, 5.f * eyes).withCentre (c)); }
        // the cattail
        const auto tip = at (pos, 74), root = Point<float> (220, 106); const float lag = jlimit (-16.f, 16.f, vel * .10f); const auto mid = root + (tip - root) * .55f + Point<float> (lag, 0.f); Path stem; stem.startNewSubPath (root); stem.quadraticTo (mid, tip); g.setColour (Colours::black.withAlpha (.5f)); g.strokePath (stem, PathStrokeType (4.f), AffineTransform::translation (1.5f, 2.f));
        ui::glowPath (g, stem, lit > .02f ? ui::mintDim.interpolatedWith (ui::mint, lit) : ui::mintDim, 2.2f, lit * 1.5f); const auto d = tip - mid; const float a = std::atan2 (d.x, -d.y); const auto h0 = tip - Point<float> (std::sin (a), -std::cos (a)) * 15.f; Path head; head.addRoundedRectangle (-4.3f, -25.f, 8.6f, 25.f, 4.3f); head.applyTransform (AffineTransform::rotation (a).translated (h0)); ui::boneFill (g, head, lit > .5f); Path spike; spike.addRoundedRectangle (-.9f, -33.f, 1.8f, 9.f, .9f); g.setColour (ui::bone); g.fillPath (spike, AffineTransform::rotation (a).translated (h0));
        for (int i = 0; i < 2; ++i) { Path leaf; const float k = i ? 1.f : -1.f; leaf.startNewSubPath (220, 107); leaf.quadraticTo (220 + k * 7, 84, 220 + k * (20 + lag * .3f), 74); leaf.quadraticTo (220 + k * 11, 92, 220, 107); g.setColour (Colour (0xff3d5f52)); g.fillPath (leaf); }
        g.setFont (ui::font (20.f, false, .04f)); auto put = [&] (const String& q, Rectangle<float> r, Colour c, Justification j) { g.setColour (Colours::black.withAlpha (.85f)); g.drawText (q, r.translated (1.2f, 1.5f), j, false); g.setColour (c); g.drawText (q, r, j, false); };
        put (hold > .05f ? "-" + String (hold, 1) + " dB" : "0.0 dB", { 330, 94, 100, 20 }, hold > .05f ? ui::mint : ui::dust, Justification::centredRight); g.setFont (ui::font (12.f, false, .10f)); put ("GAIN REDUCTION", { 10, 97, 130, 16 }, ui::dust, Justification::centredLeft);
    }
private:
    State st; float shown = 1, stillScale = 0; Image still;
public:
    // Equal steps of gain reduction are equal distances along the arch: 3 dB looks the same everywhere.
    static Point<float> at (float gr, float r)
    {
        static const std::array<float, 129> even = [] { std::array<float, 129> a {}; auto p = [] (float q) { const float n = (62.f - 124.f * q) * MathConstants<float>::pi / 180.f; return Point<float> (std::sin (n) * 1.95f, -std::cos (n)); }; float len[513] {}; for (int k = 1; k <= 512; ++k) len[k] = len[k - 1] + p ((float) k / 512).getDistanceFrom (p ((float) (k - 1) / 512)); int k = 0; for (int q = 0; q <= 128; ++q) { while (k < 512 && len[k] < len[512] * (float) q / 128) ++k; a[(size_t) q] = (float) k / 512; } return a; }();
        const float f = jlimit (0.f, 1.f, gr / 21.f) * 127.99f; const int i = (int) f; const float q = even[(size_t) i] + (even[(size_t) i + 1] - even[(size_t) i]) * (f - (float) i), a = (62.f - 124.f * q) * MathConstants<float>::pi / 180.f; return { 220 + std::sin (a) * r * 1.95f, 108 - std::cos (a) * r };
    }
    static void firefly (Graphics& g, Point<float> p, float lit, float k, float flap)
    {
        if (lit > .02f) { g.setGradientFill (ColourGradient (ui::mint.withAlpha (.55f * lit), p, ui::mint.withAlpha (0.f), p.translated (21 * k, 0), true)); g.fillEllipse (Rectangle<float> (42 * k, 42 * k).withCentre (p)); g.setGradientFill (ColourGradient (Colour (0xffc8ffe6).withAlpha (.9f * lit), p, ui::mint.withAlpha (0.f), p.translated (8 * k, 0), true)); g.fillEllipse (Rectangle<float> (16 * k, 16 * k).withCentre (p)); }
        k *= 1.25f;
        const float w = (4.2f + 1.1f * std::sin (flap)) * k; for (float s : { -1.f, 1.f }) { Path wing; wing.addEllipse (-w * .5f, -1.3f * k, w, 2.6f * k); wing.applyTransform (AffineTransform::rotation (s * .6f).translated (p.x + s * 2.3f * k, p.y - 2.4f * k)); g.setColour (ui::dust.withAlpha (.28f + .35f * lit)); g.fillPath (wing); }
        g.setColour (Colour (0xff1a0d18)); g.fillEllipse (Rectangle<float> (2.6f * k, 3.4f * k).withCentre (p.translated (0, -2.2f * k))); const auto tail = Rectangle<float> (3.6f * k, 4.6f * k).withCentre (p.translated (0, .9f * k)); g.setColour (Colour (0xff55406a).interpolatedWith (Colour (0xffe4fff3), lit)); g.fillEllipse (tail); if (lit > .3f) { g.setColour (Colours::white.withAlpha (lit * .8f)); g.fillEllipse (tail.reduced (1.1f * k)); }
    }
    static void backdrop (Graphics& g)
    {
        g.setGradientFill (ColourGradient (Colour (0xff12080f), 0, 0, Colour (0xff3a1631), 0, 92, false)); g.fillAll(); g.setGradientFill (ColourGradient (ui::magenta.withAlpha (.36f), 220, 84, ui::magenta.withAlpha (0.f), 220 + 190, 84, true)); g.fillRect (0, 0, 440, 118);
        Random r (41); for (int i = 0; i < 9; ++i) { const float x = (float) i * 55 + r.nextFloat() * 26 - 10, w = 5 + r.nextFloat() * 9; Path p; p.startNewSubPath (x - w, 96); p.quadraticTo (x - w * .25f, 70, x - w * .3f + (r.nextFloat() - .5f) * 12, -4); p.lineTo (x + w * .35f + (r.nextFloat() - .5f) * 12, -4); p.quadraticTo (x + w * .3f, 70, x + w * 1.1f, 96); p.closeSubPath(); g.setColour (Colour (0xff160a15).withAlpha (.75f)); g.fillPath (p); }   // far trees
        for (int i = 0; i < 7; ++i) { const Point<float> c (r.nextFloat() * 440, 70 + r.nextFloat() * 22); const float w = 60 + r.nextFloat() * 70; g.setGradientFill (ColourGradient (Colour (0xff8a92b8).withAlpha (.13f), c, Colour (0xff8a92b8).withAlpha (0.f), c.translated (w, 0), true)); g.saveState(); g.addTransform (AffineTransform::scale (1.f, .22f, c.x, c.y)); g.fillEllipse (Rectangle<float> (w * 2, w * 2).withCentre (c)); g.restoreState(); }
        g.setGradientFill (ColourGradient (Colour (0xff20222e), 0, 92, Colour (0xff0a0710), 0, 118, false)); g.fillRect (0, 92, 440, 26); for (int i = 0; i < 26; ++i) { const float x = r.nextFloat() * 440, y = 95 + r.nextFloat() * 21, w = 10 + r.nextFloat() * 34; g.setColour ((r.nextBool() ? ui::violet : ui::mintDim).withAlpha (.10f + r.nextFloat() * .18f)); g.fillRoundedRectangle (x, y, w, 1.f, .5f); }
        // root arch, built from overlapping tapered strands
        for (int k = 0; k < 5; ++k)
        {
            Path p; const float off = ((float) k - 2) * 1.7f, ph = (float) k * 1.3f; for (int i = 0; i <= 60; ++i) { const float q = (float) i / 60, a = (76 - 152 * q) * MathConstants<float>::pi / 180.f, rr = 92 + off + 2.2f * std::sin (q * 21 + ph) + 1.3f * std::sin (q * 47 + ph * 2); const Point<float> c (220 + std::sin (a) * rr * 1.95f, 108 - std::cos (a) * rr); if (i == 0) p.startNewSubPath (c); else p.lineTo (c); }
            g.setColour (Colours::black.withAlpha (.55f)); g.strokePath (p, PathStrokeType (4.6f, PathStrokeType::curved, PathStrokeType::rounded)); g.setColour (Colour (0xff5b3350).interpolatedWith (Colour (0xff2c1729), (float) k / 5)); g.strokePath (p, PathStrokeType (2.8f, PathStrokeType::curved, PathStrokeType::rounded)); g.setColour (ui::mint.withAlpha (.20f)); g.strokePath (p, PathStrokeType (.7f), AffineTransform::translation (-.3f, -1.3f));
        }
        for (int i = 0; i < 20; ++i)                                             // hanging moss
        { const float q = .05f + .9f * ((float) i + r.nextFloat() * .6f) / 20, a = (76 - 152 * q) * MathConstants<float>::pi / 180.f; const Point<float> c (220 + std::sin (a) * 90 * 1.95f, 108 - std::cos (a) * 90); if (c.y > 78) continue; for (int j = 0; j < 3; ++j) { Path m; const float ln = 5 + r.nextFloat() * 9, sx = c.x + (float) (j - 1) * 2; m.startNewSubPath (sx, c.y + 1); m.quadraticTo (sx + (r.nextFloat() - .5f) * 5, c.y + ln * .6f, sx + (r.nextFloat() - .5f) * 4, c.y + ln); g.setColour (Colour (0xff4f7a63).withAlpha (.65f)); g.strokePath (m, PathStrokeType (1.f)); } }
        g.setFont (ui::font (12.5f, false, .02f)); for (float m : { 0.f, 3.f, 6.f, 9.f, 12.f, 15.f, 18.f, 21.f }) { const auto p = at (m, 62); g.setColour (Colours::black.withAlpha (.8f)); g.drawText (String ((int) m), Rectangle<float> (24, 14).withCentre (p.translated (1, 1)), Justification::centred, false); g.setColour (ui::bone.withAlpha (.9f)); g.drawText (String ((int) m), Rectangle<float> (24, 14).withCentre (p), Justification::centred, false); }
    }
};

//==============================================================================
// Everything that moves, drawn by the graphics card at the monitor's own refresh rate: him, the swamp, the timeline, the meter and the level bars.
// It never waits for the DAW's interface or the audio, and the knobs are only redrawn when they change.
class GpuStage : public OpenGLRenderer
{
public:
    static constexpr float W = 1120, H = 760, ART = 630;
    GpuStage (SquashProcessor& p, SquatchView& v) : proc (p), view (v) { context.setRenderer (this); context.setContinuousRepainting (true); bake(); }
    ~GpuStage() override { stop(); }
    void start (Component& c) { frames = 0; broken = false; context.attachTo (c); } void stop() { context.detach(); } bool running() const { return context.isAttached(); }
    void showing (bool on) { if (on != seen) { seen = on; context.setContinuousRepainting (on); } }
    std::atomic<int> frames { 0 }; std::atomic<bool> broken { false };

    void newOpenGLContextCreated() override
    {
        using namespace juce::gl;
        const char* vs = "attribute vec2 p; attribute vec2 t; attribute vec4 c; varying vec2 T; varying vec4 C; uniform vec2 size; void main() { T = t; C = c; gl_Position = vec4 (p.x * size.x - 1.0, 1.0 - p.y * size.y, 0.0, 1.0); }";
        const char* fs = "varying vec2 T; varying vec4 C; uniform sampler2D s; void main() { gl_FragColor = texture2D (s, T) * C; }";
        const char* fb = "varying vec2 T; varying vec4 C; uniform sampler2D s; uniform float tm; uniform float en; void main() { vec2 u = T; float w = smoothstep (0.74, 0.95, u.y); u.x += sin (u.y * 210.0 - tm * 3.0) * (0.0009 + en * 0.0035) * w; u.y += sin (T.x * 46.0 + tm * 2.2) * (0.0008 + en * 0.0022) * w; float mist = smoothstep (0.45, 0.62, T.y) * (1.0 - smoothstep (0.70, 0.80, T.y)); u.x += sin (T.y * 17.0 + tm * 0.35) * 0.0022 * mist; gl_FragColor = vec4 (texture2D (s, u).rgb * C.r, 1.0); }";
        auto make = [this] (std::unique_ptr<OpenGLShaderProgram>& o, const char* v, const char* f) { o = std::make_unique<OpenGLShaderProgram> (context); if (! (o->addVertexShader (OpenGLHelpers::translateVertexShaderToV3 (v)) && o->addFragmentShader (OpenGLHelpers::translateFragmentShaderToV3 (f)) && o->link())) { o = nullptr; broken = true; } };
        if (OpenGLShaderProgram::getLanguageVersion() < 1.1) { broken = true; return; } make (sprites, vs, fs); make (swamp, vs, fb); if (broken) return;
        const auto& a = view.sas.pictures(); atlas = texture (a.aw, a.ah, a.atlas.data(), true); back = texture (Squatch::W, Squatch::H, a.bg.data(), false); { const Image::BitmapData b (hud, Image::BitmapData::readOnly); std::vector<uint32_t> q ((size_t) (b.width * b.height)); for (int y = 0; y < b.height; ++y) std::memcpy (q.data() + (size_t) (y * b.width), b.getLinePointer (y), (size_t) b.width * 4); hudTex = texture (b.width, b.height, q.data(), true); }
        glGenBuffers (1, &vbo); if (glGenVertexArrays != nullptr) glGenVertexArrays (1, &vao); last = Time::getMillisecondCounterHiRes();
    }
    void openGLContextClosing() override { using namespace juce::gl; sprites = nullptr; swamp = nullptr; for (auto* t : { &atlas, &back, &hudTex }) { if (*t) glDeleteTextures (1, t); *t = 0; } if (vbo) glDeleteBuffers (1, &vbo); if (vao) glDeleteVertexArrays (1, &vao); vbo = vao = 0; }

    void renderOpenGL() override
    {
        using namespace juce::gl; if (broken || sprites == nullptr) return;
        double now = Time::getMillisecondCounterHiRes(); const double gap = now - last; rushed = gap < 3.5 ? jmin (rushed + 1, 400) : jmax (0, rushed - 2); if (rushed > 60) { const int ms = (int) (15.5 - gap); if (ms > 0) Thread::sleep (ms); now = Time::getMillisecondCounterHiRes(); }      // vsync switched off in the driver: do not run wild
        const float dt = (float) jlimit (.0005, .09, (now - last) * .001); last = now; Squatch::View v; float en, cy, cz, tm;
        { const ScopedLock sl (view.brain); auto& q = view.sas; view.settings(); q.step (dt, proc.ear); q.build (tris, dt); v = q.view(); en = q.energy(); cy = q.cameraY(); cz = q.cameraZ(); tm = q.time(); }
        interfaceParts (v, dt);
        GLint port[4] {}; glGetIntegerv (GL_VIEWPORT, port); const int pw = port[2], ph = port[3]; glDisable (GL_DEPTH_TEST); glDisable (GL_SCISSOR_TEST); glClearColor (ui::night.getFloatRed(), ui::night.getFloatGreen(), ui::night.getFloatBlue(), 1); glClear (GL_COLOR_BUFFER_BIT);
        if (vao) glBindVertexArray (vao); glBindBuffer (GL_ARRAY_BUFFER, vbo); glActiveTexture (GL_TEXTURE0);
        const int cut = roundToInt ((float) ph * (H - ART) / H); glEnable (GL_SCISSOR_TEST); glScissor (0, cut, pw, ph - cut); const float sx = 2.f / (float) Squatch::W, sy = 2.f * ART / H / (float) Squatch::H;
        { const float g = (.88f + .20f * en) / .88f; auto c = [&] (float x, float y) { return GV { x, y, ((x - 672) / cz + 672) / (float) Squatch::W, ((y - 378) / cz + 378 + cy) / (float) Squatch::H, g, g, g, 1 }; }; const float w = (float) Squatch::W, h = (float) Squatch::H; const GV q[] { c (0, 0), c (w, 0), c (w, h), c (0, 0), c (w, h), c (0, h) };
          glDisable (GL_BLEND); swamp->use(); swamp->setUniform ("size", sx, sy); swamp->setUniform ("s", 0); swamp->setUniform ("tm", std::fmod (tm, 1256.637f)); swamp->setUniform ("en", en); glBindTexture (GL_TEXTURE_2D, back); send (*swamp, q, 6); }
        glEnable (GL_BLEND); glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA); sprites->use(); sprites->setUniform ("s", 0); sprites->setUniform ("size", sx, sy); glBindTexture (GL_TEXTURE_2D, atlas); send (*sprites, tris.data(), (int) tris.size());
        glDisable (GL_SCISSOR_TEST); sprites->setUniform ("size", 2.f / W, 2.f / H); glBindTexture (GL_TEXTURE_2D, hudTex); send (*sprites, parts.data(), (int) parts.size());
        glBindTexture (GL_TEXTURE_2D, 0); glBindBuffer (GL_ARRAY_BUFFER, 0); glUseProgram (0); ++frames;
    }

private:
    using GV = Squatch::GV; using R = Rectangle<float>; using P = Point<float>;
    SquashProcessor& proc; SquatchView& view; OpenGLContext context; std::unique_ptr<OpenGLShaderProgram> sprites, swamp; GLuint atlas = 0, back = 0, hudTex = 0, vbo = 0, vao = 0; std::vector<GV> tris, parts; double last = 0; int rushed = 0; bool seen = true;
    SwampMeter::State meter; float held = 0, sinceAudio = 9, lvl[4] {}; uint32_t seenBeat = 0;

    static GLuint texture (int w, int h, const uint32_t* px, bool mips)
    {
        using namespace juce::gl; GLuint t = 0; glGenTextures (1, &t); glBindTexture (GL_TEXTURE_2D, t); glPixelStorei (GL_UNPACK_ALIGNMENT, 4); glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, px); mips = mips && glGenerateMipmap != nullptr; if (mips) { glGenerateMipmap (GL_TEXTURE_2D); glTexParameterf (GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, -.6f); }
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR); glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); while (glGetError() != GL_NO_ERROR) {} return t;
    }
    static void send (OpenGLShaderProgram& s, const GV* v, int n)
    {
        using namespace juce::gl; if (n <= 0) return; glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) ((size_t) n * sizeof (GV)), v, GL_STREAM_DRAW); const GLint a[] { glGetAttribLocation (s.getProgramID(), "p"), glGetAttribLocation (s.getProgramID(), "t"), glGetAttribLocation (s.getProgramID(), "c") }; const int size[] { 2, 2, 4 }, at[] { 0, 2, 4 };
        for (int i = 0; i < 3; ++i) if (a[i] >= 0) { glVertexAttribPointer ((GLuint) a[i], size[i], GL_FLOAT, GL_FALSE, sizeof (GV), (const void*) ((size_t) at[i] * sizeof (float))); glEnableVertexAttribArray ((GLuint) a[i]); } glDrawArrays (GL_TRIANGLES, 0, n); for (auto q : a) if (q >= 0) glDisableVertexAttribArray ((GLuint) q);
    }

    // ---- small parts, painted once at double size by the same code the software version uses
    Image hud; static constexpr int HW = 1280, HH = 560; enum { white, line, glow, lit, dark, headLit, headDim, leaves, eye, fang, dot, NCELL }; R cell[NCELL], dial, frame, glyph[16]; float adv[16] {}; static constexpr const char* CH = "0123456789.- dB";
    void bake()
    {
        hud = Image (Image::ARGB, HW, HH, true, SoftwareImageType()); Graphics g (hud); auto at = [&] (R px, std::function<void()> f) { g.saveState(); g.reduceClipRegion (px.toNearestInt()); g.addTransform (AffineTransform::scale (2.f).translated (px.getX(), px.getY())); f(); g.restoreState(); };
        dial = { 0, 0, 864, 232 }; at (dial, [&] { g.addTransform (AffineTransform::scale (432.f / 440.f)); SwampMeter::backdrop (g); g.setFont (ui::font (12.f, false, .10f)); g.setColour (Colours::black.withAlpha (.85f)); g.drawText ("GAIN REDUCTION", R (11.2f, 98.5f, 130, 16), Justification::centredLeft, false); g.setColour (ui::dust); g.drawText ("GAIN REDUCTION", R (10, 97, 130, 16), Justification::centredLeft, false); });
        frame = { 0, 240, 1180, 112 }; at (frame, [&] { Timeline::frame (g, R (0, 0, 590, 56)); });
        auto put = [&] (int i, R px, std::function<void()> f) { cell[i] = px; at (px, f); };
        put (white, { 0, 360, 16, 16 }, [&] { g.fillAll (Colours::white); }); put (line, { 30, 360, 16, 32 }, [&] { g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.f), 0, 0, Colours::white, 0, 4, false)); g.fillRect (0, 0, 8, 8); g.setGradientFill (ColourGradient (Colours::white, 0, 12, Colours::white.withAlpha (0.f), 0, 16, false)); g.fillRect (0, 8, 8, 8); });
        put (glow, { 60, 360, 128, 128 }, [&] { g.setGradientFill (ColourGradient (Colours::white, 32, 32, Colours::white.withAlpha (0.f), 64, 32, true)); g.fillAll(); });
        put (lit, { 200, 360, 96, 96 }, [&] { SwampMeter::firefly (g, { 24, 24 }, 1, 1, 1); }); put (dark, { 308, 360, 96, 96 }, [&] { SwampMeter::firefly (g, { 24, 24 }, 0, 1, 1); });
        auto head = [&] (bool on) { Path h; h.addRoundedRectangle (3.7f, 12.f, 8.6f, 25.f, 4.3f); ui::boneFill (g, h, on); g.setColour (ui::bone); g.fillRoundedRectangle (7.1f, 4.f, 1.8f, 9.f, .9f); }; put (headLit, { 416, 360, 32, 84 }, [&] { head (true); }); put (headDim, { 456, 360, 32, 84 }, [&] { head (false); });
        put (leaves, { 500, 360, 96, 80 }, [&] { for (float k : { -1.f, 1.f }) { Path l; l.startNewSubPath (24, 37); l.quadraticTo (24 + k * 7, 14, 24 + k * 20, 4); l.quadraticTo (24 + k * 11, 22, 24, 37); g.setColour (Colour (0xff3d5f52)); g.fillPath (l); } });
        put (eye, { 608, 360, 64, 64 }, [&] { const P c (16, 16); g.setColour (ui::night); g.fillEllipse (R (17, 12).withCentre (c.translated (0, 2))); g.setGradientFill (ColourGradient (ui::mint.withAlpha (.5f), c, ui::mint.withAlpha (0.f), c.translated (13, 0), true)); g.fillEllipse (R (26, 26).withCentre (c)); g.setColour (Colour (0xffd9ffee)); g.fillEllipse (R (7.5f, 5.5f).withCentre (c)); g.setColour (ui::night); g.fillRect (R (1.4f, 5.f).withCentre (c)); });
        put (fang, { 684, 360, 24, 36 }, [&] { auto f = ui::fang (12.f, 8.f, .05f); f.applyTransform (AffineTransform::rotation (MathConstants<float>::pi).translated (6, 3)); ui::boneFill (g, f, false); }); put (dot, { 720, 360, 20, 20 }, [&] { g.setColour (Colours::white); g.fillEllipse (2.75f, 2.75f, 4.5f, 4.5f); });
        const auto f = ui::font (20.f, false, .04f); for (int i = 0; CH[i]; ++i) { const String c = String::charToString (CH[i]); adv[i] = GlyphArrangement::getStringWidth (f, c); glyph[i] = { (float) (i * 48), 500, 40, 52 }; at (glyph[i], [&] { g.setFont (f); g.setColour (Colours::white); g.drawText (c, R (3, 1, 30, 24), Justification::centredLeft, false); }); }
    }
    struct Ink { float r, g, b, a; Ink (Colour c, float al = 1) : a (c.getFloatAlpha() * al) { r = c.getFloatRed() * a; g = c.getFloatGreen() * a; b = c.getFloatBlue() * a; } };
    static GV corner (P p, float u, float v, const Ink& c) { return { p.x, p.y, u / (float) HW, v / (float) HH, c.r, c.g, c.b, c.a }; }
    void quad (R src, P a, P b, P c, P d, const Ink& top, const Ink& bottom) { const auto q = src; const GV v0 = corner (a, q.getX(), q.getY(), top), v1 = corner (b, q.getRight(), q.getY(), top), v2 = corner (c, q.getRight(), q.getBottom(), bottom), v3 = corner (d, q.getX(), q.getBottom(), bottom); for (const auto& v : { v0, v1, v2, v0, v2, v3 }) parts.push_back (v); }
    void box (R src, R to, const Ink& c) { quad (src, to.getTopLeft(), to.getTopRight(), to.getBottomRight(), to.getBottomLeft(), c, c); }
    R solid() const { return cell[white].reduced (5); }
    void stroke (P a, P b, float w, const Ink& c) { const P d = b - a; const float l = jmax (1e-3f, d.getDistanceFromOrigin()); const P n { -d.y / l * w, d.x / l * w }; const R q = cell[line].reduced (6, 0); quad (q, a - n, b - n, b + n, a + n, c, c); }      // soft-edged, so lines stay smooth at any size

    void interfaceParts (const Squatch::View& v, float dt)
    {
        parts.clear(); const auto beat = proc.meters.beat.load (std::memory_order_relaxed); const float gr = proc.meters.gr.exchange (0.f); if (beat != seenBeat) { seenBeat = beat; sinceAudio = 0; held = gr; } else if ((sinceAudio += dt) > .2f) held = 0;
        const Ink white_ (Colours::white);
        // level bars
        const std::atomic<float>* L[] { &proc.meters.inL, &proc.meters.inR, &proc.meters.outL, &proc.meters.outR };
        for (int i = 0; i < 4; ++i)
        {
            const float to = sinceAudio > .2f ? 0.f : LevelBar::conv (L[i]->load (std::memory_order_relaxed)); lvl[i] += (to - lvl[i]) * (to > lvl[i] ? 1.f : 1 - std::exp (-dt / .06f)); const float h = 431, x = (i < 2 ? 13.f : W - 13) - 5.f + (float) (i & 1) * 5.5f, q = lvl[i]; const R c (x, 90, 4, h); box (solid(), c, Ink (Colours::black, .65f)); if (q < .002f) continue;
            const Colour hi = q >= .999f ? ui::ember : ui::mint, lo (0xff6b2a5c); const R f = c.withTop (c.getBottom() - h * q); quad (solid(), f.getTopLeft(), f.getTopRight(), f.getBottomRight(), f.getBottomLeft(), Ink (lo.interpolatedWith (hi, q)), Ink (lo));
        }
        timeline (v); dialParts (dt);
    }
    void timeline (const Squatch::View& v)
    {
        const R b (268, 570, 590, 56); box (frame, b, Ink (Colours::white)); const R in = b.reduced (5, 3); const float base = in.getBottom() - 7, hgt = base - in.getY() - 6, dx = in.getWidth() / (float) Squatch::View::COLS, x0 = in.getX() - v.slide * dx; const Colour low (0xff6b2a5c);
        auto shape = [&] (const float* q, Colour hi, Colour lo, float al, bool rim) { P was; for (int i = 0; i < Squatch::View::COLS; ++i) { const float h = jmax (q[i], i > 0 ? q[i - 1] * .8f : 0.f); const P p (jmax (in.getX(), x0 + ((float) i + .5f) * dx), base - h * hgt); if (i > 0 && (p.y < base - .05f || was.y < base - .05f)) { auto ink = [&] (float y) { return Ink (lo.interpolatedWith (hi, jlimit (0.f, 1.f, (base - y) / hgt)), al); }; const Ink c0 = ink (was.y), c1 = ink (p.y), cb (lo, al); const float u = solid().getCentreX(), w = solid().getCentreY(); for (const auto& g : { corner (was, u, w, c0), corner (p, u, w, c1), corner ({ p.x, base }, u, w, cb), corner (was, u, w, c0), corner ({ p.x, base }, u, w, cb), corner ({ was.x, base }, u, w, cb) }) parts.push_back (g); if (rim) stroke (was, p, 1.1f, Ink (lo.interpolatedWith (hi, jlimit (0.f, 1.f, (base - jmin (was.y, p.y)) / hgt)), .9f)); } was = p; } };
        shape (v.all, ui::violet, ui::violet, .42f, false); shape (v.low, ui::mint, low, 1, true); box (solid(), { in.getX(), base, in.getWidth(), 1 }, Ink (ui::dust, .35f));
        for (int i = 0; i < v.nm; ++i) { const float x = in.getX() + v.marks[i] * in.getWidth(); box (solid(), { x - .5f, in.getY() + 10, 1, base - in.getY() - 10 }, Ink (ui::bone, .22f)); box (cell[fang], { x - 6, in.getY() - 2, 12, 18 }, Ink (Colours::white)); }
        for (int i = 0; i < v.nt; ++i) { const float x = in.getX() + jmin (1.f, v.ticks[i]) * in.getWidth(); box (cell[dot], { x - 5, base - .5f, 10, 10 }, Ink (ui::mint)); }
    }
    void dialParts (float dt)
    {
        meter.step (held, dt); const float s = 432.f / 440.f, ox = 344, oy = 637; auto m = [&] (P p) { return P (ox + p.x * s, oy + p.y * s); }; auto r = [&] (float cx, float cy, float w, float h) { const P c = m ({ cx, cy }); return R (w * s, h * s).withCentre (c); };
        const float pos = meter.pos, hold = meter.hold, eyes = meter.eyes, t = meter.t, on = jlimit (0.f, 1.f, pos / 14); box (dial, { ox, oy, 432, 116 }, Ink (Colours::white));
        { const R w (ox, oy + 92 * s, 432, 116 - 92 * s), src = cell[glow]; const float half_ = 190; quad (R::leftTopRightBottom (src.getX() + 1, src.getY() + 32 * 2 * (1 - 12 / half_) , src.getRight() - 1, src.getY() + 32 * 2 * (1 + 14 / half_)), { ox + 30 * s, w.getY() }, { ox + 410 * s, w.getY() }, { ox + 410 * s, w.getBottom() }, { ox + 30 * s, w.getBottom() }, Ink (ui::mint, .05f + .34f * on), Ink (ui::mint, .05f + .34f * on)); }
        if (on > 0) for (int i = 0; i < 3; ++i) { const float f = std::fmod (t * .55f + (float) i / 3, 1.f), rx = 15 + 100 * f, ry = 2 + 7.5f * f; P was = m ({ 220 + rx, 103 }); for (int k = 1; k <= 40; ++k) { const float a = (float) k / 40 * MathConstants<float>::twoPi; const P p = m ({ 220 + std::cos (a) * rx, 103 + std::sin (a) * ry }); stroke (was, p, .9f, Ink (ui::mint, (1 - f) * .5f * on)); was = p; } }
        for (int i = 0; i < 15; ++i)
        {
            const float g = (float) i * 1.5f, l = (hold > .05f ? jlimit (0.f, 1.f, (hold - g) * .9f + .35f) : 0.f) * (.84f + .16f * std::sin (t * (5.f + (float) (i % 4)) + (float) i * 2.1f)), k = i % 2 ? .75f : 1.f; const P c = SwampMeter::at (g, i % 2 ? 99.f : 84.f) + P (std::sin (t * 1.3f + (float) i * 1.7f) * 2.2f, std::cos (t * 1.7f + (float) i * 2.3f) * 1.8f);
            box (cell[dark], r (c.x, c.y, 48 * k, 48 * k), Ink (Colours::white, 1 - l)); if (l > .01f) box (cell[lit], r (c.x, c.y, 48 * k, 48 * k), Ink (Colours::white, l));
        }
        if (eyes > 0) for (float q : { -1.f, 1.f }) box (cell[eye], r (172 + q * 9, 103 - eyes * 5, 32, 32 * (.35f + .65f * eyes)), Ink (Colours::white, eyes));
        // the cattail
        const P tip = SwampMeter::at (pos, 74), root (220, 106), mid = root + (tip - root) * .55f + P (jlimit (-16.f, 16.f, meter.vel * .10f), 0); const Colour stem = ui::mintDim.interpolatedWith (ui::mint, on);
        auto curve = [&] (float w, const Ink& c, P off) { P was = m (root + off); for (int k = 1; k <= 14; ++k) { const float q = (float) k / 14; const P p = m (root * ((1 - q) * (1 - q)) + mid * (2 * q * (1 - q)) + tip * (q * q) + off); const P d = (p - was); stroke (was - d * .02f, p + d * .02f, w, c); was = p; } };
        curve (3.2f, Ink (Colours::black, .5f), { 1.5f, 2 }); if (on > .01f) curve (7.f, Ink (ui::mint, .16f * on), {}); curve (1.7f, Ink (stem), {});
        { const P d = tip - mid; const float a = std::atan2 (d.x, -d.y), c = std::cos (a), n = std::sin (a); const P h0 = tip - P (n, -c) * 15.f; auto w = [&] (float x, float y) { return m ({ h0.x + x * c - y * n, h0.y + x * n + y * c }); }; quad (cell[on > .5f ? headLit : headDim], w (-8, -37), w (8, -37), w (8, 5), w (-8, 5), Ink (Colours::white), Ink (Colours::white)); }
        box (cell[leaves], r (220, 90, 48, 40), Ink (Colours::white));
        // the number
        char txt[16]; const bool live = hold > .05f; std::snprintf (txt, sizeof (txt), live ? "-%.1f dB" : "%.1f dB", live ? (double) hold : 0.); float w = 0; auto id = [] (char c) { int i = 0; while (CH[i] && CH[i] != c) ++i; return i; }; for (const char* c = txt; *c; ++c) w += adv[id (*c)];
        for (int pass = 0; pass < 2; ++pass) { float x = 430 - w + (pass ? 0.f : 1.2f); const float y = 91 + (pass ? 0.f : 1.5f); const Ink c = pass ? Ink (live ? ui::mint : ui::dust) : Ink (Colours::black, .85f); for (const char* q = txt; *q; ++q) { const int i = id (*q); const P p = m ({ x - 3, y }); box (glyph[i], { p.x, p.y, 20 * s, 26 * s }, c); x += adv[i]; } }
    }
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GpuStage)
};

//==============================================================================
// LISTEN: hears four seconds of your drums, then sets Input so a typical hit lands where everything was tuned (-8 dBFS).
class ListenButton : public Button
{
public:
    explicit ListenButton (SquashProcessor& p) : Button ("LISTEN"), proc (p) { setTooltip ("LISTEN: play your drums and press this. He listens for four seconds, then sets Input for you."); setWantsKeyboardFocus (false); onClick = [this] { if (state == 1) { proc.listenLeft = 0; state = 0; repaint(); return; } proc.listenPeak = 0; proc.listenCount = 0; proc.listenLeft = roundToInt (jmax (8000., proc.getSampleRate()) * 4); state = 1; age = 0; total = proc.listenLeft; }; }
    void tick (float dt)
    {
        if (state == 0) return; age += dt; if (state == 1)
        {
            if (proc.listenLeft.load() <= 0) { auto* q = proc.apvts.getParameter ("input"); const float v = jlimit (-18.f, 18.f, std::round ((-8.f - Decibels::gainToDecibels (jmax (1e-4f, proc.typicalHit()))) * 10) / 10); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); note = "INPUT " + String (v > 0 ? "+" : "") + String (v, 1); state = 2; age = 0; }
            else if (age > 12) { proc.listenLeft = 0; note = "PLAY DRUMS"; state = 2; age = 0; }
        }
        else if (age > 2.5f) state = 0; repaint();
    }
    void paintButton (Graphics& g, bool over, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.f); const bool on = state != 0; g.setColour (Colours::black.withAlpha (.6f)); g.fillRoundedRectangle (b, 4.f); if (state == 1) { const float f = 1 - (float) proc.listenLeft.load() / (float) jmax (1, total); g.setColour (ui::mint.withAlpha (.28f)); g.fillRoundedRectangle (b.withWidth (jmax (6.f, b.getWidth() * f)), 4.f); }
        g.setColour (on ? ui::mint : ui::violet.withAlpha (over ? .9f : .5f)); g.drawRoundedRectangle (b, 4.f, 1.2f); g.setFont (ui::font (14.f, false, .06f)); g.setColour (on ? ui::mint : (over ? ui::bone : ui::dust)); g.drawText (state == 1 ? "LISTENING" : state == 2 ? note : getName(), b, Justification::centred, false);
    }
private:
    SquashProcessor& proc; int state = 0, total = 1; float age = 0; String note;
};

class MoveBox : public Button
{
public:
    explicit MoveBox (SquashProcessor& p) : Button ("Moves"), proc (p)
    {
        setTooltip ("Pick one dance move, or let him choose. Idle acts play when the drums stop."); setWantsKeyboardFocus (false);
        onClick = [this] { PopupMenu m, sub[3]; const int now = proc.move.load(); m.addItem (1, "He picks his own moves", true, now < 0); for (int i = 0; i < Squatch::N_DANCE + Squatch::N_IDLE; ++i) sub[Squatch::MOVES[i].group].addItem (i + 2, Squatch::MOVES[i].name, true, now == i); m.addSubMenu ("Pit moves", sub[0]); m.addSubMenu ("Groove moves", sub[1]); m.addSubMenu ("When the drums stop", sub[2]); m.addSeparator(); m.addItem (900, "Draw with the graphics card (smoothest)", true, proc.useGpu.load());
            m.setLookAndFeel (&getLookAndFeel()); SafePointer<MoveBox> safe (this); m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()), [safe] (int r) { if (safe && r == 900) { safe->proc.useGpu = ! safe->proc.useGpu.load(); return; } if (safe && r > 0) { safe->proc.move = r - 2; safe->repaint(); } }); };
    }
    void paintButton (Graphics& g, bool over, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.f); g.setColour (Colours::black.withAlpha (.65f)); g.fillRoundedRectangle (b, 4.f); g.setColour (over ? ui::mint : ui::violet.withAlpha (.6f)); g.drawRoundedRectangle (b, 4.f, 1.2f); const int m = proc.move.load();
        g.setFont (ui::font (17.f, false, .04f)); g.setColour (ui::bone); g.drawText (m < 0 ? String ("He picks his own moves") : String (Squatch::MOVES[m].name), b.reduced (10, 0), Justification::centredLeft, true); Path a; a.addTriangle (b.getRight() - 17, b.getCentreY() - 3, b.getRight() - 7, b.getCentreY() - 3, b.getRight() - 12, b.getCentreY() + 3); g.setColour (ui::mint); g.fillPath (a);
    }
private:
    SquashProcessor& proc;
};

class HalfButton : public Button
{
public:
    explicit HalfButton (SquashProcessor& p) : Button ("HALF TIME"), proc (p) { setTooltip ("HALF TIME: he dances at half speed. Songs over 150 BPM do this by themselves."); setWantsKeyboardFocus (false); onClick = [this] { proc.half = ! proc.half.load(); repaint(); }; }
    void paintButton (Graphics& g, bool over, bool) override
    { auto b = getLocalBounds().toFloat().reduced (1.f); const bool on = proc.half.load(); g.setColour (Colours::black.withAlpha (.6f)); g.fillRoundedRectangle (b, 4.f); if (on) { g.setColour (ui::mint.withAlpha (.22f)); g.fillRoundedRectangle (b, 4.f); } g.setColour (on ? ui::mint : ui::violet.withAlpha (over ? .9f : .5f)); g.drawRoundedRectangle (b, 4.f, 1.2f); g.setFont (ui::font (14.f, false, .1f)); g.setColour (on ? ui::mint : (over ? ui::bone : ui::dust)); g.drawText (getName(), b, Justification::centred, false); }
private:
    SquashProcessor& proc;
};

//==============================================================================
class SquashEditor : public AudioProcessorEditor, private Timer
{
public:
    static constexpr int W = 1120, artH = 630, H = 760;

    explicit SquashEditor (SquashProcessor& p) : AudioProcessorEditor (p), proc (p), dancer (p),
        thump (p, "thump", "THUMP", Knob::big, "THUMP: deeper, pumping weight. The low end blooms on each hit and everything above it leans back."), sizzle (p, "sizzle", "SIZZLE", Knob::big, "SIZZLE: shimmer and clarity for cymbals and overheads. Backs off by itself when a crash gets loud."), drive (p, "drive", "DESK DRIVE", Knob::big, "DESK DRIVE: pushes the Sound City style Neve desk that everything passes through."),
        input (p, "input", "INPUT", Knob::mini, "Level going in. Press LISTEN to have this set for you."), mix (p, "mix", "MIX", Knob::mini, "MIX: blend with the uncompressed drums."), output (p, "output", "OUTPUT", Knob::mini, "Level going out."),
        mode (p, "mode", false, "SWAMP: classic SSL mix glue. STOMP: API 2500 punch. PIT: modern drum bus in the style of Andrew Wade.", 15.f), listen (p), match (p, "match", "MATCH", "MATCH: keeps the loudness the same as the untouched drums, so you judge the sound and not the volume. Switch it off for mixing."), bypass (p, "bypass", "BYPASS", "Bypass"),
        inBar (p.meters.inL, p.meters.inR, "IN"), outBar (p.meters.outL, p.meters.outR, "OUT"), box (p), moves (p), half (p), tips (this, 700)
    {
        setLookAndFeel (&look); addAndMakeVisible (stage); stage.setInterceptsMouseClicks (false, true); stage.addAndMakeVisible (dancer); stage.addAndMakeVisible (panel); stage.addAndMakeVisible (logoView);
        logoView.im = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize); logoView.setInterceptsMouseClicks (false, false); logoView.setBufferedToImage (true); panel.setInterceptsMouseClicks (false, false); panel.setBufferedToImage (true);
        for (Component* c : std::initializer_list<Component*> { &thump, &sizzle, &drive, &input, &mix, &output, &mode, &listen, &match, &bypass, &inBar, &outBar, &box, &moves, &half, &timeline, &meter }) stage.addAndMakeVisible (*c);

        struct Def { int mode, side; const char *id, *name, *tip; };
        for (const Def& d : std::initializer_list<Def> {
            { 0, 0, "s_thr", "THRESHOLD", "Where the squeeze begins." }, { 0, 0, "s_ratio", "RATIO", "How hard it holds. 4:1 is the classic drum bus setting. X is the new SSL's over-the-top ratio." }, { 0, 0, "s_make", "MAKEUP", "Gives back the level the squeeze takes away." },
            { 0, 1, "s_att", "ATTACK", "Slow lets the crack of the hit through. Fast rounds it off." }, { 0, 1, "s_rel", "RELEASE", "Fast pumps, slow glues. AUTO follows the song." }, { 0, 1, "s_hpf", "LOW CUT", "Keeps the kick from pulling everything else down. Only the detector hears this." },
            { 1, 0, "a_thr", "THRESHOLD", "Where the squeeze begins." }, { 1, 0, "a_ratio", "RATIO", "How hard it holds." }, { 1, 0, "a_att", "ATTACK", "Slow lets the crack of the hit through. Fast rounds it off." }, { 1, 0, "a_rel", "RELEASE", "How quickly it lets go." },
            { 1, 1, "a_knee", "KNEE", "Hard grabs, soft eases in." }, { 1, 1, "a_thrust", "THRUST", "Makes the detector less bothered by lows, so the kick keeps its punch. LOUD is the full effect." }, { 1, 1, "a_type", "TYPE", "NEW is the modern, tight style. OLD is the vintage, looser one." }, { 1, 1, "a_make", "MAKEUP", "Gives back the level the squeeze takes away." },
            { 2, 0, "p_punchy", "PUNCHY", "Compression that lets the hits jump out. Safe to crank." }, { 2, 0, "p_classic", "CLASSIC", "SSL flavoured compression that pushes the room up." }, { 2, 0, "p_low", "LOW", "Girth on kick and toms." }, { 2, 0, "p_high", "HIGH", "Crispness on snare and hats." },
            { 2, 1, "p_trans", "TRANS SHAPER", "Left calms pokey hits, right makes them snap." }, { 2, 1, "p_sat", "SATURATION", "Brings buried cymbals and room forward." }, { 2, 1, "p_trim", "TRIM", "Level out of the Pit, before the desk." } })
        { auto* k = side[d.mode][d.side].add (new Knob (p, d.id, d.name, Knob::big, d.tip)); stage.addChildComponent (k); }
        for (auto& m : side) for (int s = 0; s < 2; ++s) { const int n = m[s].size(); for (int i = 0; i < n; ++i) m[s][i]->setBounds (s ? W - 132 : 20, 88 + (4 - n) * 57 + i * 115, 112, 110); }

        stage.setBounds (0, 0, W, H); dancer.setBounds (0, 0, W, artH); panel.setBounds (0, artH, W, H - artH); logoView.setBounds (8, 5, 312, 76);
        inBar.setBounds (4, 90, 18, 446); outBar.setBounds (W - 22, 90, 18, 446); box.setBounds (W - 254, 12, 242, 28); listen.setBounds (W - 254, 45, 92, 22); match.setBounds (W - 158, 45, 71, 22); bypass.setBounds (W - 83, 45, 71, 22);
        mode.setBounds (14, 576, 178, 32); input.setBounds (196, 556, 62, 70); timeline.setBounds (268, 548, 590, 78); mix.setBounds (872, 556, 62, 70); output.setBounds (942, 556, 62, 70);
        const int y = artH; thump.setBounds (14, y + 11, 104, 110); sizzle.setBounds (118, y + 11, 104, 110); drive.setBounds (222, y + 11, 104, 110); meter.setBounds (344, y + 7, 432, 116); moves.setBounds (800, y + 34, 306, 28); half.setBounds (800, y + 72, 118, 24);
        const int openAt = proc.uiWidth; setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) W / H); setResizeLimits (W * 6 / 10, H * 6 / 10, W * 2, H * 2); setSize (openAt, openAt * H / W); chooseGraphics(); startTimerHz (40); timerCallback();
    }
    ~SquashEditor() override { stopTimer(); if (gpu) gpu->stop(); gpu = nullptr; setLookAndFeel (nullptr); }
    void resized() override { proc.uiWidth = getWidth(); stage.setTransform (AffineTransform::scale ((float) getWidth() / (float) W)); }
    void paint (Graphics& g) override { if (! onGpu) g.fillAll (ui::night); }

private:
    std::unique_ptr<GpuStage> gpu; bool onGpu = false, asked = true; double gpuSince = 0; static inline std::atomic<bool> noGpu { false };      // a driver that refused once is not asked again until the DAW restarts
    void chooseGraphics()
    {
        asked = proc.useGpu.load(); const bool want = asked && ! noGpu.load(); if (want == onGpu && (want || dancer.isOpaque())) return;
        if (! want && gpu) { gpu->stop(); gpu = nullptr; } onGpu = want; setOpaque (! want); inBar.gpu = outBar.gpu = timeline.gpu = meter.gpu = panel.gpu = want; panel.setOpaque (! want); dancer.software (! want);
        if (want) { gpu = std::make_unique<GpuStage> (proc, dancer); gpu->start (*this); gpuSince = Time::getMillisecondCounterHiRes(); } panel.repaint(); stage.repaint(); repaint();
    }
    struct Panel : Component
    {
        bool gpu = false;
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat(); if (gpu) g.excludeClipRegion ({ 344, 7, 432, 116 }); g.setGradientFill (ColourGradient (Colour (0xff1c0d1d), 0, 0, ui::night, 0, b.getHeight(), false)); g.fillRect (b); g.setGradientFill (ColourGradient (ui::mint.withAlpha (.13f), b.getWidth() * .5f, 0, Colours::transparentBlack, b.getWidth() * .5f, b.getHeight() * .9f, false)); g.fillRect (b);
            ColourGradient line (Colours::transparentBlack, 0, 0, Colours::transparentBlack, b.getWidth(), 0, false); line.addColour (.5, ui::mint); g.setGradientFill (line); g.fillRect (0.f, 0.f, b.getWidth(), 1.5f); g.setColour (ui::violet.withAlpha (.25f)); for (float x : { 334.f, 787.f }) g.drawLine (x, 18, x, b.getHeight() - 18, 1.f);
            g.setFont (ui::font (15.f, false, .1f)); g.setColour (ui::dust); g.drawText ("HIS MOVES", Rectangle<float> (802, 12, 200, 18), Justification::centredLeft, false); g.setColour (ui::violet.withAlpha (.45f)); g.drawRect (Rectangle<float> (343, 6, 434, 118), 1.f);
        }
    };
    struct LogoView : Component { Image im; void paint (Graphics& g) override { g.setImageResamplingQuality (Graphics::highResamplingQuality); g.drawImage (im, getLocalBounds().toFloat(), RectanglePlacement::centred); } };

    SquashProcessor& proc; SquashLook look; Component stage; SquatchView dancer; Panel panel; LogoView logoView; OwnedArray<Knob> side[3][2]; Knob thump, sizzle, drive, input, mix, output; Choice mode; ListenButton listen; Toggle match, bypass; LevelBar inBar, outBar; PresetBox box; MoveBox moves; HalfButton half; Timeline timeline; SwampMeter meter; TooltipWindow tips;
    int lastPreset = -1, lastMode = -1, idle = 99, quiet = 0; uint32_t seenBeat = 0; double lastT = Time::getMillisecondCounterHiRes();

    void timerCallback() override
    {
        const double t = Time::getMillisecondCounterHiRes(); const float dt = (float) jlimit (.001, .08, (t - lastT) * .001); lastT = t; const bool seen = isShowing(); dancer.isShowingNow = seen; if (gpu) gpu->showing (seen); if (! seen) { gpuSince = t; return; }
        if (gpu) getProperties().set ("frames", gpu->frames.load());
        if (asked != proc.useGpu.load()) { noGpu = false; chooseGraphics(); } if (onGpu && (gpu->broken || (gpu->frames == 0 && t - gpuSince > 4000))) { noGpu = true; chooseGraphics(); }
        if (const int m = (int) *proc.value ("mode"); m != lastMode) { lastMode = m; for (int i = 0; i < 3; ++i) for (auto& s : side[i]) for (auto* k : s) k->setVisible (i == m); }
        const auto beat = proc.meters.beat.load(); idle = beat == seenBeat ? idle + 1 : 0; seenBeat = beat; const float gr = onGpu ? 0.f : proc.meters.gr.exchange (0.f); if (idle == 0) held = gr; else if (idle > 8) held = 0; if (! onGpu) meter.feed (held, dt);
        if (idle > 8 && ! onGpu) for (auto* q : { &proc.meters.inL, &proc.meters.inR, &proc.meters.outL, &proc.meters.outR }) *q = q->load() * .85f;
        inBar.tick(); outBar.tick(); listen.tick (dt); const auto v = dancer.look(); quiet = v.nm || v.nt || v.dancing ? 0 : quiet + 1; if (quiet < 200 || v.move != shownMove) { shownMove = v.move; timeline.show (v); }
        if (lastPreset != proc.preset) { lastPreset = proc.preset; box.repaint(); }
    }
    float held = 0; int shownMove = -2;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SquashEditor)
};

AudioProcessorEditor* SquashProcessor::createEditor() { return new SquashEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SquashProcessor(); }
