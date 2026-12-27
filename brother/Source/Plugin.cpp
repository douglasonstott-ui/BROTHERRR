// Brother - plugin wrapper and interface.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <BinaryData.h>
#include "Engine.h"

using namespace juce;
using APVTS = AudioProcessorValueTreeState;


static String bandId (int b, const char* what) { return "b" + String (b) + what; }

static APVTS::ParameterLayout makeLayout()
{
    APVTS::ParameterLayout l;
    auto num = [&] (const String& id, const String& name, float lo, float hi, float def, float centre = 0, const String& unit = {})
    {
        NormalisableRange<float> r (lo, hi, 0.01f);
        if (centre > 0) r.setSkewForCentre (centre);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
               AudioParameterFloatAttributes().withLabel (unit)
                   .withStringFromValueFunction ([unit] (float v, int) { return String (v, std::abs (v) >= 100 ? 0 : 1) + " " + unit; })
                   .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); })));
    };
    auto flag = [&] (const String& id, const String& name, bool def)
    { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto choice = [&] (const String& id, const String& name, StringArray c, int def)
    { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def)); };

    flag ("compOn", "Comp On", true);
    choice ("compModel", "Comp Model", { "Manly", "Hard", "Chad" }, 0);
    num ("thresh", "Threshold", -48, 0, -18, 0, "dB");
    num ("ratio", "Ratio", 1.1f, 10, 2, 3, ": 1");
    num ("attack", "Attack", 0.1f, 100, 30, 15, "ms");
    num ("release", "Release", 30, 2000, 250, 300, "ms");
    num ("schpf", "SC Filter", 20, 500, 80, 100, "Hz");
    num ("drive", "Drive", 0, 100, 20, 0, "%");
    num ("mix", "Mix", 0, 100, 100, 0, "%");
    num ("width", "Width", 0, 150, 100, 0, "%");
    num ("makeup", "Makeup", -6, 18, 0, 0, "dB");

    for (int b = 0; b < brother::kBands; ++b)
    {
        const auto n = "Band " + String (b + 1) + " ";
        const float f = 30.0f * std::pow (16000.0f / 30.0f, b / float (brother::kBands - 1));
        flag (bandId (b, "on"), n + "On", false);
        choice (bandId (b, "type"), n + "Type", { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" }, 0);
        num (bandId (b, "freq"), n + "Freq", 20, 20000, f, 640, "Hz");
        num (bandId (b, "gain"), n + "Gain", -18, 18, 0, 0, "dB");
        num (bandId (b, "q"), n + "Q", 0.1f, 18, 1, 1.5f);
    }
    num ("tilt", "Tilt", -6, 6, 0, 0, "dB");
    num ("smooth", "Smooth", 0, 100, 0, 0, "%");

    flag ("limOn", "Limiter On", true);
    choice ("limModel", "Limiter Model", { "Full", "Slam", "Future" }, 0);
    num ("input", "Input", 0, 24, 0, 0, "dB");
    num ("limRelease", "Lim Release", 5, 1000, 100, 100, "ms");
    num ("ceiling", "Ceiling", -6, -0.6f, -1, 0, "dB");
    num ("color", "Color", 0, 100, 15, 0, "%");
    return l;
}

// ============================================================== processor
class BrotherProcessor : public AudioProcessor
{
public:
    BrotherProcessor()
        : AudioProcessor (BusesProperties().withInput ("In", AudioChannelSet::stereo()).withOutput ("Out", AudioChannelSet::stereo())),
          state (*this, nullptr, "Brother", makeLayout())
    {
        for (int b = 0; b < brother::kBands; ++b)
            bandPtr[(size_t) b] = { raw (bandId (b, "on")), raw (bandId (b, "type")), raw (bandId (b, "freq")),
                                    raw (bandId (b, "gain")), raw (bandId (b, "q")) };
        const char* ids[] = { "compOn", "compModel", "thresh", "ratio", "attack", "release", "schpf", "drive", "mix", "width",
                              "makeup", "tilt", "smooth", "limOn", "limModel", "input", "limRelease", "ceiling", "color" };
        for (size_t i = 0; i < global.size(); ++i) global[i] = raw (ids[i]);
    }

    void prepareToPlay (double sr, int) override
    {
        engine.prepare (sr);
        setLatencySamples (engine.latency());
    }
    void releaseResources() override {}
    void reset() override { engine.reset(); }

    bool isBusesLayoutSupported (const BusesLayout& b) const override
    {
        const auto out = b.getMainOutputChannelSet();
        return out == b.getMainInputChannelSet() && (out == AudioChannelSet::mono() || out == AudioChannelSet::stereo());
    }

    void processBlock (AudioBuffer<float>& buf, MidiBuffer&) override
    {
        ScopedNoDenormals noDenormals;
        const auto p = readParams();
        const bool stereo = buf.getNumChannels() > 1;
        auto* L = buf.getWritePointer (0);
        auto* R = stereo ? buf.getWritePointer (1) : nullptr;
        float peak = 0;
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            double l = L[i], r = stereo ? R[i] : L[i];
            engine.process (l, r, p);
            L[i] = (float) l;
            if (stereo) R[i] = (float) r;
            peak = jmax (peak, (float) std::abs (l), (float) std::abs (r));
            const auto w = writePos.load (std::memory_order_relaxed);
            scope[(size_t) (w % scope.size())].store ((float) (0.5 * (l + r)), std::memory_order_relaxed);
            writePos.store (w + 1, std::memory_order_release);
        }
        compGr.store ((float) engine.comp.gainReductionDb());
        limGr.store ((float) engine.limiter.gainReductionDb());
        outPeak.store (jmax (peak, outPeak.load()));
    }

    brother::Params readParams() const
    {
        auto v = [this] (int i) { return (double) global[(size_t) i]->load(); };
        brother::Params p;
        p.comp = { v (0) > 0.5, (brother::CompModel) (int) v (1), v (2), v (3), v (4), v (5), v (6),
                   v (7) / 100, v (8) / 100, v (9) / 100 };
        p.comp.makeup = v (10);
        for (size_t b = 0; b < brother::kBands; ++b)
        {
            const auto& s = bandPtr[b];
            p.bands[b] = { s[0]->load() > 0.5f, (brother::FilterType) (int) s[1]->load(), s[2]->load(), s[3]->load(), s[4]->load() };
        }
        p.tilt = v (11);
        p.smooth = v (12) / 100;
        p.lim = { v (13) > 0.5, (brother::LimModel) (int) v (14), v (15), v (16), v (17), v (18) / 100 };
        return p;
    }

    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "Brother"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}

    void getStateInformation (MemoryBlock& d) override
    {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, d);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size))
            if (xml->hasTagName (state.state.getType())) state.replaceState (ValueTree::fromXml (*xml));
    }

    APVTS state;
    std::array<std::atomic<float>, 4096> scope {};
    std::atomic<uint32> writePos { 0 };
    std::atomic<float> compGr { 0 }, limGr { 0 }, outPeak { 0 };

