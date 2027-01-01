// SASQUASH: drum bus plugin. Parameters, audio hook-up and window. Same controls, colours and layout as ROAR.
#include <juce_audio_utils/juce_audio_utils.h>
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
    std::atomic<int> preset { 0 }, move { -1 }, listenLeft { 0 }, listenCount { 0 }; std::atomic<float> listenPeak { 0 }; float listenHits[512] {}; std::atomic<bool> half { false };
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
        meters.gr = jmax (meters.gr.load (std::memory_order_relaxed), (float) engine->grOut); engine->grOut = 0; meters.beat.fetch_add (1, std::memory_order_relaxed);
    }
    void processBlockBypassed (AudioBuffer<float>& b, MidiBuffer& m) override { processBlock (b, m); }

    bool hasEditor() const override { return true; } AudioProcessorEditor* createEditor() override;
    void getStateInformation (MemoryBlock& d) override
    {
        auto t = apvts.copyState(); t.setProperty ("preset", preset.load(), nullptr); t.setProperty ("move", move.load(), nullptr); t.setProperty ("half", half.load(), nullptr); t.setProperty ("width", uiWidth, nullptr);
        if (auto x = t.createXml()) copyXmlToBinary (*x, d);
    }
    void setStateInformation (const void* d, int n) override
    {
        if (auto x = getXmlFromBinary (d, n)) if (x->hasTagName (apvts.state.getType()))
        { auto t = ValueTree::fromXml (*x); preset = jlimit (0, (int) presets().size() - 1, (int) t.getProperty ("preset", 0)); move = jlimit (-1, Squatch::N_DANCE + Squatch::N_IDLE - 1, (int) t.getProperty ("move", -1)); half = (bool) t.getProperty ("half", false); uiWidth = jlimit (672, 2240, (int) t.getProperty ("width", 1120)); apvts.replaceState (t); }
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
class SquatchView : public Component, private Thread, private AsyncUpdater
{
public:
    explicit SquatchView (SquashProcessor& pr) : Thread ("SASQUASH dancer"), proc (pr)
    {
        setOpaque (true); setInterceptsMouseClicks (false, false);
        auto load = [] (const void* d, int n) { auto m = ImageFileFormat::loadFrom (d, (size_t) n).convertedToFormat (Image::ARGB); Squatch::Img o; o.w = m.getWidth(); o.h = m.getHeight(); o.px.resize ((size_t) (o.w * o.h)); const Image::BitmapData b (m, Image::BitmapData::readOnly); for (int y = 0; y < o.h; ++y) for (int x = 0; x < o.w; ++x) o.px[(size_t) (y * o.w + x)] = b.getPixelColour (x, y).getARGB(); return o; };
        sas.shuffle ((uint32_t) Time::getMillisecondCounter() * 2654435761u); sas.setArt (load (BinaryData::squatch_color_jpg, BinaryData::squatch_color_jpgSize), load (BinaryData::squatch_alpha_png, BinaryData::squatch_alpha_pngSize), load (BinaryData::swamp_jpg, BinaryData::swamp_jpgSize));
        px.resize ((size_t) (Squatch::W * Squatch::H)); sas.step (.016f, proc.ear); draw (.016f); startThread (Priority::low);
    }
    ~SquatchView() override { signalThreadShouldExit(); notify(); stopThread (2000); cancelPendingUpdate(); }
    void paint (Graphics& g) override { wantedWidth = roundToInt ((float) getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor()); const ScopedLock sl (lock); g.setImageResamplingQuality (Graphics::mediumResamplingQuality); g.drawImage (im[front], getLocalBounds().toFloat()); }
    Squatch::View look() const { const ScopedLock sl (brain); return sas.view(); }
    std::atomic<bool> isShowingNow { true };
private:
    SquashProcessor& proc; Squatch sas; Image im[2]; std::vector<uint32_t> px; int front = 0; CriticalSection lock, brain; std::atomic<int> wantedWidth { 1120 };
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
            if (since < (idle ? 45. : jlimit (15., 32., cost * 5.5))) continue;  // up to 60 frames a second when drawing is cheap, 30 on a slow machine, about 20 while he just breathes
            last = t; const float dt = (float) jmin (.09, since * .001); if (! isShowingNow.load()) continue;                                     // window hidden: nothing is drawn, nothing is spent
            sas.wanted = proc.move.load(); sas.half = proc.half.load(); { const ScopedLock sl (brain); sas.step (dt, proc.ear); } const double d0 = Time::getMillisecondCounterHiRes(); draw (dt); cost += ((float) (Time::getMillisecondCounterHiRes() - d0) - cost) * .1f; triggerAsyncUpdate();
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
    void tick() { const float a = conv (l), b = conv (r); if (std::abs (a - x) + std::abs (b - y) > .004f) { x = a; y = b; repaint(); } }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat(); g.setFont (ui::font (12.f)); g.setColour (ui::dust); g.drawText (text, b.removeFromBottom (15), Justification::centred, false);
        for (int i = 0; i < 2; ++i)
        {
            auto c = Rectangle<float> (b.getCentreX() - 5.f + (float) i * 5.5f, b.getY(), 4.f, b.getHeight()); g.setColour (Colours::black.withAlpha (.65f)); g.fillRect (c); const float v = i ? y : x;
            if (v > 0) { g.setGradientFill (ColourGradient (v >= .999f ? ui::ember : ui::mint, c.getX(), c.getY(), Colour (0xff6b2a5c), c.getX(), c.getBottom(), false)); g.fillRect (c.withTop (c.getBottom() - c.getHeight() * v)); }
        }
    }
private:
    std::atomic<float>&l, &r; const char* text; float x = 0, y = 0; static float conv (float v) { return jlimit (0.f, 1.f, 1.f + Decibels::gainToDecibels (v, -60.f) / 54.f); }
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
    void show (const Squatch::View& v) { q = v; repaint(); }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat(); auto put = [&] (const String& s, Rectangle<float> r, Colour c, Justification j) { g.setColour (Colours::black.withAlpha (.85f)); g.drawText (s, r.translated (1.2f, 1.5f), j, false); g.setColour (c); g.drawText (s, r, j, false); };
        auto top = b.removeFromTop (20).reduced (4, 0); g.setFont (ui::font (17.f, false, .05f)); put (q.move >= 0 ? String (Squatch::MOVES[q.move].name).toUpperCase() : String ("WAITING FOR DRUMS"), top, q.move >= 0 ? ui::bone : ui::dust, Justification::centredLeft);
        if (q.dancing) put (String (roundToInt (q.bpm)) + " BPM" + (q.halved ? ", HALF TIME" : ""), top, ui::mint, Justification::centredRight);
        b.removeFromTop (2); g.setColour (Colours::black.withAlpha (.62f)); g.fillRoundedRectangle (b, 4.f); g.setColour (ui::violet.withAlpha (.45f)); g.drawRoundedRectangle (b.reduced (.5f), 4.f, 1.f);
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
    SwampMeter() { setOpaque (true); setTooltip ("Gain reduction. The cattail leans left as the drums get squeezed, and each firefly it passes lights up. Past 12 dB, something in the water wakes up."); }
    void feed (float gr, float dt)
    {
        const float w0 = gr > pos ? 30.f : 9.f; vel += ((gr - pos) * w0 * w0 - 2 * .82f * w0 * vel) * dt * .5f; pos += vel * dt * .5f; vel += ((gr - pos) * w0 * w0 - 2 * .82f * w0 * vel) * dt * .5f; pos = jmax (0.f, pos + vel * dt * .5f); if (gr <= 0 && pos < .02f && std::abs (vel) < .05f) pos = vel = 0;
        const float e = pos > 12 ? 1.f : 0.f; eyes += (e - eyes) * (1 - std::exp (-dt / (e > eyes ? .25f : .9f))); if (eyes < .01f) eyes = 0; hold = pos > hold ? pos : hold + (pos - hold) * (1 - std::exp (-dt / .35f)); t += dt * (pos > 0 || eyes > 0 ? 1.f : 0.f); if (pos > 0 || eyes > 0 || shown > 0) repaint(); shown = pos + eyes;
    }
    void resized() override { still = {}; }
    void paint (Graphics& g) override
    {
        const float s = (float) getWidth() / 440.f; const auto scale = jmax (1.f, g.getInternalContext().getPhysicalPixelScaleFactor()); if (still.isNull() || stillScale != scale) { stillScale = scale; still = Image (Image::RGB, roundToInt ((float) getWidth() * scale), roundToInt ((float) getHeight() * scale), true); Graphics q (still); q.addTransform (AffineTransform::scale (scale * s)); backdrop (q); }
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
    float pos = 0, vel = 0, hold = 0, eyes = 0, t = 0, shown = 1, stillScale = 0; Image still;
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
        onClick = [this] { PopupMenu m, sub[3]; const int now = proc.move.load(); m.addItem (1, "He picks his own moves", true, now < 0); for (int i = 0; i < Squatch::N_DANCE + Squatch::N_IDLE; ++i) sub[Squatch::MOVES[i].group].addItem (i + 2, Squatch::MOVES[i].name, true, now == i); m.addSubMenu ("Pit moves", sub[0]); m.addSubMenu ("Groove moves", sub[1]); m.addSubMenu ("When the drums stop", sub[2]);
            m.setLookAndFeel (&getLookAndFeel()); SafePointer<MoveBox> safe (this); m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()), [safe] (int r) { if (safe && r > 0) { safe->proc.move = r - 2; safe->repaint(); } }); };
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
        setLookAndFeel (&look); setOpaque (true); addAndMakeVisible (stage); stage.setInterceptsMouseClicks (false, true); stage.addAndMakeVisible (dancer); stage.addAndMakeVisible (panel); stage.addAndMakeVisible (logoView);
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
        const int openAt = proc.uiWidth; setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) W / H); setResizeLimits (W * 6 / 10, H * 6 / 10, W * 2, H * 2); setSize (openAt, openAt * H / W); startTimerHz (40); timerCallback();
    }
    ~SquashEditor() override { stopTimer(); setLookAndFeel (nullptr); }
    void resized() override { proc.uiWidth = getWidth(); stage.setTransform (AffineTransform::scale ((float) getWidth() / (float) W)); }
    void paint (Graphics& g) override { g.fillAll (ui::night); }

