#pragma once
#include <juce_core/juce_core.h>
// Where to find highly downloaded captures of the real gear behind each amp and drive pedal. TONE3000 captures may be used freely but not
// passed on by anyone except their maker, so ToneKitty opens the page and picks up what you download instead of shipping copies.
namespace caplinks {
struct Pick { const char* title; const char* slug; };
struct Gear { const char* id; const char* search; std::vector<Pick> picks; };
inline const std::vector<Gear>& all() {
    static const std::vector<Gear> g {
        { "twin", "fender twin reverb", {} }, { "basement", "fender bassman", {} },
        { "remorse", "fender deluxe reverb", { { "Deluxe Reverb (A2)", "fender-deluxe-reverb-a2-65227" } } },
        { "superlard", "marshall plexi", {} },
        { "jcmate", "marshall jcm800", { { "JMP 100 / 2203 JCM800 1975, drive (A2)", "marshall-jmp-100-2203-jcm800-1975-drive-a2-98643" }, { "JCM800 with V30 1960 cab (speaker included)", "marshall-jcm800-v30-1960-87735" } } },
        { "acdirty", "vox ac30", { { "1964 AC30 Top Boost, edge of breakup (A2)", "1964-vox-ac30-top-boost-super-twin-edge-of-breakup-a2-82521" } } },
        { "wrecked", "mesa dual rectifier", { { "Dual Rectifier Rev G 1998, full gain pack: 30 captures, best fit for the GAIN knob", "mesa-dual-rectifier-rev-g-1998-full-gain-pack-70207" }, { "Triple Rectifier Rev G 1998, 8 gain steps (speaker included)", "mesa-triple-rectifier-rev-g-1998-w-os-412-79013" }, { "Dual Rectifier 2025, amp head", "mesa-dual-rectifier-2025-45026" }, { "90s Dual Rectifier Red Modern with V30 (speaker included)", "mesa-90s-dual-rectifier-red-modern-v30-87866" } } },
        { "question", "mesa mark iic", {} },
        { "fiddy", "peavey 5150", { { "5150 with Mesa 4x12 (speaker included)", "full-rig-peavey-5150-mesa-4x12-32868" } } },
        { "slow", "soldano slo 100", {} }, { "clementine", "orange rockerverb", {} }, { "blt", "friedman be100", {} }, { "eggstasy", "bogner ecstasy", {} }, { "unleaded", "diezel vh4", {} }, { "powerbawl", "engl powerball", {} }, { "lowatt", "hiwatt dr103", {} }, { "dumbbell", "dumble overdrive special", {} },
        { "snorus", "roland jc-120", { { "JC-120B Jazz Chorus (speaker included)", "roland-jc-120b-jazz-chorus-10912" } } },
        { "ironpurr", "laney ironheart", {} }, { "degenerator", "revv generator 120", {} }, { "sixtyfive", "peavey 6505", {} },
        { "evhiss", "evh 5150 iii", { { "5150 III Ivory full pack: 28 captures, amp head", "evh-5150iii-ivory-full-pack-88689" } } },
        { "driftpaw", "driftwood purple nightmare", {} }, { "kspurr", "ksr ceres", {} }, { "djentlecat", "djent", {} },
        { "svtabby", "ampeg svt", { { "SVT Classic with 6x10 (speaker included)", "ampeg-svt-classic-with-6x10-28202" } } },
        { "purrtaflex", "ampeg b-15", {} }, { "catlien", "gallien krueger 800rb", {} }, { "aguilpurr", "aguilar db 751", {} }, { "darkclaws", "darkglass microtubes 900", {} },
        { "screamer", "tube screamer", { { "TS9 Tube Screamer", "ibanez-ts9-tube-screamer-86314" } } }, { "klown", "klon centaur", {} }, { "blues", "boss blues driver", {} }, { "ocduh", "fulltone ocd", {} }, { "imprecise", "horizon precision drive", {} }, { "ratatouille", "proco rat", {} }, { "torsion", "boss ds-1", {} }, { "meddle", "boss hm-2", {} }, { "muffin", "big muff", {} }, { "farce", "fuzz face", {} } };
    return g;
}
inline const Gear* find (const juce::String& id) { for (auto& g : all()) if (id == g.id) return &g; return nullptr; }
inline juce::String page (const Pick& p) { return juce::String ("https://www.tone3000.com/tones/") + p.slug; }
inline juce::String search (const Gear& g) { return "https://www.tone3000.com/search?q=" + juce::String (g.search).replace (" ", "+") + "&order=downloads-all-time"; }
}