private:
    std::atomic<float>* raw (const String& id) { return state.getRawParameterValue (id); }
    std::array<std::array<std::atomic<float>*, 5>, brother::kBands> bandPtr {};
    std::array<std::atomic<float>*, 19> global {};
    brother::Engine engine;
};

// ============================================================== look
struct Theme
{
    bool dark;
    Colour skyTop, skyBottom, flame, accent, textTop, textBottom, capTop, capBottom, selected, ink, panel, glow, core;
};
static const Theme kHulk { false,
    Colour (0xffff4a10), Colour (0xff6a0303), Colour (0xffffd000), Colour (0xffffe100), Colour (0xfffffa50), Colour (0xffffc800),
    Colour (0xffff3b30), Colour (0xff9c0610), Colour (0xffd4141c), Colour (0xff160303), Colour (0xe0180406),
    Colour (0xffff9a00), Colour (0xfffff8c8) };
static const Theme kHollywood { true,
    Colour (0xff0a1c4a), Colour (0xff000004), Colour (0xff1450d0), Colour (0xff4cbcff), Colour (0xfff2faff), Colour (0xff48aaff),
    Colour (0xff1d3562), Colour (0xff04060d), Colour (0xff0a52d8), Colour (0xff010206), Colour (0xe4020409),
    Colour (0xff1466ff), Colour (0xffe4f4ff) };

// Jagged electric arc between two points (midpoint displacement with forks).
static void makeArc (std::vector<Path>& out, Point<float> a, Point<float> b, float jag, Random& rng, int forks)
{
    std::vector<Point<float>> pts { a, b };
    for (float amount = jag; amount > 1.2f; amount *= 0.55f)
    {
        std::vector<Point<float>> next;
        for (size_t i = 0; i + 1 < pts.size(); ++i)
        {
            const auto d = pts[i + 1] - pts[i];
            const float len = jmax (0.001f, d.getDistanceFromOrigin());
            const Point<float> normal (-d.y / len, d.x / len);
            next.push_back (pts[i]);
            next.push_back ((pts[i] + pts[i + 1]) * 0.5f + normal * ((rng.nextFloat() - 0.5f) * 2.0f * amount));
        }
        next.push_back (pts.back());
        pts.swap (next);
    }
    Path path;
    path.startNewSubPath (pts[0]);
    for (size_t i = 1; i < pts.size(); ++i) path.lineTo (pts[i]);
    out.push_back (path);
    for (int f = 0; f < forks; ++f)
    {
        const auto from = pts[(size_t) rng.nextInt ((int) pts.size() - 1)];
        const auto dir = (b - a).rotatedAboutOrigin ((rng.nextBool() ? 1.0f : -1.0f) * (0.4f + rng.nextFloat() * 0.7f));
        makeArc (out, from, from + dir * (0.18f + rng.nextFloat() * 0.25f), jag * 0.45f, rng, forks > 3 ? 1 : 0);
    }
}

static void drawArc (Graphics& g, const Theme& t, Point<float> a, Point<float> b, float width, int seed, int forks = 6)
{
    Random rng (seed);
    std::vector<Path> paths;
    makeArc (paths, a, b, a.getDistanceFrom (b) * 0.11f, rng, forks);
    for (size_t i = 0; i < paths.size(); ++i)
    {
        const float w = i == 0 ? width : width * 0.45f;
        const std::pair<float, Colour> layers[] = { { 7.0f, t.glow.withAlpha (0.10f) }, { 3.2f, t.glow.withAlpha (0.35f) },
                                                    { 1.5f, t.glow.brighter (0.4f) }, { 0.6f, t.core } };
        for (auto& [mult, colour] : layers)
        {
            g.setColour (colour);
            g.strokePath (paths[i], PathStrokeType (w * mult, PathStrokeType::mitered, PathStrokeType::rounded));
        }
    }
}