private:
    struct Panel : Component
    {
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat(); g.setGradientFill (ColourGradient (Colour (0xff1c0d1d), 0, 0, ui::night, 0, b.getHeight(), false)); g.fillRect (b); g.setGradientFill (ColourGradient (ui::mint.withAlpha (.13f), b.getWidth() * .5f, 0, Colours::transparentBlack, b.getWidth() * .5f, b.getHeight() * .9f, false)); g.fillRect (b);
            ColourGradient line (Colours::transparentBlack, 0, 0, Colours::transparentBlack, b.getWidth(), 0, false); line.addColour (.5, ui::mint); g.setGradientFill (line); g.fillRect (0.f, 0.f, b.getWidth(), 1.5f); g.setColour (ui::violet.withAlpha (.25f)); for (float x : { 334.f, 787.f }) g.drawLine (x, 18, x, b.getHeight() - 18, 1.f);
            g.setFont (ui::font (15.f, false, .1f)); g.setColour (ui::dust); g.drawText ("HIS MOVES", Rectangle<float> (802, 12, 200, 18), Justification::centredLeft, false); g.setColour (ui::violet.withAlpha (.45f)); g.drawRect (Rectangle<float> (343, 6, 434, 118), 1.f);
        }
    };
    struct LogoView : Component { Image im; void paint (Graphics& g) override { g.setImageResamplingQuality (Graphics::highResamplingQuality); g.drawImage (im, getLocalBounds().toFloat(), RectanglePlacement::centred); } };

    SquashProcessor& proc; SquashLook look; Component stage; SquatchView dancer; Panel panel; LogoView logoView; OwnedArray<Knob> side[3][2]; Knob thump, sizzle, drive, input, mix, output; Choice mode; ListenButton listen; Toggle match, bypass; LevelBar inBar, outBar; PresetBox box; MoveBox moves; HalfButton half; Timeline timeline; SwampMeter meter; TooltipWindow tips;
    int lastPreset = -1, lastMode = -1, idle = 99, quiet = 0; uint32_t seenBeat = 0; double lastT = Time::getMillisecondCounterHiRes();

    void timerCallback() override
    {
        const double t = Time::getMillisecondCounterHiRes(); const float dt = (float) jlimit (.001, .08, (t - lastT) * .001); lastT = t; const bool seen = isShowing(); dancer.isShowingNow = seen; if (! seen) return;
        if (const int m = (int) *proc.value ("mode"); m != lastMode) { lastMode = m; for (int i = 0; i < 3; ++i) for (auto& s : side[i]) for (auto* k : s) k->setVisible (i == m); }
        const auto beat = proc.meters.beat.load(); idle = beat == seenBeat ? idle + 1 : 0; seenBeat = beat; const float gr = proc.meters.gr.exchange (0.f); if (idle == 0) held = gr; else if (idle > 8) held = 0; meter.feed (held, dt);
        if (idle > 8) for (auto* q : { &proc.meters.inL, &proc.meters.inR, &proc.meters.outL, &proc.meters.outR }) *q = q->load() * .85f;
        inBar.tick(); outBar.tick(); listen.tick (dt); const auto v = dancer.look(); quiet = v.nm || v.nt || v.dancing ? 0 : quiet + 1; if (quiet < 200 || v.move != shownMove) { shownMove = v.move; timeline.show (v); }
        if (lastPreset != proc.preset) { lastPreset = proc.preset; box.repaint(); }
    }
    float held = 0; int shownMove = -2;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SquashEditor)
};

AudioProcessorEditor* SquashProcessor::createEditor() { return new SquashEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SquashProcessor(); }
