#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
// All pictures and fonts live in three small zips inside the plugin; each picture is decoded only when first shown, and kitty animations are dropped again when nobody has used them for a while.
struct Assets : public juce::DeletedAtShutdown {
    static constexpr int cell = 120; static Assets& get(); ~Assets() override { clearSingletonInstance(); } JUCE_DECLARE_SINGLETON (Assets, false)
    juce::Image image (const juce::String& name); juce::Image toon (int coat, int row); juce::Image fx; juce::Typeface::Ptr fat, narrow; juce::Font big (float h) const { return juce::Font (juce::FontOptions (fat).withHeight (h)); } juce::Font thin (float h) const { return juce::Font (juce::FontOptions (narrow).withHeight (h)); }
    void trim (const juce::String& keepA, const juce::String& keepB); void dropAll();
private:
    Assets(); std::vector<std::unique_ptr<juce::ZipFile>> packs; std::unique_ptr<juce::InputStream> open (const juce::String&); std::map<juce::String, juce::Image> cache; struct Strip { juce::Image im; juce::uint32 used = 0; }; std::map<int, Strip> strips; juce::uint32 swept = 0;
};