// Brush lettering with torn, spiky edges and a heavy black outline.
static void drawRagged (Graphics& g, const Theme& t, const Typeface::Ptr& face, const String& text,
                        Rectangle<float> area, float height, float tear, float outline)
{
    GlyphArrangement glyphs;
    glyphs.addFittedText (Font (FontOptions (face).withHeight (height)), text, (int) area.getX(), (int) area.getY(),
                          (int) area.getWidth(), (int) area.getHeight(), Justification::centred, 1, 0.6f);
    Path smooth, rough;
    glyphs.createPath (smooth);
    Random rng (text.hashCode64());                              // same tears on every repaint
    PathFlatteningIterator it (smooth, {}, 0.3f);
    Point<float> start;
    bool open = false;
    while (it.next())
    {
        const Point<float> a (it.x1, it.y1), b (it.x2, it.y2);
        if (! open) { rough.startNewSubPath (a); start = a; open = true; }
        const int steps = jmax (1, (int) (a.getDistanceFrom (b) / (tear * 2.2f)));
        for (int i = 1; i <= steps; ++i)
        {
            auto q = a + (b - a) * (i / (float) steps);
            q += Point<float> (rng.nextFloat() - 0.5f, rng.nextFloat() - 0.5f) * (tear * 1.6f);
            if (rng.nextInt (11) == 0) q.y += tear * 2.2f;        // the odd drip
            rough.lineTo (q);
        }
        if (it.closesSubPath || it.isLastInSubpath()) { rough.closeSubPath(); open = false; }
    }
    g.setColour (Colours::black);
    g.strokePath (rough, PathStrokeType (outline, PathStrokeType::curved, PathStrokeType::rounded));
    g.setGradientFill (ColourGradient (t.textTop, 0, area.getY(), t.textBottom, 0, area.getBottom(), false));
    g.fillPath (rough);
}

struct BrotherLook : LookAndFeel_V4
{
    BrotherLook() : brush (Typeface::createSystemTypefaceFor (BinaryData::KnewaveRegular_ttf, BinaryData::KnewaveRegular_ttfSize))
    { setTheme (false); }

    void setTheme (bool dark)
    {
        theme = dark ? kHollywood : kHulk;
        setColour (Slider::textBoxTextColourId, Colours::white);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Label::textColourId, theme.accent);
        setColour (ComboBox::backgroundColourId, theme.ink);
        setColour (ComboBox::outlineColourId, theme.accent);
        setColour (ComboBox::textColourId, Colours::white);
        setColour (ComboBox::arrowColourId, theme.accent);
        setColour (PopupMenu::backgroundColourId, theme.ink);
        setColour (PopupMenu::highlightedBackgroundColourId, theme.selected);
        setColour (ResizableWindow::backgroundColourId, theme.ink);
    }
    Theme theme = kHulk;
    Typeface::Ptr brush;

    void drawButtonText (Graphics& g, TextButton& b, bool, bool) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (8, 1);
        drawRagged (g, theme, brush, b.getButtonText(), r, jmin (32.0f, r.getHeight() * 0.95f), 0.5f, 3.4f);
    }

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
    {
        auto area = Rectangle<int> (x, y, w, h).toFloat().reduced (5);
        const float d = jmin (area.getWidth(), area.getHeight()), r = d / 2;
        const auto c = area.getCentre();
        const float angle = a0 + pos * (a1 - a0), alpha = s.isEnabled() ? 1.0f : 0.3f;
        const bool hot = s.isMouseOverOrDragging();
        const PathStrokeType round (4.0f, PathStrokeType::curved, PathStrokeType::rounded);

        Path track, value;
        track.addCentredArc (c.x, c.y, r - 2, r - 2, 0, a0, a1, true);
        value.addCentredArc (c.x, c.y, r - 2, r - 2, 0, a0, angle, true);
        g.setColour (Colours::white.withAlpha (0.10f * alpha));
        g.strokePath (track, round);
        g.setColour (theme.accent.withAlpha ((hot ? 0.35f : 0.18f) * alpha));
        g.strokePath (value, PathStrokeType (10.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (theme.accent.withAlpha (alpha));
        g.strokePath (value, round);

        auto cap = Rectangle<float> (d - 18, d - 18).withCentre (c);
        g.setColour (Colours::black.withAlpha (0.45f * alpha));
        g.fillEllipse (cap.translated (0, 4));
        g.setGradientFill (ColourGradient (theme.capTop.withAlpha (alpha), c.x, cap.getY(),
                                           theme.capBottom.withAlpha (alpha), c.x, cap.getBottom(), false));
        g.fillEllipse (cap);
        g.setColour (Colours::white.withAlpha ((hot ? 0.45f : 0.22f) * alpha));
        g.drawEllipse (cap.reduced (0.5f), 1.0f);

        // Pointer: a small electric arc from the centre to the rim.
        const float len = cap.getWidth() * 0.47f, z = len * 0.13f;
        Path zap;
        zap.startNewSubPath (c.x, c.y);
        zap.lineTo (c.x - z, c.y - len * 0.30f);
        zap.lineTo (c.x + z * 0.8f, c.y - len * 0.48f);
        zap.lineTo (c.x - z * 0.7f, c.y - len * 0.74f);
        zap.lineTo (c.x, c.y - len);
        zap.applyTransform (AffineTransform::rotation (angle, c.x, c.y));
        const std::pair<float, Colour> layers[] = { { 9.0f, theme.glow.withAlpha (0.35f) }, { 4.0f, theme.accent }, { 1.5f, theme.core } };
        for (auto& [width, colour] : layers)
        {
            g.setColour (colour.withMultipliedAlpha (alpha));
            g.strokePath (zap, PathStrokeType (width, PathStrokeType::mitered, PathStrokeType::rounded));
        }
    }

    void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1);
        const float round = r.getHeight() / 2;
        auto fill = b.getToggleState() ? theme.selected : theme.ink.withAlpha (0.88f);
        if (over) fill = fill.brighter (0.15f);
        if (down) fill = fill.darker (0.2f);
        g.setColour (fill); g.fillRoundedRectangle (r, round);
        if (b.getToggleState()) { g.setColour (theme.glow.withAlpha (0.45f)); g.drawRoundedRectangle (r, round, 4.0f); }
        g.setColour (theme.accent.withAlpha (b.getToggleState() || over ? 1.0f : 0.4f));
        g.drawRoundedRectangle (r, round, 1.4f);
    }
};

