#include <juce_audio_utils/juce_audio_utils.h>
#include "BinaryData.h"
#include "Engine.h"
#include "Lion.h"
#include "Presets.h"

using namespace juce;

//==============================================================================
//==============================================================================
class RoarProcessor : public AudioProcessor, private AsyncUpdater
{
public:
    AudioProcessorValueTreeState apvts;
    roar::Engine engine;
    std::atomic<int> preset { 0 };

    RoarProcessor() : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo()).withOutput ("Output", AudioChannelSet::stereo())),
                      apvts (*this, nullptr, "ROAR", layout())
    {
        for (auto* id : { "roar", "mode", "warmth", "clarity", "growl", "snarl", "body", "air", "hunt", "focus", "mix", "input", "output", "live", "bypass", "pride", "pmode", "width", "tone", "voices", "loose", "blend", "scatter" })
            raw[id] = apvts.getRawParameterValue (id);
        bypassParam = apvts.getParameter ("bypass");
        #define GRAB(n) p_##n = raw[#n];
        GRAB (roar) GRAB (mode) GRAB (warmth) GRAB (clarity) GRAB (growl) GRAB (snarl) GRAB (body) GRAB (air) GRAB (hunt) GRAB (focus) GRAB (mix) GRAB (input) GRAB (output) GRAB (live) GRAB (bypass)
        GRAB (pride) GRAB (pmode) GRAB (width) GRAB (tone) GRAB (voices) GRAB (loose) GRAB (blend) GRAB (scatter)
        #undef GRAB
    }
    ~RoarProcessor() override { cancelPendingUpdate(); }

    static AudioProcessorValueTreeState::ParameterLayout layout()
    {
        AudioProcessorValueTreeState::ParameterLayout l;
        auto pct = [&l] (const char* id, const char* name, float def, bool both = false) {
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (both ? -100.f : 0.f, 100.f, .1f), def,
                AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([both] (float v, int) { return (both && v > .05f ? "+" : "") + String (roundToInt (v)); }))); };
        auto dB = [&l] (const char* id, const char* name, float r) {
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (-r, r, .1f), 0.f,
                AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return (v > .04f ? "+" : "") + String (v, 1); }))); };
        pct ("roar", "Roar", 0);
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "Light", "Heavy" }, 1));
        pct ("warmth", "Warmth", 0); pct ("clarity", "Clarity", 0); pct ("growl", "Growl", 0, true); pct ("snarl", "Snarl", 0, true); pct ("body", "Body", 0, true); pct ("air", "Air", 0);
        pct ("hunt", "Hunt", 0); pct ("focus", "Focus", 0); pct ("mix", "Mix", 100); dB ("input", "Input", 24); dB ("output", "Output", 24);
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "live", 1 }, "Live", false, AudioParameterBoolAttributes().withAutomatable (false)));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "pride", 1 }, "Pride", false));
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { "pmode", 1 }, "Pride Mode", StringArray { "Subtle", "Balanced", "Extreme", "Highs", "Mids" }, 1));
        pct ("width", "Width", 50); pct ("tone", "Tone", 0);
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { "voices", 1 }, "Voices", StringArray { "0", "2", "4", "6", "8", "10", "12", "14", "16" }, 2));
        pct ("loose", "Loose", 50); pct ("blend", "Blend", 70); pct ("scatter", "Scatter", 0);
        return l;
    }

    void applyPreset (int i)
    {
        preset = i; const auto& pr = presets()[(size_t) i];
        for (auto* base : getParameters())
            if (auto* p = dynamic_cast<RangedAudioParameter*> (base))
            {
                const auto id = p->getParameterID(); if (id == "live" || id == "bypass") continue;
                float v = p->getDefaultValue();
                for (auto& kv : pr.v) if (id == String (kv.first) || (id == "voices" && kv.first == "lions")) v = p->convertTo0to1 (kv.first == "lions" ? kv.second * .5f : kv.second);
                p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture();
            }
    }

    const String getName() const override { return "ROAR"; }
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
        liveNow = *p_live > .5f; engine.prepare (rate, liveNow); setLatencySamples (engine.latency()); spare.setSize (1, jmax (32, maxBlock));
    }
    void releaseResources() override {}
    void reset() override { engine.reset(); }

    void processBlock (AudioBuffer<float>& b, MidiBuffer&) override
    {
        ScopedNoDenormals nd;
        if ((*p_live > .5f) != liveNow) triggerAsyncUpdate();                    // changing latency has to happen off the audio thread
        const int n = b.getNumSamples(), in = getMainBusNumInputChannels(), out = getMainBusNumOutputChannels();
        if (n == 0 || out == 0) return;
        roar::Params p;
        auto pc = [] (std::atomic<float>* v) { return v->load (std::memory_order_relaxed) * .01f; };
        p.roar = pc (p_roar); p.warmth = pc (p_warmth); p.clarity = pc (p_clarity); p.growl = pc (p_growl); p.snarl = pc (p_snarl); p.body = pc (p_body); p.air = pc (p_air); p.hunt = pc (p_hunt); p.focus = pc (p_focus);
        p.mix = pc (p_mix); p.input = *p_input; p.output = *p_output; p.heavy = *p_mode > .5f; p.live = liveNow; p.bypass = *p_bypass > .5f;
        p.pride = *p_pride > .5f; p.width_mode = (int) *p_pmode; p.width = pc (p_width); p.tone = pc (p_tone); p.voices = 2 * (int) *p_voices; p.loose = pc (p_loose); p.blend = pc (p_blend); p.scatter = pc (p_scatter);
        for (int at = 0; at < n;)
        {
            const int m = jmin (n - at, spare.getNumSamples()); float* l = b.getWritePointer (0) + at; float* r;
            if (out > 1) { r = b.getWritePointer (1) + at; if (in < 2) FloatVectorOperations::copy (r, l, m); }
            else { r = spare.getWritePointer (0); FloatVectorOperations::copy (r, l, m); }
            engine.process (l, r, m, p);
            if (out == 1) for (int i = 0; i < m; ++i) l[i] = .5f * (l[i] + r[i]);
            at += m;
        }
    }
    void processBlockBypassed (AudioBuffer<float>& b, MidiBuffer& m) override { processBlock (b, m); }

    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override;
    void getStateInformation (MemoryBlock& d) override
    {
        auto t = apvts.copyState(); t.setProperty ("preset", preset.load(), nullptr);
        if (auto x = t.createXml()) copyXmlToBinary (*x, d);
    }
    void setStateInformation (const void* d, int n) override
    {
        if (auto x = getXmlFromBinary (d, n)) if (x->hasTagName (apvts.state.getType()))
        { auto t = ValueTree::fromXml (*x); preset = jlimit (0, (int) presets().size() - 1, (int) t.getProperty ("preset", 0)); apvts.replaceState (t); }
    }
    std::atomic<float>* value (const String& id) { return raw[id]; }
    int uiWidth = 1120;

