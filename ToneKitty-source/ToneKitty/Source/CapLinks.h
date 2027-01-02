#pragma once
#include <juce_core/juce_core.h>
// Where to find highly downloaded captures of the real gear behind each amp and drive pedal. TONE3000 captures may be used freely but not
// passed on by anyone except their maker, so ToneKitty opens the page and picks up what you download instead of shipping copies.
namespace caplinks {
struct Pick { const char* title; const char* slug; };
struct Gear { const char* id; const char* search; std::vector<Pick> picks; };
inline const std::vector<Gear>& all() {
    static const std::vector<Gear> g {
        { "twin", "fender twin reverb", { { "'65 Twin Reverb Reissue (speaker included)", "fender-65-twin-reverb-reissue-2x12-combo-89797" } } }, { "basement", "fender bassman", { { "Tweed Bassman 5F6A 1957, edge of breakup", "fender-tweed-bassman-5f6a-1957-edge-of-breakup-124356" }, { "Bassman 50", "fender-bassman-50-052-1882" } } },
        { "remorse", "fender deluxe reverb", { { "Deluxe Reverb (A2)", "fender-deluxe-reverb-a2-65227" } } },
        { "superlard", "marshall plexi", { { "JMP-50 Lead 1969 Plexi A2 (speaker included)", "marshall-jmp-50-lead-1969-plexi-a2-65578" }, { "JTM-100 Black Flag 1967, crunch", "marshall-jtm-100-black-flag-1967-crunch-124373" } } },
        { "jcmate", "marshall jcm800", { { "JMP 100 / 2203 JCM800 1975, drive (A2)", "marshall-jmp-100-2203-jcm800-1975-drive-a2-98643" }, { "JCM800 with V30 1960 cab (speaker included)", "marshall-jcm800-v30-1960-87735" } } },
        { "acdirty", "vox ac30", { { "1964 AC30 Top Boost, edge of breakup (A2)", "1964-vox-ac30-top-boost-super-twin-edge-of-breakup-a2-82521" } } },
        { "wrecked", "mesa dual rectifier", { { "Dual Rectifier Rev G 1998, full gain pack: 30 captures, best fit for the GAIN knob", "mesa-dual-rectifier-rev-g-1998-full-gain-pack-70207" }, { "Triple Rectifier Rev G 1998, 8 gain steps (speaker included)", "mesa-triple-rectifier-rev-g-1998-w-os-412-79013" }, { "Dual Rectifier 2025, amp head", "mesa-dual-rectifier-2025-45026" }, { "90s Dual Rectifier Red Modern with V30 (speaker included)", "mesa-90s-dual-rectifier-red-modern-v30-87866" } } },
        { "question", "mesa mark iic", { { "Mark IIC+, the most downloaded", "mesa-boogie-mark-iic-41228" }, { "Mark IIC+, second pack", "mesa-boogie-mark-iic-79375" } } },
        { "fiddy", "peavey 5150", { { "5150 with Mesa 4x12 (speaker included)", "full-rig-peavey-5150-mesa-4x12-32868" } } },
        { "slow", "soldano slo 100", { { "SLO-100, amp head", "soldano-slo-100-107590" }, { "SLO-100 Drive (speaker included)", "soldano-slo-100-drive-108393" }, { "SLO 100: 20 captures (speaker included)", "soldano-slo-100-46269" } } }, { "clementine", "orange rockerverb", { { "Rockerverb 100 MkIII v2", "orange-rockerverb-100-mkiii-v2-89001" }, { "Rockerverb 50 full rig (speaker included)", "orange-rockerverb-50-full-rig-28956" } } }, { "blt", "friedman be100", { { "BE-100 Deluxe, BE channel drive (speaker included)", "friedman-be-100-deluxe-be-channel-drive-117833" } } }, { "eggstasy", "bogner ecstasy", { { "Ecstasy 101B (speaker included)", "bogner-ecstasy-101b-106431" }, { "Ecstasy 101B archive (speaker included)", "bogner-ecstasy-101b-archive-68715" } } }, { "unleaded", "diezel vh4", { { "VH4 high gain pack: 15 captures, amp head", "diezel-vh4-higain-pack-79323" } } }, { "powerbawl", "engl powerball", { { "Powerball II, 40 captures: every channel at gain 1 to 10, best fit for the GAIN knob", "engl-powerball-ii-101409" } } }, { "lowatt", "hiwatt dr103", { { "Custom 100 DR103 1974: 13 captures, amp head", "hiwatt-custom-100-dr-103-1974-6233" } } }, { "dumbbell", "dumble overdrive special", { { "Overdrive Special clone: clean and overdrive, amp head", "dumble-overdrive-special-94" }, { "ODS #102 select pack", "dumble-overdrive-special-102-select-pack-1725" } } },
        { "snorus", "roland jc-120", { { "JC-120B Jazz Chorus (speaker included)", "roland-jc-120b-jazz-chorus-10912" } } },
        { "ironpurr", "laney ironheart", {} }, { "degenerator", "revv generator 120", { { "Generator 120 MkIII Red, preamp", "revv-generator-120-mk-iii-red-35141" }, { "Generator 120 MkIII", "revv-generator-120-mkiii-34266" } } }, { "sixtyfive", "peavey 6505", { { "6505+: 13 captures, amp head", "peavey-6505-77115" } } },
        { "evhiss", "evh 5150 iii", { { "5150 III Ivory full pack: 28 captures, amp head", "evh-5150iii-ivory-full-pack-88689" } } },
        { "driftpaw", "driftwood purple nightmare", { { "Purple Nightmare at several gain settings, amp head", "driftwood-purple-nightmare-709" }, { "Purple Nightmare, both channels, with and without boost", "driftwood-purple-nightmare--1796" } } }, { "kspurr", "ksr ceres", {} }, { "djentlecat", "djent", {} },
        { "svtabby", "ampeg svt", { { "SVT Classic with 6x10 (speaker included)", "ampeg-svt-classic-with-6x10-28202" } } },
        { "purrtaflex", "ampeg b-15", {} }, { "catlien", "gallien krueger 800rb", { { "RB800: 19 captures, amp head", "gallien-krueger-rb800-070-2694" } } }, { "aguilpurr", "aguilar db 751", { { "DB 751 with Darkglass Vintage Deluxe in front", "darkglass-vintage-deluxe-27696" } } }, { "darkclaws", "darkglass microtubes 900", { { "Microtubes 900v2 Drive, amp head", "aaf-darkglass-microtubes-900v2-drive-6671" } } },
        { "screamer", "tube screamer", { { "TS9 Tube Screamer", "ibanez-ts9-tube-screamer-86314" } } }, { "klown", "klon centaur", { { "Silver Klon Centaur, low gain boost", "klon-centaur-silver-2599" }, { "Clon de armadura: 12 captures of a Klon-type pedal", "clon-de-armadura-104562" } } }, { "blues", "boss blues driver", {} }, { "ocduh", "fulltone ocd", { { "Fulltone OCD", "fulltone-ocd-distortion-pedal-102967" } } }, { "imprecise", "horizon precision drive", {} }, { "ratatouille", "proco rat", { { "90s RAT, 49 captures: 7 distortion x 7 filter settings", "proco-rat-36551" } } }, { "torsion", "boss ds-1", { { "DS-1: 14 captures", "boss-ds-1-distortion-pedal-103172" } } }, { "meddle", "boss hm-2", { { "1986 Japanese HM-2: 11 captures", "boss-hm-2-1986-6778" } } }, { "muffin", "big muff", {} }, { "farce", "fuzz face", {} } };
    return g;
}
// Cabs: impulse responses of the real thing
inline const std::vector<Gear>& cabs() {
    static const std::vector<Gear> g {
        { "wreck412", "mesa 4x12 v30", { { "Mesa Oversized 4x12 V30 (the most downloaded)", "mesa-oversized-4x12-v30-84863" }, { "2002 Mesa 4x12 V30, SM57 in 168 positions", "celestion-vintage-30-2002-mesa-boogie-4x12-sm57-45023" } } },
        { "eh412", "marshall 1960", { { "Marshall 1960BV, V30 and G12T75", "marshall-1960bv-v30-and-g12t75-51086" }, { "Marshall 4x12 V30", "marshall-4x12-v30-ir-2129" } } },
        { "basket412", "greenback 4x12", { { "Marshall 1960TV, UK Greenbacks: 72 positions", "uk-greenback-marshall-1960tv-4x12-m201-75087" }, { "Marshall G12M Greenback 4x12", "marshall-g12m-greenback-8-ohm-4x12-xr-ir-pack-98754" } } },
        { "twin212", "fender twin 2x12", {} }, { "remorse112", "fender deluxe 1x12", {} }, { "base410", "fender bassman 4x10", {} }, { "fox212", "vox 2x12 alnico blue", {} },
        { "clem412", "orange 4x12", { { "Orange 4x12 V30", "orange-v30-4x12-xr-ir-pack-90730" } } }, { "chin212", "zilla 2x12", {} }, { "bog412", "bogner 4x12", {} }, { "unlead412", "diezel 4x12", {} }, { "pow412", "engl 4x12", {} }, { "blt412", "friedman 4x12", {} }, { "low412", "hiwatt fane 4x12", {} }, { "dumb112", "evm12l 1x12", {} }, { "snor212", "roland jc-120", {} }, { "socks212", "matchless 2x12", {} }, { "fid412", "evh 4x12", {} }, { "slow412", "soldano 4x12", {} },
        { "fridge810", "ampeg 8x10", {} }, { "purrt115", "ampeg 1x15", {} }, { "cat410", "bass 4x10", {} }, { "agu212", "aguilar 2x12", {} }, { "dark212", "darkglass", {} }, { "dog215", "2x15", {} } };
    return g;
}
inline const Gear* findCab (const juce::String& id) { for (auto& g : cabs()) if (id == g.id) return &g; return nullptr; }
inline const Gear* find (const juce::String& id) { for (auto& g : all()) if (id == g.id) return &g; return nullptr; }
inline juce::String page (const Pick& p) { return juce::String ("https://www.tone3000.com/tones/") + p.slug; }
inline juce::String search (const Gear& g, bool cab = false) { return "https://www.tone3000.com/search?q=" + juce::String (g.search).replace (" ", "+") + "&order=downloads-all-time" + (cab ? "&gear=cab" : ""); }
}