static const Theme& themeOf (const Component& c)
{
    if (auto* l = dynamic_cast<BrotherLook*> (&c.getLookAndFeel())) return l->theme;
    return kHulk;
}

// ============================================================== widgets
struct Knob : Component
{
    Knob() { slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
             slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
             label.setJustificationType (Justification::centred);
             label.setFont (FontOptions (14.0f, Font::bold));
             slider.setRepaintsOnMouseActivity (true);
             slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
             addAndMakeVisible (slider); addAndMakeVisible (label); }
    void attach (APVTS& s, const String& id, const String& text)
    {
        attachment.reset();
        label.setText (text, dontSendNotification);
        attachment = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
        if (auto* p = s.getParameter (id)) slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }
    void resized() override { auto r = getLocalBounds(); label.setBounds (r.removeFromTop (18)); slider.setBounds (r); }
    Slider slider; Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// Three position toggle switch bound to a choice parameter.
struct ModelSwitch : Component
{
    ModelSwitch (APVTS& s, const String& id, StringArray names)
        : attachment (*s.getParameter (id), [this] (float v) { show ((int) v); })
    {
        for (int i = 0; i < names.size(); ++i)
        {
            auto* b = buttons.add (new TextButton (names[i].toUpperCase()));
            b->onClick = [this, i] { attachment.setValueAsCompleteGesture ((float) i); };
            addAndMakeVisible (b);
        }
        attachment.sendInitialUpdate();
    }
    void show (int i)
    {
        for (int n = 0; n < buttons.size(); ++n) buttons[n]->setToggleState (n == i, dontSendNotification);
        if (onChange) onChange (i);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        const int w = r.getWidth() / buttons.size();
        for (auto* b : buttons) b->setBounds (r.removeFromLeft (w).reduced (3, 0));
    }
    OwnedArray<TextButton> buttons;
    std::function<void (int)> onChange;
    ParameterAttachment attachment;
};

struct PowerButton : TextButton
{
    PowerButton (APVTS& s, const String& id, const String& text) : TextButton (text)
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, id, *this);
    }
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

struct GrMeter : Component
{
    void set (float db)
    {
        const float next = jmax (db, value * 0.92f);
        if (std::abs (next - value) > 0.01f) { value = next < 0.02f ? 0.0f : next; repaint(); }
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const auto& t = themeOf (*this);
        g.setColour (t.ink); g.fillRoundedRectangle (r, 6);
        const float w = r.getWidth() * jlimit (0.0f, 1.0f, value / 18.0f);
        g.setGradientFill (ColourGradient (t.dark ? t.selected : t.accent, 0, 0, t.dark ? t.accent : t.selected, r.getWidth(), 0, false));
        g.fillRoundedRectangle (r.withWidth (w), 6);
        g.setColour (Colours::white);
        g.setFont (FontOptions (14.0f, Font::bold));
        g.drawText ("GAIN REDUCTION  " + String (value, 1) + " dB", r, Justification::centred);
    }
    float value = 0;
};

static void layRow (Rectangle<int> r, std::initializer_list<Component*> items)
{
    const int w = r.getWidth() / (int) items.size();
    for (auto* c : items) c->setBounds (r.removeFromLeft (w).reduced (6, 0));
}

static void paintPanel (Graphics& g, Component& c)
{
    const auto& t = themeOf (c);
    g.setColour (t.panel); g.fillRoundedRectangle (c.getLocalBounds().toFloat(), 18);
    g.setColour (t.accent.withAlpha (0.45f)); g.drawRoundedRectangle (c.getLocalBounds().toFloat().reduced (0.5f), 18, 1);
}