private:
    std::map<String, std::atomic<float>*> raw; AudioProcessorParameter* bypassParam = nullptr; std::atomic<bool> liveNow { false }; AudioBuffer<float> spare;
    std::atomic<float> *p_roar, *p_mode, *p_warmth, *p_clarity, *p_growl, *p_snarl, *p_body, *p_air, *p_hunt, *p_focus, *p_mix, *p_input, *p_output, *p_live, *p_bypass, *p_pride, *p_pmode, *p_width, *p_tone, *p_voices, *p_loose, *p_blend, *p_scatter;
    void handleAsyncUpdate() override
    {
        const bool want = *p_live > .5f; if (want == liveNow || getSampleRate() <= 0) return;
        suspendProcessing (true);
        { const ScopedLock sl (getCallbackLock()); engine.prepare (getSampleRate(), want); liveNow = want; }
        setLatencySamples (engine.latency()); suspendProcessing (false);
    }
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoarProcessor)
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

    // hand-drawn lettering (Tools/make_lettering.py), tinted here
    inline void word (Graphics& g, bool pride, Rectangle<float> r, Colour c, float shift)
    {
        const auto im = pride ? ImageCache::getFromMemory (BinaryData::word_pride_png, BinaryData::word_pride_pngSize) : ImageCache::getFromMemory (BinaryData::word_roar_png, BinaryData::word_roar_pngSize);
        g.setImageResamplingQuality (Graphics::highResamplingQuality); g.setColour (c);
        g.drawImage (im, r.translated (shift, shift), pride ? RectanglePlacement::centred : RectanglePlacement::xLeft | RectanglePlacement::yMid, true);
    }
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
class LionView : public Component, private Thread, private AsyncUpdater
{
public:
    explicit LionView (RoarProcessor& pr) : Thread ("ROAR lion"), proc (pr)
    {
        setOpaque (true); setInterceptsMouseClicks (false, false);
        auto load = [] (const void* d, int n) {
            auto im = ImageFileFormat::loadFrom (d, (size_t) n).convertedToFormat (Image::ARGB); Lion::Img o; o.w = im.getWidth(); o.h = im.getHeight(); o.px.resize ((size_t) (o.w * o.h));
            const Image::BitmapData b (im, Image::BitmapData::readOnly);
            for (int y = 0; y < o.h; ++y) for (int x = 0; x < o.w; ++x) o.px[(size_t) (y * o.w + x)] = b.getPixelColour (x, y).getARGB();
            return o; };
       #define ART(n) load (BinaryData::n, BinaryData::n##Size)
        lion.setArt (ART (lion_base_jpg), ART (lion_rim_png), ART (lion_mane_png), ART (lion_jaw_png), ART (lion_mouth_png), ART (lion_fangs_png), ART (lion_muzzle_png), ART (lion_eyes_png));
       #undef ART
        px.resize ((size_t) (Lion::W * Lion::H));
        draw();
        startThread (Priority::low);
    }
    ~LionView() override { signalThreadShouldExit(); notify(); stopThread (2000); cancelPendingUpdate(); }

