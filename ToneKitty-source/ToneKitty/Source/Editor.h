#pragma once
#include "Processor.h"
#include "World.h"
#include "Gear.h"
#include "Presets.h"
struct KittyLook : juce::LookAndFeel_V4 {
    KittyLook(); juce::Font getPopupMenuFont() override { return Assets::get().big (16.0f); } juce::Font getTextButtonFont (juce::TextButton&, int h) override { return Assets::get().big (juce::jmin (17.0f, (float) h * .5f)); } juce::Font getAlertWindowMessageFont() override { return Assets::get().thin (17.0f); } juce::Font getAlertWindowTitleFont() override { return Assets::get().big (20.0f); }
    void drawPopupMenuBackground (juce::Graphics&, int, int) override; void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override; void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
};
// Knob: film-strip hardware look, or the puffy pink header style when no strip is given
class Dial : public juce::Slider {
public:
    enum Kind { Strip, Fader, Puffy, Paw }; Dial (juce::AudioProcessorValueTreeState& s, const juce::String& id, Kind k, juce::Image strip = {}, juce::String lab = {}); void paint (juce::Graphics&) override; void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); } void mouseDown (const juce::MouseEvent&) override;
    juce::String label, pid; juce::Colour glow { 0xffff5f9b }; float meter = -1; bool bold = false;
private: Kind kind; juce::Image strip; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};
class Toggle : public juce::Button {
public: Toggle (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String text = {}); void paintButton (juce::Graphics&, bool, bool) override; juce::Image on, off; private: std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att; };
class KittyEditor;
class AmpStage : public juce::Component { public: AmpStage (KittyEditor&); void paint (juce::Graphics&) override; void resized() override; void rebuild(); private: KittyEditor& ed; juce::OwnedArray<Dial> knobs; juce::OwnedArray<Toggle> sws; juce::Image back; int amp = -1; };
class PedalView : public juce::Component { public: PedalView (KittyEditor&, int slot); void paint (juce::Graphics&) override; void resized() override; void rebuild(); void mouseDown (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; const int slot; int type = -1; bool hot = false; private: KittyEditor& ed; juce::OwnedArray<Dial> knobs; juce::Image img; bool lastOn = false; friend class KittyEditor; };
class PedalStage : public juce::Component, public juce::DragAndDropTarget { public: PedalStage (KittyEditor&); void paint (juce::Graphics&) override; void resized() override; void sync(); bool isInterestedInDragSource (const SourceDetails&) override { return true; } void itemDropped (const SourceDetails&) override; void itemDragMove (const SourceDetails&) override; void itemDragExit (const SourceDetails&) override; juce::OwnedArray<PedalView> slots; private: int slotAt (juce::Point<int>) const; KittyEditor& ed; };
class CabStage : public juce::Component { public: CabStage (KittyEditor&); void paint (juce::Graphics&) override; void resized() override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void sync(); private: juce::Rectangle<float> view() const; juce::Point<float> micPos (int) const; juce::Rectangle<int> micName (int) const; KittyEditor& ed; juce::OwnedArray<Dial> dials; juce::OwnedArray<Toggle> togs; juce::TextButton ir[2]; int held = -1; juce::String key; juce::Point<float> grab; std::unique_ptr<juce::FileChooser> ch; };
class EqStage : public juce::Component { public: EqStage (KittyEditor&); void paint (juce::Graphics&) override; void resized() override; private: KittyEditor& ed; juce::OwnedArray<Dial> f; std::unique_ptr<Toggle> on; juce::TextButton flat { "Flatten" }; };
class Dock : public juce::Component { public: Dock (KittyEditor&); void paint (juce::Graphics&) override; void resized() override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override; void sync(); void reveal(); private: juce::Rectangle<int> strip() const; int itemAt (juce::Point<int>) const; float itemW() const; int count() const; int catOf (int) const; void fill(); int next (int) const; void pick (int); std::vector<int> items; int cat = 0, lastKey = -2; bool moved_ = false; juce::TextButton chips[4]; KittyEditor& ed; float scroll = 0, scroll0 = 0; bool moved = false; int hover = -1; juce::TextButton left { "<" }, right { ">" }, load { "Load NAM" }, clear { "x" }; };
class KittyEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    explicit KittyEditor (KittyProcessor&); ~KittyEditor() override; void paint (juce::Graphics&) override; void resized() override; bool isInterestedInFileDrag (const juce::StringArray&) override; void filesDropped (const juce::StringArray&, int, int) override; void mouseDown (const juce::MouseEvent&) override;
    KittyProcessor& proc; int tab = 1; void setTab (int); int val (const juce::String& id) const { return (int) std::lround (proc.state.getRawParameterValue (id)->load()); } void chooseCapture(); void choosePedCaptures (int type); void refreshPedals() { pedS.repaint(); } void say (const juce::String&); juce::Image strip (const juce::String& n) { return Assets::get().image ("knob_" + n + ".png"); } void addPedal (int type); void putPedal (int slot, int type, bool defaults = true); void swapPedals (int a, int b); static constexpr int W = 1400, H = 900; World world;
    juce::Component root; bool manualClock = false; void advance (float dt); void restage(); std::vector<juce::Rectangle<float>> controls();
private:
    void timerCallback() override; void presetMenu(); void settingsMenu(); void drawHeader (juce::Graphics&); void tune();
    struct Canvas : juce::Component { KittyEditor& e; int layer; Canvas (KittyEditor& x, int l) : e (x), layer (l) { setInterceptsMouseClicks (false, false); } void paint (juce::Graphics&) override; };
    KittyLook look; Canvas back { *this, 0 }, front { *this, 1 }; struct Header : juce::Component { KittyEditor& e; Header (KittyEditor& x) : e (x) {} void paint (juce::Graphics& g) override { e.drawHeader (g); } void mouseDown (const juce::MouseEvent&) override; } header { *this };
    std::unique_ptr<Dial> in, gate, hum, out, tuneD, dblD; juce::TextButton tabs[4], ab { "A" }, prev { "<" }, next { ">" }, name, gear_ { "..." }; AmpStage ampS; PedalStage pedS; CabStage cabS; EqStage eqS; Dock dock; juce::Image logo, bg; juce::TooltipWindow tips { this, 600 }; std::unique_ptr<juce::FileChooser> chooser;
    float mL = 0, mR = 0, mI = 0, note = 0; juce::String noteName { "--" }; int tick = 0, bob = 99; double lastT = 0; juce::String toast; float toastT = 0, clipT = 0; juce::Image tunerDummy; std::vector<float> tbuf; std::vector<juce::Rectangle<int>> dirty;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KittyEditor)
};