// ============================================================== compressor tab
struct CompPage : Component
{
    CompPage (BrotherProcessor& pr)
        : p (pr), model (pr.state, "compModel", { "Manly", "Hard", "Chad" }), power (pr.state, "compOn", "COMP ON")
    {
        const char* ids[]   = { "thresh", "ratio", "attack", "release", "makeup", "schpf", "drive", "mix", "width" };
        const char* names[] = { "THRESHOLD", "RATIO", "ATTACK", "RELEASE", "MAKEUP", "SC FILTER", "DRIVE", "MIX", "WIDTH" };
        for (int i = 0; i < 9; ++i) { k[i].attach (p.state, ids[i], names[i]); addAndMakeVisible (k[i]); }
        for (Component* c : { (Component*) &model, (Component*) &power, (Component*) &meter, (Component*) &about }) addAndMakeVisible (c);
        about.setJustificationType (Justification::centred);
        model.onChange = [this] (int m)
        {
            const char* text[] = { "Variable-mu style: soft knee, slow and thick, ratio grows as you push.",
                                   "Tube and iron style: firm, punchy, with transformer weight.",
                                   "Clean VCA style: fast, precise, with stereo width." };
            about.setText (text[m], dontSendNotification);
            k[8].setEnabled (m == 2);
        };
        model.attachment.sendInitialUpdate();
    }
    void paint (Graphics& g) override { paintPanel (g, *this); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        auto top = r.removeFromTop (44);
        power.setBounds (top.removeFromRight (130));
        model.setBounds (top.withTrimmedRight (20));
        about.setBounds (r.removeFromTop (34));
        layRow (r.removeFromTop (160), { &k[0], &k[1], &k[2], &k[3], &k[4] });
        r.removeFromTop (10);
        layRow (r.removeFromTop (140).reduced (90, 0), { &k[5], &k[6], &k[7], &k[8] });
        meter.setBounds (r.removeFromBottom (30));
    }
    BrotherProcessor& p;
    ModelSwitch model; PowerButton power; GrMeter meter; Label about; Knob k[9];
};

// ============================================================== EQ tab
struct Analyzer : Component
{
    Analyzer (BrotherProcessor& pr) : p (pr) { level.fill (-90.0f); setOpaque (true); }

    static constexpr float kMin = 20, kMax = 20000;
    float xFor (float f) const { return getWidth() * std::log (f / kMin) / std::log (kMax / kMin); }
    float fFor (float x) const { return kMin * std::pow (kMax / kMin, jlimit (0.0f, 1.0f, x / getWidth())); }
    float yFor (float db) const { return getHeight() * (0.5f - db / 40.0f); }          // EQ scale: +/-20 dB
    float dbFor (float y) const { return (0.5f - y / getHeight()) * 40.0f; }

    void update()
    {
        std::array<float, 8192> data {};
        const auto w = p.writePos.load (std::memory_order_acquire);
        for (uint32 i = 0; i < 4096; ++i) data[i] = p.scope[(size_t) ((w + i) % 4096)].load (std::memory_order_relaxed);
        window.multiplyWithWindowingTable (data.data(), 4096);
        fft.performFrequencyOnlyForwardTransform (data.data());

        const double sr = p.getSampleRate() > 0 ? p.getSampleRate() : 48000;
        for (size_t i = 0; i < level.size(); ++i)
        {
            const float t = i / float (level.size() - 1), f = kMin * std::pow (kMax / kMin, t);
            const float lo = f * 0.96f * 4096 / (float) sr, hi = f * 1.04f * 4096 / (float) sr;   // about 1/9 octave
            float sum = 0; int n = 0;
            for (int bin = (int) lo; bin <= (int) std::ceil (hi) && bin < 2048; ++bin) { sum += data[(size_t) bin] * data[(size_t) bin]; ++n; }
            float mag = std::sqrt (sum / (float) jmax (1, n)) / 1024.0f;
            if (hi - lo < 2.0f)   // fewer than two FFT bins here: interpolate so the low end stays smooth
            {
                const float at = f * 4096 / (float) sr;
                const int bin = (int) at;
                mag = jmap (at - (float) bin, data[(size_t) bin], data[(size_t) bin + 1]) / 1024.0f;
            }
            const float db = Decibels::gainToDecibels (mag, -90.0f) + 4.5f * std::log2 (f / 1000.0f);   // display slope
            level[i] += (db > level[i] ? 0.3f : 0.07f) * (jmax (db, -90.0f) - level[i]);
        }
        repaint();
    }

    void paint (Graphics& g) override
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        g.fillAll (Colour (0xff12030a));
        g.setFont (FontOptions (11.0f));
        for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
        {
            g.setColour (Colours::white.withAlpha (0.08f)); g.drawVerticalLine ((int) xFor (f), 0, H);
            g.setColour (Colours::white.withAlpha (0.4f));
            g.drawText (f < 1000 ? String ((int) f) : String ((int) f / 1000) + "k", (int) xFor (f) + 3, (int) H - 14, 40, 12, Justification::left);
        }
        for (float db : { -12.f, -6.f, 0.f, 6.f, 12.f })
        { g.setColour (Colours::white.withAlpha (db == 0 ? 0.25f : 0.08f)); g.drawHorizontalLine ((int) yFor (db), 0, W); }

        Path spec;
        auto pt = [&] (size_t i) { return Point<float> (W * i / float (level.size() - 1), H * jlimit (0.0f, 1.0f, -level[i] / 84.0f)); };
        spec.startNewSubPath (pt (0));
        for (size_t i = 1; i + 1 < level.size(); ++i) spec.quadraticTo (pt (i), (pt (i) + pt (i + 1)) / 2.0f);
        Path fill (spec);
        fill.lineTo (W, H); fill.lineTo (0, H); fill.closeSubPath();

        auto rainbow = [&] (float alpha)
        {
            ColourGradient c (Colour (0xffff1744).withAlpha (alpha), 0, 0, Colour (0xffb04dff).withAlpha (alpha), W, 0, false);
            c.addColour (0.2, Colour (0xffff8a00).withAlpha (alpha));
            c.addColour (0.4, Colour (0xffffe600).withAlpha (alpha));
            c.addColour (0.6, Colour (0xff2dff9a).withAlpha (alpha));
            c.addColour (0.8, Colour (0xff25c8ff).withAlpha (alpha));
            return c;
        };
        g.setGradientFill (rainbow (0.45f)); g.fillPath (fill);
        g.setGradientFill (rainbow (0.25f)); g.strokePath (spec, PathStrokeType (6));
        g.setGradientFill (rainbow (1.0f));  g.strokePath (spec, PathStrokeType (1.8f));