    void paint (Graphics& g) override
    {
        wantedWidth = roundToInt ((float) getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor());
        const ScopedLock sl (lock); g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
        g.drawImage (im[front], getLocalBounds().toFloat());
    }
    float glowNow() const { return shownGlow; }
    void step (float dt)                                                        // one frame of the animation; true work happens in draw()
    {
        auto& m = proc.engine.meters; const auto b = m.beat.load(); quiet = b == lastBeat ? quiet + dt : 0.f; lastBeat = b;
        const bool playing = quiet < .15f; const float gr = playing ? m.gr.load() : 0.f, open = playing ? m.mouth.load() : 0.f;    // transport stopped: he settles
        const float want = gr < .25f ? 0.f : std::pow (jlimit (0.f, 1.f, gr / 23.f), .8f);
        auto ease = [dt] (float& v, float to, float up, float down) { v += (to - v) * (1.f - std::exp (-dt / (to > v ? up : down))); if (std::abs (v - to) < .0008f) v = to; };
        ease (jawLead, open, .016f, .022f); ease (pose.mouth, jawLead, .018f, .018f);     // two soft stages: no corners in the jaw's path
        ease (pose.mean, want, .10f, .60f); ease (pose.glow, want, .028f, .16f); ease (pose.wind, want, .16f, .55f);
        lion.advance (dt, pose); shownGlow = pose.glow;
    }
    void draw()
    {
        lion.setOutput (wantedWidth.load());
        lion.render (px.data(), Lion::W, pose);
        const int w = lion.width(), h = lion.height(), back = 1 - front;
        Image next;
        { const ScopedLock sl (lock); next = im[back]; }
        if (next.getWidth() != w) next = Image (Image::ARGB, w, h, false, SoftwareImageType());
        {
            Image::BitmapData b (next, Image::BitmapData::writeOnly);              // our pixels are already opaque ARGB
            for (int y = 0; y < h; ++y) std::memcpy (b.getLinePointer (y), px.data() + (size_t) y * Lion::W, (size_t) w * 4);
        }
        const ScopedLock sl (lock); im[back] = next; front = back;
    }
private:
    RoarProcessor& proc; Lion lion; Lion::Pose pose; Image im[2]; std::vector<uint32_t> px; int front = 0; CriticalSection lock; std::atomic<float> shownGlow { 0 }; std::atomic<int> wantedWidth { 1120 }; float jawLead = 0, quiet = 1.f; uint32_t lastBeat = 0;
    void handleAsyncUpdate() override { repaint(); }
    void run() override
    {
        double last = Time::getMillisecondCounterHiRes(); bool settled = false; int drawnWidth = 0;
        while (! threadShouldExit())
        {
            wait (100);                                                         // woken by the screen's own refresh
            if (threadShouldExit()) break;
            const double t = Time::getMillisecondCounterHiRes(); const float dt = (float) jmin (.1, (t - last) * .001);
            if (dt < .025f) continue;                                           // at most ~30 evenly spaced frames a second
            last = t;
            if (isShowingNow.load())
            {
                const float r0 = pose.mouth, m0 = pose.mean; step (dt);
                const bool still = pose.wind == 0.f && pose.glow == 0.f && pose.mouth == r0 && pose.mean == m0 && drawnWidth == wantedWidth.load();
                if (! (still && settled)) { drawnWidth = wantedWidth.load(); draw(); triggerAsyncUpdate(); }     // asleep: nothing is drawn, nothing is spent
                settled = still;
            }
        }
    }
public:
    std::atomic<bool> isShowingNow { true };
private:
    VBlankAttachment vblank { this, [this] { notify(); } };
};

//==============================================================================
class Knob : public Slider
{
public:
    enum Style { big, mini };
    Knob (RoarProcessor& p, const String& id, const String& labelText, Style st, const String& tip) : style (st), name (labelText)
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
        g.setColour (Colours::black.withAlpha (.8f)); auto s = showV ? param->getCurrentValueAsText() + (param->getLabel() == "dB" ? " dB" : "%") : name;
        g.drawText (s, text.translated (1, 1.2f), Justification::centred, false); g.setColour ((showV ? ui::mint : ui::bone).withMultipliedAlpha (op)); g.drawText (s, text, Justification::centred, false);
    }
private:
    Style style; String name; RangedAudioParameter* param; bool over = false, held = false, bip = false; std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

