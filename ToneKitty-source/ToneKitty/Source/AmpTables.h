#pragma once
#include "Dsp.h"
namespace tk {
constexpr int kEq = 10; constexpr int kAmps = 30, kDjent = 24, kIron = 18, kBass = 25, kRect = 6; // 25..29 are the bass amps
inline const double* eqHz() { static const double f[kEq] = { 65, 125, 240, 430, 750, 1300, 2200, 3700, 6000, 9500 }; return f; }
struct AmpSpec {
    const char* id; ToneStack::Parts parts; double midFix; bool stackLast; int stages; float inDb, gainDb, stageDb; float bias[5]; float shift; double tightHz; double hpHz[5], lpHz[5];
    float brightFix; float stackMake; float powerDb; float sag; double presHz; float presRange; double depHz; bool presCut, hasDepth, hasMaster, hasBoost, solid; int boostStages; float boostDb; float eq[kEq]; float levelDb;
};
inline const std::array<AmpSpec, kAmps>& ampSpecs() {
    // Tone stack parts are the published schematic values: treble pot, bass pot, mid pot, slope resistor, treble cap, bass cap, mid cap
    constexpr double k = 1.0e3, M = 1.0e6, p = 1.0e-12, n = 1.0e-9;
    static std::array<AmpSpec, kAmps> t = { {
#include "AmpData.inc"
    } };
    return t;
}
}