        // Combined EQ curve.
        const auto params = p.readParams();
        const double sr = p.getSampleRate() > 0 ? p.getSampleRate() : 48000;
        std::vector<brother::SvfCoefs> cs;
        for (auto& b : params.bands) if (b.on) cs.push_back (brother::SvfCoefs::make (b.type, b.freq, b.q, b.gain, sr));
        cs.push_back (brother::SvfCoefs::make (brother::FilterType::LowShelf, 900, 0.4, -params.tilt, sr));
        cs.push_back (brother::SvfCoefs::make (brother::FilterType::HighShelf, 900, 0.4, params.tilt, sr));
        Path curve;
        for (int x = 0; x <= getWidth(); x += 2)
        {
            double db = 0;
            for (auto& c : cs) db += c.magnitudeDb (fFor ((float) x), sr);
            const float y = yFor ((float) jlimit (-30.0, 30.0, db));
            if (x == 0) curve.startNewSubPath (0, y); else curve.lineTo ((float) x, y);
        }
        g.setColour (Colours::white); g.strokePath (curve, PathStrokeType (2.4f));

        for (int b = 0; b < brother::kBands; ++b)
        {
            const auto& s = params.bands[(size_t) b];
            if (! s.on) continue;
            auto dot = Rectangle<float> (20, 20).withCentre (node (s));
            g.setColour (Colour::fromHSV (b / (float) brother::kBands, 0.85f, 1.0f, 1.0f)); g.fillEllipse (dot);
            g.setColour (b == selected ? Colours::white : Colours::black); g.drawEllipse (dot, 2.5f);
            g.setColour (Colours::black); g.setFont (FontOptions (11.0f, Font::bold));
            g.drawText (String (b + 1), dot, Justification::centred);
        }
    }

    static bool hasGain (brother::FilterType t)
    { return t == brother::FilterType::Bell || t == brother::FilterType::LowShelf || t == brother::FilterType::HighShelf; }
    Point<float> node (const brother::BandParams& s) const
    { return { xFor ((float) s.freq), jlimit (10.0f, getHeight() - 10.0f, yFor (hasGain (s.type) ? (float) s.gain : 0.0f)) }; }

    void set (int b, const char* what, float v)
    {
        auto* par = p.state.getParameter (bandId (b, what));
        par->setValueNotifyingHost (par->convertTo0to1 (v));
    }
    void gesture (int b, bool begin)
    {
        for (auto* what : { "freq", "gain" })
        {
            auto* par = p.state.getParameter (bandId (b, what));
            if (begin) par->beginChangeGesture(); else par->endChangeGesture();
        }
    }
    int hit (Point<float> at) const
    {
        const auto params = p.readParams();
        for (int b = brother::kBands; --b >= 0;)
            if (params.bands[(size_t) b].on && node (params.bands[(size_t) b]).getDistanceFrom (at) < 13) return b;
        return -1;
    }
    void select (int b) { selected = b; if (onSelect) onSelect (b); repaint(); }

    void mouseDown (const MouseEvent& e) override
    {
        dragging = hit (e.position);
        if (dragging >= 0) { select (dragging); gesture (dragging, true); }
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (dragging < 0) return;
        set (dragging, "freq", fFor (e.position.x));
        if (hasGain (p.readParams().bands[(size_t) dragging].type))
            set (dragging, "gain", jlimit (-18.0f, 18.0f, dbFor (e.position.y)));
    }
    void mouseUp (const MouseEvent&) override { if (dragging >= 0) gesture (dragging, false); dragging = -1; }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (const int b = hit (e.position); b >= 0) { set (b, "on", 0); return; }
        const auto params = p.readParams();
        for (int b = 0; b < brother::kBands; ++b)
            if (! params.bands[(size_t) b].on)
            {
                set (b, "freq", fFor (e.position.x));
                set (b, "gain", jlimit (-18.0f, 18.0f, dbFor (e.position.y)));
                set (b, "type", 0); set (b, "q", 1); set (b, "on", 1);
                select (b);
                return;
            }
    }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (const int b = hit (e.position); b >= 0)
            set (b, "q", jlimit (0.1f, 18.0f, (float) p.readParams().bands[(size_t) b].q * std::pow (2.0f, w.deltaY)));
    }

    BrotherProcessor& p;
    dsp::FFT fft { 12 };
    dsp::WindowingFunction<float> window { 4096, dsp::WindowingFunction<float>::hann, false };
    std::array<float, 240> level {};
    int selected = 0, dragging = -1;
    std::function<void (int)> onSelect;
};