//==============================================================================
class RoarSlider : public Slider
{
public:
    explicit RoarSlider (RoarProcessor& p) : proc (p)
    {
        setSliderStyle (LinearHorizontal); setTextBoxStyle (NoTextBox, true, 0, 0); setSliderSnapsToMousePosition (false); setTooltip ("ROAR: how hard the vocal is compressed. The more he holds back, the wider he opens on every peak.");
        setTitle ("Roar"); att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "roar", *this); setDoubleClickReturnValue (true, 0); setMouseDragSensitivity (480);
    }
    float gr = 0;
    void startedDragging() override { held = true; } void stoppedDragging() override { held = false; repaint(); }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat(); const float y = b.getBottom() - 22.f, x0 = 26.f, x1 = b.getWidth() - 26.f, t = (float) valueToProportionOfLength (getValue()), x = x0 + t * (x1 - x0);
        auto put = [&] (const String& s, Rectangle<float> r, Colour c, Justification j) { g.setColour (Colours::black.withAlpha (.85f)); g.drawText (s, r.translated (1.2f, 1.5f), j, false); g.setColour (c); g.drawText (s, r, j, false); };
        auto top = b.withHeight (30.f).withTrimmedLeft (x0 - 4).withTrimmedRight (b.getWidth() - x1 - 4);
        ui::word (g, false, { x0 - 4.f, 0.f, 84.f, 31.f }, Colours::black.withAlpha (.85f), 1.4f); ui::word (g, false, { x0 - 4.f, 0.f, 84.f, 31.f }, ui::bone, 0);
        g.setFont (ui::font (22.f, false, .04f)); put (String (roundToInt (getValue())), top.withTrimmedLeft (92), ui::mint, Justification::centredLeft);
        put (gr > .05f ? "-" + String (gr, 1) + " dB" : "0.0 dB", top, gr > .05f ? ui::mint : ui::dust, Justification::centredRight);
        g.setFont (ui::font (14.f, false, .10f)); put ("GAIN REDUCTION", top.withTrimmedRight (74), ui::dust, Justification::centredRight);
        // a groove that swells to the right, like a jaw
        Path groove; groove.startNewSubPath (x0, y - 2); groove.lineTo (x1, y - 7); groove.quadraticTo (x1 + 9, y, x1, y + 7); groove.lineTo (x0, y + 2); groove.quadraticTo (x0 - 5, y, x0, y - 2); groove.closeSubPath();
        g.setColour (Colours::black.withAlpha (.72f)); g.fillPath (groove); g.setColour (ui::violet.withAlpha (.5f)); g.strokePath (groove, PathStrokeType (1.2f));
        if (t > .002f)
        {
            Graphics::ScopedSaveState ss (g); g.reduceClipRegion (Rectangle<float> (0, y - 14, x, 28).toNearestInt());
            g.setGradientFill (ColourGradient (Colour (0xff6b2a5c), x0, y, ui::mint, x1, y, false)); g.fillPath (groove, AffineTransform::scale (1.f, .62f, x0, y));
        }
        for (int i = 1; i < 10; ++i) { const float tx = x0 + (x1 - x0) * (float) i / 10.f; g.setColour (ui::bone.withAlpha (i == 5 ? .5f : .28f)); g.drawLine (tx, y + 10.f, tx, y + (i == 5 ? 16.f : 13.f), 1.2f); }
        // thumb: two fangs biting the groove
        for (int i = 2; i >= 1; --i) { g.setColour (ui::mint.withAlpha ((held ? .13f : .06f))); g.fillEllipse (Rectangle<float> (26.f + 11.f * (float) i, 38.f + 8.f * (float) i).withCentre ({ x, y })); }
        auto up = ui::fang (21.f, 15.f, .05f), dn = up; up.applyTransform (AffineTransform::rotation (MathConstants<float>::pi).translated (x, y - 20.f)); dn.applyTransform (AffineTransform::translation (x, y + 20.f));
        g.setColour (Colours::black.withAlpha (.45f)); g.fillPath (up, AffineTransform::translation (1.5f, 2.f)); g.fillPath (dn, AffineTransform::translation (1.5f, 2.f));
        ui::boneFill (g, up, held); ui::boneFill (g, dn, held);
    }
private:
    RoarProcessor& proc; bool held = false; std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

//==============================================================================
class Toggle : public Button
{
public:
    Toggle (RoarProcessor& p, const String& id, const String& t, const String& tip) : Button (t) { setClickingTogglesState (true); setTooltip (tip); att = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, id, *this); setWantsKeyboardFocus (false); }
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

// pick one of several (Light/Heavy, the five Pride modes)
class Choice : public Component, public SettableTooltipClient
{
public:
    Choice (RoarProcessor& p, const String& id, bool vert, const String& tip, float textSize) : vertical (vert), size (textSize), param (*dynamic_cast<AudioParameterChoice*> (p.apvts.getParameter (id))),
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

// the pride itself: every extra voice is a pair of eyes in the dark
class PrideEyes : public Component, public SettableTooltipClient
{
public:
    explicit PrideEyes (RoarProcessor& p) : proc (p), att (*p.apvts.getParameter ("voices"), [this] (float v) { pairs = roundToInt (v); repaint(); }) { att.sendInitialUpdate(); setTitle ("Voices"); setTooltip ("LIONS: how many lions roar with you, 2 at a time up to 16. Click or drag across the eyes."); setBufferedToImage (true); }
    bool on = false; int count() const { return pairs * 2; }
    void tick()                                                                 // the eyes drift with where each lion really is
    { bool moved = false; for (int i = 0; i < 16; ++i) { const float d = on && i < count() ? (proc.engine.lionAt (i) - roar::Pride::home (i)) * 7.f : 0.f; if (std::abs (d - off[i]) > .25f) { off[i] = d; moved = true; } } if (moved) repaint(); }
    void mouseDown (const MouseEvent& e) override { att.beginGesture(); down = pairs; first = pick (e); att.setValueAsPartOfGesture ((float) (first == pairs && pairs == 1 ? 0 : first)); }
    void mouseDrag (const MouseEvent& e) override { if (e.mouseWasDraggedSinceMouseDown()) att.setValueAsPartOfGesture ((float) (e.position.x < 6 && e.position.y < (float) getHeight() * .5f ? 0 : pick (e))); }
    void mouseUp (const MouseEvent&) override { att.endGesture(); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { if (std::abs (w.deltaY) > .01f) att.setValueAsCompleteGesture ((float) jlimit (0, 8, pairs + (w.deltaY > 0 ? 1 : -1))); }
    void paint (Graphics& g) override
    {
        Random r (12);
        for (int i = 0; i < 16; ++i)
        {
            const auto c = cell (i); const float s = c.getWidth() * (.27f + .05f * r.nextFloat()), dx = (r.nextFloat() - .5f) * 5.f + off[i], dy = (r.nextFloat() - .5f) * 8.f; const bool lit = on && i < count(), set = i < count();
            for (int e = -1; e <= 1; e += 2)
            {
                Path p; p.startNewSubPath (-s * .5f, -s * .22f); p.quadraticTo (s * .10f, -s * .34f, s * .5f, s * .24f); p.quadraticTo (-s * .16f, s * .56f, -s * .5f, -s * .22f); p.closeSubPath();
                p.applyTransform (AffineTransform::scale ((float) -e, 1.f).translated (c.getCentreX() + dx + (float) e * s * .60f, c.getCentreY() + dy));
                auto b = p.getBounds();
                if (lit) { g.setGradientFill (ColourGradient (ui::mint.withAlpha (.42f), b.getCentre(), ui::mint.withAlpha (0.f), b.getCentre().translated (s * 1.0f, 0), true)); g.fillEllipse (b.withSizeKeepingCentre (s * 2.f, s * 2.f)); g.setColour (Colour (0xffd9ffee)); g.fillPath (p); }
                else { g.setColour (set ? ui::mintDim.withAlpha (.55f) : ui::violet.withAlpha (.20f)); g.fillPath (p); }
            }
        }
    }
private:
    RoarProcessor& proc; float off[16] {}; ParameterAttachment att; int pairs = 0, down = 0, first = 0;
    Rectangle<float> cell (int i) const { const float w = (float) getWidth() / 8.f, h = (float) getHeight() / 2.f; return { w * (float) (i / 2), h * (float) (i % 2), w, h }; }     // each column is one left/right pair
    int pick (const MouseEvent& e) const { return jlimit (1, 8, 1 + (int) (e.position.x * 8.f / (float) jmax (1, getWidth()))); }
};

class ScatterSlider : public Slider
{
public:
    explicit ScatterSlider (RoarProcessor& p)
    {
        setSliderStyle (LinearHorizontal); setTextBoxStyle (NoTextBox, true, 0, 0); setSliderSnapsToMousePosition (false); setMouseDragSensitivity (260); setTitle ("Scatter"); setBufferedToImage (true); setWantsKeyboardFocus (false);
        setTooltip ("SCATTER: every lion wanders left and right on its own, further and faster as you turn it up. At 0 they snap back to their places."); att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "scatter", *this); setDoubleClickReturnValue (true, 0);
    }
    bool dimmed = false;
    void startedDragging() override { held = true; repaint(); } void stoppedDragging() override { held = false; repaint(); }
    void paint (Graphics& g) override
    {
        const float op = dimmed ? .45f : 1.f, y = (float) getHeight() * .5f, x0 = 74.f, x1 = (float) getWidth() - 44.f, t = (float) valueToProportionOfLength (getValue()), x = x0 + t * (x1 - x0);
        g.setFont (ui::font (15.f, false, .09f)); g.setColour (ui::bone.withMultipliedAlpha (op)); g.drawText ("SCATTER", 0, 0, 70, getHeight(), Justification::centredLeft, false);
        g.setColour ((t > 0 ? ui::mint : ui::dust).withMultipliedAlpha (op)); g.drawText (String (roundToInt (getValue())), getWidth() - 32, 0, 32, getHeight(), Justification::centredRight, false);
        auto groove = Rectangle<float> (x0, y - 3.f, x1 - x0, 6.f); g.setColour (Colours::black.withAlpha (.7f)); g.fillRoundedRectangle (groove, 3.f); g.setColour (ui::violet.withAlpha (.45f * op)); g.drawRoundedRectangle (groove, 3.f, 1.f);
        if (t > .003f) { g.setGradientFill (ColourGradient (Colour (0xff6b2a5c).withMultipliedAlpha (op), x0, y, ui::mint.withMultipliedAlpha (op), x1, y, false)); g.fillRoundedRectangle (groove.withRight (x).reduced (1.f, 1.5f), 1.5f); }
        if (held) { g.setColour (ui::mint.withAlpha (.16f)); g.fillEllipse (Rectangle<float> (24, 24).withCentre ({ x, y })); }
        auto f = ui::fang (19.f, 11.f, .05f); f.applyTransform (AffineTransform::translation (x, y + 9.f)); if (dimmed) { g.setColour (ui::dust.withAlpha (.5f)); g.fillPath (f); } else ui::boneFill (g, f, held);
    }
private:
    bool held = false; std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

class PrideSwitch : public Button
{
public:
    explicit PrideSwitch (RoarProcessor& p) : Button ("Pride") { setClickingTogglesState (true); setTooltip ("PRIDE: turns the widener and the lions on."); att = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "pride", *this); setWantsKeyboardFocus (false); }
    void paintButton (Graphics& g, bool over, bool) override
    {
        const bool on = getToggleState(); auto b = getLocalBounds().toFloat(); auto sw = b.removeFromBottom (26.f).withSizeKeepingCentre (58.f, 20.f);
        b = b.reduced (4.f, 5.f); if (on) for (int i = 1; i < 4; ++i) { g.setColour (ui::mint.withAlpha (.09f)); for (int k = 0; k < 4; ++k) ui::word (g, true, b.translated ((k & 1 ? 1.f : -1.f) * (float) i, (k & 2 ? 1.f : -1.f) * (float) i), ui::mint.withAlpha (.09f), 0); }
        ui::word (g, true, b, on ? Colour (0xffd9ffee) : (over ? ui::bone : ui::dust.withAlpha (.75f)), 0);
        g.setColour (Colours::black.withAlpha (.7f)); g.fillRoundedRectangle (sw, 10.f); g.setColour (on ? ui::mint : ui::violet.withAlpha (.7f)); g.drawRoundedRectangle (sw, 10.f, 1.3f);
        auto k = Rectangle<float> (14.f, 14.f).withCentre ({ on ? sw.getRight() - 10.f : sw.getX() + 10.f, sw.getCentreY() }); if (on) { g.setColour (ui::mint.withAlpha (.25f)); g.fillEllipse (k.expanded (4)); } g.setColour (on ? ui::mint : ui::dust); g.fillEllipse (k);
    }
private:
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> att;
};

// three ways of seeing the width, plus correlation and balance
class Scope : public Component, public SettableTooltipClient
{
public:
    explicit Scope (RoarProcessor& p) : proc (p) { setOpaque (true); setTooltip ("Click to switch view: polar dots, polar rays, Lissajous. Inside the 45 degree lines is safe in mono. Bars: correlation and left/right balance."); setTitle ("Stereo scope"); }
    int view = 0;
    void mouseDown (const MouseEvent&) override { view = (view + 1) % 3; repaint(); }
    void paint (Graphics& g) override
    {
        auto& m = proc.engine.meters; g.fillAll (Colour (0xff0a060e)); auto b = getLocalBounds().toFloat(); g.setColour (ui::violet.withAlpha (.45f)); g.drawRect (b, 1.f);
        auto bars = b.removeFromBottom (25.f).reduced (6, 2); b = b.reduced (4.f, 3.f);
        constexpr int N = roar::Meters::scopeN; const int w = m.sw.load (std::memory_order_acquire);
        const float mainPk = jmax (.02f, m.outL.load(), m.outR.load()); norm += (1.f / mainPk - norm) * .15f;
        g.setFont (ui::font (10.5f, false, .08f));
        if (view == 2)
        {
            const float R = b.getHeight() * .5f; auto c = b.getCentre(); g.setColour (ui::violet.withAlpha (.3f)); g.drawLine (c.x, c.y - R, c.x, c.y + R); g.drawLine (c.x - R, c.y, c.x + R, c.y);
            Path p; for (int i = 0; i < 700; ++i) { const auto k = (size_t) ((w - 700 + i + N) & (N - 1)); const float l = m.sL[k], r = m.sR[k]; Point<float> q (c.x + jlimit (-1.f, 1.f, (r - l) * .7f * norm) * R, c.y - jlimit (-1.f, 1.f, (l + r) * .7f * norm) * R); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
            g.setColour (ui::mint.withAlpha (.75f)); g.strokePath (p, PathStrokeType (.9f));
        }
        else
        {
            const float R = jmin (b.getHeight() - 2.f, b.getWidth() * .5f); const Point<float> o (b.getCentreX(), b.getBottom()); Path arc; arc.addCentredArc (o.x, o.y, R, R, 0, -MathConstants<float>::halfPi, MathConstants<float>::halfPi, true);
            g.setColour (ui::violet.withAlpha (.35f)); g.strokePath (arc, PathStrokeType (1.f)); g.setColour (ui::ember.withAlpha (.4f)); for (float s : { -.7071f, .7071f }) g.drawLine (o.x, o.y, o.x + s * R, o.y - .7071f * R, .8f);
            const int n = view == 0 ? 1000 : 90, st = view == 0 ? 1 : 16; Path rays;
            for (int i = 0; i < n; ++i)
            {
                float l = 0, r = 0; const int base = w - n * st + i * st;
                if (view == 0) { const auto k = (size_t) ((base + 2 * N) & (N - 1)); l = m.sL[k]; r = m.sR[k]; }
                else for (int j = 0; j < st; ++j) { const auto k = (size_t) ((base + j + 2 * N) & (N - 1)); const float a = m.sL[k], c = m.sR[k]; if (a * a + c * c > l * l + r * r) { l = a; r = c; } }
                const float mid = std::abs (l + r) * .7071f, side = (r - l) * .7071f * ((l + r) < 0 ? -1.f : 1.f), len = jmin (1.f, std::sqrt (mid * mid + side * side) * norm * .62f), ang = std::atan2 (side, mid + 1e-9f);
                if (len < .02f) continue; const Point<float> q (o.x + std::sin (ang) * len * R, o.y - std::cos (ang) * len * R);
                if (view == 0) { g.setColour ((std::abs (ang) > MathConstants<float>::pi * .25f ? ui::ember : ui::mint).withAlpha (.25f + .6f * (float) i / (float) n)); g.fillRect (q.x - .7f, q.y - .7f, 1.5f, 1.5f); }
                else { rays.startNewSubPath (o); rays.lineTo (q); }
            }
            if (view == 1) { g.setColour (ui::mint.withAlpha (.45f)); g.strokePath (rays, PathStrokeType (1.f)); }
        }
        corr += (m.corr - corr) * .3f; bal += (m.balance - bal) * .3f;
        auto bar = [&] (Rectangle<float> r, float v, const char* l, const char* rt, Colour c) {
            g.setColour (ui::dust); g.drawText (l, r.withWidth (12), Justification::centredLeft, false); g.drawText (rt, r.withLeft (r.getRight() - 12), Justification::centredRight, false); r = r.reduced (14, 0).withSizeKeepingCentre (r.getWidth() - 30, 3.f);
            g.setColour (ui::violet.withAlpha (.3f)); g.fillRect (r); g.setColour (ui::dust.withAlpha (.5f)); g.fillRect (r.getCentreX() - .5f, r.getY() - 2, 1.f, 7.f); g.setColour (c); g.fillEllipse (Rectangle<float> (7, 7).withCentre ({ r.getCentreX() + v * r.getWidth() * .5f, r.getCentreY() })); };
        bar (bars.removeFromTop (10.5f), corr, "-1", "+1", corr < 0 ? ui::ember : ui::mint); bar (bars, bal, "L", "R", ui::bone);
    }
private:
    RoarProcessor& proc; float norm = 1, corr = 1, bal = 0;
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
struct RoarLook : LookAndFeel_V4
{
    RoarLook()
    {
        setColour (PopupMenu::backgroundColourId, Colour (0xff160c18)); setColour (PopupMenu::textColourId, ui::bone); setColour (PopupMenu::headerTextColourId, ui::mint); setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff4a2145)); setColour (PopupMenu::highlightedTextColourId, ui::mint);
        setColour (TooltipWindow::backgroundColourId, Colour (0xf0160c18)); setColour (TooltipWindow::textColourId, ui::bone); setColour (TooltipWindow::outlineColourId, ui::violet);
    }
    Font getPopupMenuFont() override { return ui::font (18.f, false, .03f); }
};

class PresetBox : public Button
{
public:
    explicit PresetBox (RoarProcessor& p) : Button ("Presets"), proc (p) { setTooltip ("Presets"); setWantsKeyboardFocus (false);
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
    RoarProcessor& proc;
};

//==============================================================================
class RoarEditor : public AudioProcessorEditor, private Timer
{
public:
    static constexpr int W = 1120, artH = 630, H = 760;
    LionView lion;