struct EqPage : Component
{
    EqPage (BrotherProcessor& pr) : p (pr), analyzer (pr)
    {
        for (int i = 0; i < brother::kBands; ++i) bandBox.addItem ("Band " + String (i + 1), i + 1);
        typeBox.addItemList ({ "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" }, 1);
        onButton.setClickingTogglesState (true);
        hint.setText ("Double-click: add / remove band.  Drag: move.  Scroll: width.", dontSendNotification);
        hint.setJustificationType (Justification::centred);
        tilt.attach (p.state, "tilt", "TILT");
        smooth.attach (p.state, "smooth", "SMOOTH");
        for (Component* c : std::initializer_list<Component*> { &analyzer, &bandBox, &typeBox, &onButton, &freq, &gain, &q, &tilt, &smooth, &hint })
            addAndMakeVisible (c);
        analyzer.onSelect = [this] (int b) { show (b); };
        bandBox.onChange = [this] { analyzer.select (bandBox.getSelectedId() - 1); };
        show (0);
    }
    void show (int b)
    {
        bandBox.setSelectedId (b + 1, dontSendNotification);
        typeAttach.reset(); onAttach.reset();
        typeAttach = std::make_unique<APVTS::ComboBoxAttachment> (p.state, bandId (b, "type"), typeBox);
        onAttach = std::make_unique<APVTS::ButtonAttachment> (p.state, bandId (b, "on"), onButton);
        freq.attach (p.state, bandId (b, "freq"), "FREQ");
        gain.attach (p.state, bandId (b, "gain"), "GAIN");
        q.attach (p.state, bandId (b, "q"), "Q");
    }
    void paint (Graphics& g) override { paintPanel (g, *this); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto bottom = r.removeFromBottom (112);
        hint.setBounds (r.removeFromBottom (22));
        analyzer.setBounds (r);
        auto select = bottom.removeFromLeft (150).reduced (4, 6);
        bandBox.setBounds (select.removeFromTop (28)); select.removeFromTop (6);
        typeBox.setBounds (select.removeFromTop (28)); select.removeFromTop (6);
        onButton.setBounds (select.removeFromTop (28));
        layRow (bottom.removeFromLeft (360), { &freq, &gain, &q });
        layRow (bottom.removeFromRight (250), { &tilt, &smooth });
    }
    BrotherProcessor& p;
    Analyzer analyzer;
    ComboBox bandBox, typeBox;
    TextButton onButton { "BAND ON" };
    Knob freq, gain, q, tilt, smooth;
    Label hint;
    std::unique_ptr<APVTS::ComboBoxAttachment> typeAttach;
    std::unique_ptr<APVTS::ButtonAttachment> onAttach;
};

// ============================================================== limiter tab
struct LimPage : Component
{
    LimPage (BrotherProcessor& pr)
        : p (pr), model (pr.state, "limModel", { "Full", "Slam", "Future" }), power (pr.state, "limOn", "LIMITER ON")
    {
        const char* ids[] = { "input", "limRelease", "color", "ceiling" };
        const char* names[] = { "INPUT", "RELEASE", "COLOR", "CEILING" };
        for (int i = 0; i < 4; ++i) { k[i].attach (p.state, ids[i], names[i]); addAndMakeVisible (k[i]); }
        for (Component* c : std::initializer_list<Component*> { &model, &power, &meter, &about, &peak, &safe }) addAndMakeVisible (c);
        for (Label* l : { &about, &peak, &safe }) l->setJustificationType (Justification::centred);
        peak.setFont (FontOptions (30.0f, Font::bold));
        safe.setText ("Ceiling protection stays on even when the limiter is off.", dontSendNotification);
        model.onChange = [this] (int m)
        {
            const char* text[] = { "Clean and open digital-controlled style mastering limiting.",
                                   "Optical stage into peak limiting with tube drive.",
                                   "Look-ahead analog style: smooth, relaxed release, light warmth." };
            const char* colour[] = { "COLOR", "TUBE DRIVE", "IRON" };
            about.setText (text[m], dontSendNotification);
            k[2].label.setText (colour[m], dontSendNotification);
        };
        model.attachment.sendInitialUpdate();
    }
    void refresh()
    {
        meter.set (p.limGr.load());
        held = jmax (p.outPeak.exchange (0), held * 0.97f);
        peak.setText ("OUT PEAK  " + String (Decibels::gainToDecibels (held, -90.0f), 1) + " dBFS", dontSendNotification);
    }
    void paint (Graphics& g) override { paintPanel (g, *this); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        auto top = r.removeFromTop (44);
        power.setBounds (top.removeFromRight (150));
        model.setBounds (top.withTrimmedRight (20));
        about.setBounds (r.removeFromTop (34));
        layRow (r.removeFromTop (200), { &k[0], &k[1], &k[2], &k[3] });
        peak.setBounds (r.removeFromTop (60));
        safe.setBounds (r.removeFromTop (26));
        meter.setBounds (r.removeFromBottom (30));
    }
    BrotherProcessor& p;
    ModelSwitch model; PowerButton power; GrMeter meter; Label about, peak, safe; Knob k[4];
    float held = 0;
};

// ============================================================== main view (fixed 1000x660, scaled by the editor)
class MainView : public Component, private Timer
{
public:
    MainView (BrotherProcessor& pr) : p (pr), comp (pr), eq (pr), lim (pr)
    {
        setOpaque (true);
        const char* names[] = { "COMPRESSOR", "EQ", "LIMITER" };
        for (int i = 0; i < 3; ++i)
        {
            tabs[i].setButtonText (names[i]);
            tabs[i].onClick = [this, i] { showTab (i); };
            addAndMakeVisible (tabs[i]);
        }
        addChildComponent (comp); addChildComponent (eq); addChildComponent (lim);
        theme.setClickingTogglesState (true);
        theme.setButtonText ("DARK");
        theme.onClick = [this] { p.state.state.setProperty ("dark", theme.getToggleState(), nullptr); applyTheme(); };
        addAndMakeVisible (theme);
        setSize (1000, 660);
        showTab (0);
        startTimerHz (60);
    }

    void showTab (int i)
    {
        Component* pages[] = { &comp, &eq, &lim };
        for (int n = 0; n < 3; ++n)
        {
            tabs[n].setToggleState (n == i, dontSendNotification);
            if (n != i) pages[n]->setVisible (false);
        }
        if (! pages[i]->isVisible()) Desktop::getInstance().getAnimator().fadeIn (pages[i], 160);
    }

    void paint (Graphics& g) override
    {
        if (background.isNull() || backgroundDark != themeOf (*this).dark) drawBackground();
        g.drawImage (background, getLocalBounds().toFloat());
    }

    void applyTheme()
    {
        const bool dark = p.state.state.getProperty ("dark", false);
        theme.setToggleState (dark, dontSendNotification);
        if (auto* l = dynamic_cast<BrotherLook*> (&getLookAndFeel()); l != nullptr && l->theme.dark != dark)
        {
            l->setTheme (dark);
            if (auto* parent = getParentComponent()) parent->sendLookAndFeelChange();
            repaint();
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        r.removeFromTop (78);
        auto bar = r.removeFromTop (38).reduced (220, 0);
        for (int i = 0; i < 3; ++i) tabs[i].setBounds (bar.removeFromLeft (bar.getWidth() / (3 - i)).reduced (4, 0));
        r.removeFromTop (14);
        r = r.reduced (26, 0).withTrimmedBottom (6);             // leave room for the lightning
        comp.setBounds (r); eq.setBounds (r); lim.setBounds (r);
        theme.setBounds (getWidth() - 96, 10, 84, 30);
    }

private:
    // Drawn once per theme into an image, so animation never repaints the artwork.
    void drawBackground()
    {
        const float W = 1000, H = 660;
        const auto& t = themeOf (*this);
        backgroundDark = t.dark;
        background = Image (Image::RGB, 2000, 1320, true);
        Graphics g (background);
        g.addTransform (AffineTransform::scale (2.0f));
        g.setGradientFill (ColourGradient (t.skyTop, W / 2, 0, t.skyBottom, W / 2, H, false));
        g.fillAll();

        Random rng (7);                                            // ragged flames
        for (int layer = 0; layer < 3; ++layer)
        {
            const float base = 190.0f + layer * 215.0f;
            Path flame;
            flame.startNewSubPath (0, base + 90);
            for (float x = 0; x < W + 30; x += 22)
            {
                const float tip = base - 40 - rng.nextFloat() * 130;
                flame.quadraticTo (x + 2, base - 10, x + 8 + rng.nextFloat() * 16, tip);
                flame.quadraticTo (x + 12, base - 20, x + 22, base + rng.nextFloat() * 30);
            }
            flame.lineTo (W, base + 90);
            flame.closeSubPath();
            g.setGradientFill (ColourGradient (t.flame.withAlpha (t.dark ? 0.45f : 0.75f), 0, base - 140,
                                               t.flame.withAlpha (0.0f), 0, base + 90, false));
            g.fillPath (flame);
        }

        const float arcs[][5] = {   // x1 y1 x2 y2 width
            { 0, 0, 28, 660, 3.0f }, { 1000, 40, 968, 660, 3.0f }, { 0, 150, 330, 30, 2.2f }, { 1000, 170, 668, 30, 2.2f },
            { 120, 0, 8, 420, 1.8f }, { 880, 0, 996, 430, 1.8f }, { 36, 660, 0, 300, 1.4f }, { 964, 660, 1000, 320, 1.4f } };
        int seed = 11;
        for (auto& a : arcs) drawArc (g, t, { a[0], a[1] }, { a[2], a[3] }, a[4], seed += 37);

        auto* look = dynamic_cast<BrotherLook*> (&getLookAndFeel());
        if (look != nullptr)
            drawRagged (g, t, look->brush, "BROTHER", { 290, 4, 420, 82 }, 84, 2.0f, 13.0f);
    }

    void timerCallback() override
    {
        if (! isShowing()) return;                              // no drawing work while the window is hidden
        applyTheme();                                           // also picks up a theme restored with a project
        if (eq.isVisible()) eq.analyzer.update();
        if (comp.isVisible()) comp.meter.set (p.compGr.load());
        if (lim.isVisible()) lim.refresh();
    }

    BrotherProcessor& p;
    Image background;
    bool backgroundDark = false;
    TextButton theme;
    TextButton tabs[3];
    CompPage comp; EqPage eq; LimPage lim;
};

// ============================================================== editor (resizable window)
class BrotherEditor : public AudioProcessorEditor
{
public:
    BrotherEditor (BrotherProcessor& pr) : AudioProcessorEditor (pr), view (pr)
    {
        setLookAndFeel (&look);
        addAndMakeVisible (view);
        setResizable (true, true);
        setResizeLimits (750, 495, 1500, 990);
        getConstrainer()->setFixedAspectRatio (1000.0 / 660.0);
        setSize (1000, 660);
    }
    ~BrotherEditor() override { setLookAndFeel (nullptr); }
    void resized() override { view.setTransform (AffineTransform::scale (getWidth() / 1000.0f)); }

private:
    BrotherLook look;
    MainView view;
};

AudioProcessorEditor* BrotherProcessor::createEditor() { return new BrotherEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BrotherProcessor(); }