    explicit RoarEditor (RoarProcessor& p) : AudioProcessorEditor (p), lion (p), proc (p),
        focus (p, "focus", "FOCUS", Knob::big, "FOCUS: finds the room noise and room tail in your recording and removes it, while holding on to the voice. It learns the room by itself as you play."),
        growl (p, "growl", "GROWL", Knob::big, "GROWL: breaths between words. Middle leaves them alone, left takes them away, right brings them up."),
        snarl (p, "snarl", "SNARL", Knob::big, "SNARL: the S and T sounds. Middle leaves them alone, left softens them, right sharpens them."),
        hunt (p, "hunt", "HUNT", Knob::big, "HUNT: lo-fi scream distortion. It follows how low or high the scream is and keeps out rumble, fizz and boxiness."),
        warmth (p, "warmth", "WARMTH", Knob::big, "WARMTH: tube-style thickness."), clarity (p, "clarity", "CLARITY", Knob::big, "CLARITY: catches harsh frequencies as they jump out and turns only those down."),
        body (p, "body", "BODY", Knob::big, "BODY: lows and low mids of the voice."), air (p, "air", "AIR", Knob::big, "AIR: open top end above the voice."),
        input (p, "input", "INPUT", Knob::mini, "Level going in. More input also means more compression."), mix (p, "mix", "MIX", Knob::mini, "MIX: blend with the untouched voice (after Focus, so the room noise stays gone)."), output (p, "output", "OUTPUT", Knob::mini, "Level going out."),
        loose (p, "loose", "LOOSE", Knob::mini, "LOOSE: how tightly the lions follow you. Low is a drilled double, high is a crowd."), blend (p, "blend", "BLEND", Knob::mini, "BLEND: how loud the lions are."),
        width (p, "width", "WIDTH", Knob::mini, "WIDTH: spreads the lead voice. In mono the added width cancels out completely."), tone (p, "tone", "TONE", Knob::mini, "TONE: trims lows and highs from the added width."),
        roarS (p), mode (p, "mode", false, "LIGHT: gentler, cleaner compression. HEAVY: aggressive compression with built-in grit.", 15.f), pmode (p, "pmode", true, "How the lead is widened. SUBTLE, BALANCED, EXTREME (roomy), HIGHS, MIDS.", 12.5f),
        live (p, "live", "LIVE", "LIVE: low delay for singing through the plugin. Focus is a little rougher in this mode, so switch it off for mixing."), bypass (p, "bypass", "BYPASS", "Bypass"), pride (p), eyes (p), scatter (p), scope (p),
        inBar (p.engine.meters.inL, p.engine.meters.inR, "IN"), outBar (p.engine.meters.outL, p.engine.meters.outR, "OUT"), box (p), tips (this, 700)
    {
        setLookAndFeel (&look); setOpaque (true);
        logo = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
        addAndMakeVisible (stage); stage.setInterceptsMouseClicks (false, true); stage.addAndMakeVisible (lion); stage.addAndMakeVisible (panel); stage.addAndMakeVisible (logoView); logoView.im = logo; logoView.setInterceptsMouseClicks (false, false); panel.setInterceptsMouseClicks (false, false); panel.setBufferedToImage (true); logoView.setBufferedToImage (true);
        for (Component* c : std::initializer_list<Component*> { &focus, &growl, &snarl, &hunt, &warmth, &clarity, &body, &air, &input, &mix, &output, &loose, &blend, &width, &tone, &roarS, &mode, &pmode, &live, &bypass, &pride, &eyes, &scatter, &scope, &inBar, &outBar, &box }) stage.addAndMakeVisible (*c);
        stage.setBounds (0, 0, W, H); lion.setBounds (0, 0, W, artH); panel.setBounds (0, artH, W, H - artH); logoView.setBounds (8, 1, 222, 84);
        Knob* L[] { &focus, &growl, &snarl, &hunt }; Knob* R[] { &warmth, &clarity, &body, &air };
        for (int i = 0; i < 4; ++i) { L[i]->setBounds (28, 88 + i * 115, 96, 110); R[i]->setBounds (W - 124, 84 + i * 116, 96, 110); }
        inBar.setBounds (6, 90, 18, 446); outBar.setBounds (W - 24, 90, 18, 446);
        box.setBounds (W - 254, 12, 242, 28); live.setBounds (W - 254, 45, 118, 22); bypass.setBounds (W - 130, 45, 118, 22);
        mode.setBounds (22, 576, 150, 32); input.setBounds (190, 556, 62, 70); roarS.setBounds (262, 548, 596, 80); mix.setBounds (872, 556, 62, 70); output.setBounds (942, 556, 62, 70);
        const int y = artH; pride.setBounds (14, y + 18, 150, 88); eyes.setBounds (178, y + 6, 344, 70); scatter.setBounds (186, y + 98, 332, 26); loose.setBounds (540, y + 24, 70, 84); blend.setBounds (614, y + 24, 70, 84); width.setBounds (706, y + 24, 70, 84); tone.setBounds (780, y + 24, 70, 84);
        pmode.setBounds (866, y + 10, 92, 110); scope.setBounds (968, y + 8, 134, 112);
        const int openAt = proc.uiWidth; setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) W / H); setResizeLimits (W * 6 / 10, H * 6 / 10, W * 2, H * 2);
        setSize (openAt, openAt * H / W); startTimerHz (30); timerCallback();
    }
    ~RoarEditor() override { stopTimer(); setLookAndFeel (nullptr); }
    void resized() override { proc.uiWidth = getWidth(); stage.setTransform (AffineTransform::scale ((float) getWidth() / (float) W)); }
    void paint (Graphics& g) override { g.fillAll (ui::night); }
    void refresh() { timerCallback(); }

private:
    struct Panel : Component
    {
        bool on = false; int voices = 0;
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat(); g.setGradientFill (ColourGradient (Colour (0xff1c0d1d), 0, 0, ui::night, 0, b.getHeight(), false)); g.fillRect (b);
            g.setGradientFill (ColourGradient ((on ? ui::mint : ui::magenta).withAlpha (on ? .16f : .10f), b.getWidth() * .3f, 0, Colours::transparentBlack, b.getWidth() * .3f, b.getHeight() * .9f, false)); g.fillRect (b);
            ColourGradient line (Colours::transparentBlack, 0, 0, Colours::transparentBlack, b.getWidth(), 0, false); line.addColour (.5, on ? ui::mint : ui::magenta.withAlpha (.7f)); g.setGradientFill (line); g.fillRect (0.f, 0.f, b.getWidth(), 1.5f);
            g.setFont (ui::font (15.f, false, .1f)); g.setColour (on ? ui::mint : ui::dust.withAlpha (.7f)); g.drawText (voices == 0 ? String ("WIDTH ONLY, NO LIONS") : String (voices) + " LIONS", Rectangle<float> (178, 78, 344, 18), Justification::centred, false);
            g.setColour (ui::violet.withAlpha (.25f)); for (float x : { 170.f, 530.f, 695.f, 858.f }) g.drawLine (x, 18, x, b.getHeight() - 18, 1.f);
        }
    };
    struct LogoView : Component { Image im; void paint (Graphics& g) override { g.setImageResamplingQuality (Graphics::highResamplingQuality); g.drawImage (im, getLocalBounds().toFloat(), RectanglePlacement::centred); } };

    RoarProcessor& proc; RoarLook look; Image logo; Component stage; Panel panel; LogoView logoView;
    Knob focus, growl, snarl, hunt, warmth, clarity, body, air, input, mix, output, loose, blend, width, tone; RoarSlider roarS; Choice mode, pmode; Toggle live, bypass; PrideSwitch pride; PrideEyes eyes; ScatterSlider scatter; Scope scope; LevelBar inBar, outBar; PresetBox box; TooltipWindow tips;
    int lastPreset = -1, idle = 9; uint32_t seenBeat = 0; float gr = 0;

    void timerCallback() override
    {
        lion.isShowingNow = isShowing(); const bool on = *proc.value ("pride") > .5f; const int v = 2 * (int) *proc.value ("voices");
        if (panel.on != on || panel.voices != v) { panel.on = on; panel.voices = v; panel.repaint(); }
        if (eyes.on != on) { eyes.on = on; eyes.repaint(); }
        auto dim = [] (auto& c, bool d) { if (c.dimmed != d) { c.dimmed = d; c.repaint(); } };
        dim (loose, ! on || v == 0); dim (scatter, ! on || v == 0); eyes.tick(); dim (blend, ! on || v == 0); dim (width, ! on); dim (tone, ! on); dim (pmode, ! on);
        const auto beat = proc.engine.meters.beat.load(); idle = beat == seenBeat ? idle + 1 : 0; seenBeat = beat; const float target = idle > 5 ? 0.f : proc.engine.meters.gr.load(); gr += (target - gr) * .4f; if (std::abs (gr - roarS.gr) > .04f) { roarS.gr = gr < .06f ? 0.f : gr; roarS.repaint(); }
        inBar.tick(); outBar.tick(); if (idle < 30) scope.repaint();
        if (lastPreset != proc.preset) { lastPreset = proc.preset; box.repaint(); }
    }
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoarEditor)
};

AudioProcessorEditor* RoarProcessor::createEditor() { return new RoarEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RoarProcessor(); }
