// Brother - plugin wrapper and interface.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <BinaryData.h>
#include "Engine.h"

using namespace juce;
using APVTS = AudioProcessorValueTreeState;


static String bandId (int b, const char* what) { return "b" + String (b) + what; }

namespace P { enum Id { dream, eqPos, buffsOn, satStyle, satMix, sat, satColor, satHp, warmth, air, compOn, compModel, drive, mix, width, muIn, muThresh, muAttack, muRecovery, muOut, muMode, muHp, irIn, irOut, irThresh, irBias, irAttack, irRelease, irRect, irSc, irTone, alThresh, alAttack, alRelease, alRatio, alGain, alScFreq, alNvGain, alNvFreq, alClip, alFf, alAutoA, alAutoR, alXfmr, alClipOn, alNvOn, limOn, limModel, ceiling, bmIn, bmOut, bmRelease, bmColor, bmDrive, bmClip, slIn, slOut, slElop, slRatio, slSc, slFet, slAttack, slRel, slDrive, slVu, oxIn, oxAtt, oxRel, oxKnee, oxEnh, oxOut, oxAuto, irVu, tilt, smooth, focus, spark, pump, sparkMix, wumbo, bmTh, oxTh, count }; }
static const char* const kIds[P::count] = { "dream", "eqPos", "buffsOn", "satStyle", "satMix", "sat", "satColor", "satHp", "warmth", "air", "compOn", "compModel", "drive", "mix", "width", "muIn", "muThresh", "muAttack", "muRecovery", "muOut", "muMode", "muHp", "irIn", "irOut", "irThresh", "irBias", "irAttack", "irRelease", "irRect", "irSc", "irTone", "alThresh", "alAttack", "alRelease", "alRatio", "alGain", "alScFreq", "alNvGain", "alNvFreq", "alClip", "alFf", "alAutoA", "alAutoR", "alXfmr", "alClipOn", "alNvOn", "limOn", "limModel", "ceiling", "bmIn", "bmOut", "bmRelease", "bmColor", "bmDrive", "bmClip", "slIn", "slOut", "slElop", "slRatio", "slSc", "slFet", "slAttack", "slRel", "slDrive", "slVu", "oxIn", "oxAtt", "oxRel", "oxKnee", "oxEnh", "oxOut", "oxAuto", "irVu", "tilt", "smooth", "focus", "spark", "pump", "sparkMix", "wumbo", "bmTh", "oxTh" };

static APVTS::ParameterLayout makeLayout()
{
    APVTS::ParameterLayout l;
    auto num = [&] (const String& id, const String& name, float lo, float hi, float def, float centre, float step, const String& unit)
    {
        NormalisableRange<float> r (lo, hi, step);
        if (centre > 0) r.setSkewForCentre (centre);
        const int places = step >= 1.0f ? 0 : 1;
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
               AudioParameterFloatAttributes().withLabel (unit)
                   .withStringFromValueFunction ([unit, places] (float v, int) { return (places == 0 ? String (roundToInt (v)) : String (v, 1)) + " " + unit; })
                   .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); })));
    };
    auto flag = [&] (const String& id, const String& name, bool def)
    { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto choice = [&] (const String& id, const String& name, StringArray c, int def)
    { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def)); };

    num ("dream", "Dreamcatcher", 0.0f, 100.0f, 0.0f, 0, 1.0f, "%");
    choice ("eqPos", "EQ Position", { "PRE", "POST" }, 1);
    flag ("buffsOn", "Buffs On", false);
    choice ("satStyle", "Saturation Style", { "Heat", "Analog", "Tube" }, 0);
    num ("sat", "Saturation", 0.0f, 100.0f, 25.0f, 0, 1.0f, "%");
    num ("satMix", "Saturation Mix", 0.0f, 100.0f, 100.0f, 0, 1.0f, "%");
    num ("satColor", "Color", 0.0f, 100.0f, 50.0f, 0, 1.0f, "");
    num ("satHp", "Sat High Pass", 20.0f, 1000.0f, 20.0f, 150, 1.0f, "Hz");
    num ("warmth", "Warmth", 0.0f, 100.0f, 0.0f, 0, 1.0f, "%");
    num ("air", "Air", 0.0f, 100.0f, 0.0f, 0, 1.0f, "%");
    flag ("compOn", "Comp On", true);
    choice ("compModel", "Comp Model", { "Manly", "Thiccly", "Girthy" }, 0);
    num ("drive", "Drive", 0.0f, 100.0f, 10.0f, 0, 1.0f, "%");
    num ("mix", "Mix", 0.0f, 100.0f, 100.0f, 0, 1.0f, "%");
    num ("width", "Width", 0.0f, 150.0f, 100.0f, 0, 1.0f, "%");
    choice ("muIn", "Manly Input", { "-8", "-4", "-2", "-1", "0", "+1", "+2", "+4", "+8" }, 4);
    num ("muThresh", "Manly Threshold", 0.0f, 10.0f, 6.0f, 0, 0.1f, "");
    num ("muAttack", "Manly Attack", 0.0f, 10.0f, 5.0f, 0, 0.1f, "");
    choice ("muRecovery", "Manly Recovery", { "8 s", "4 s", "0.6 s", "0.4 s", "0.2 s" }, 2);
    num ("muOut", "Manly Output", -12.0f, 12.0f, 0.0f, 0, 0.1f, "dB");
    choice ("muMode", "Manly Mode", { "COMPRESS", "LIMIT" }, 0);
    choice ("muHp", "Manly HP SC", { "OUT", "IN" }, 1);
    choice ("irIn", "Thiccly Input", { "-12 dB", "-10 dB", "-8 dB", "-6 dB", "-4 dB", "-2 dB", "0 dB", "+2 dB", "+4 dB", "+6 dB", "+8 dB", "+10 dB", "+12 dB" }, 6);
    choice ("irOut", "Thiccly Output", { "-12 dB", "-10 dB", "-8 dB", "-6 dB", "-4 dB", "-2 dB", "0 dB", "+2 dB", "+4 dB", "+6 dB", "+8 dB", "+10 dB", "+12 dB" }, 6);
    num ("irThresh", "Thiccly Threshold", 0.0f, 40.0f, 12.0f, 0, 1.0f, "");
    choice ("irBias", "Thiccly Tube Bias", { "LOW", "MID", "HIGH" }, 0);
    choice ("irAttack", "Thiccly Attack", { "1 Fast", "2", "3", "4", "5", "6 Slow" }, 2);
    choice ("irRelease", "Thiccly Release", { "1 Fast", "2", "3", "4", "5", "6 Slow" }, 2);
    choice ("irRect", "Thiccly Rectifier", { "1mF Ge", "2mF Ge", "3.3mF LED", "330nF Si", "220nF Ge", "100nF Ge/Si" }, 3);
    choice ("irSc", "Thiccly SC EQ", { "OFF", "EQ1 LP", "EQ2 HP", "EQ3 BP", "EQ4" }, 0);
    choice ("irTone", "Thiccly Tone", { "TAPE ROLL", "BYPASS", "AIRBASS" }, 1);
    num ("alThresh", "Girthy Threshold", -40.0f, 0.0f, -14.0f, 0, 0.1f, "dB");
    num ("alAttack", "Girthy Attack", 0.1f, 130.0f, 20.0f, 20, 0.1f, "ms");
    num ("alRelease", "Girthy Release", 20.0f, 1500.0f, 250.0f, 300, 1.0f, "ms");
    num ("alRatio", "Girthy Ratio", 1.1f, 10.0f, 2.0f, 3, 0.1f, ": 1");
    num ("alGain", "Girthy Gain", -6.0f, 18.0f, 0.0f, 0, 0.1f, "dB");
    num ("alScFreq", "Girthy SC Freq", 20.0f, 500.0f, 80.0f, 100, 1.0f, "Hz");
    num ("alNvGain", "Girthy Niveau Gain", -4.0f, 4.0f, 0.0f, 0, 0.1f, "dB");
    num ("alNvFreq", "Girthy Niveau Freq", 100.0f, 5000.0f, 700.0f, 700, 1.0f, "Hz");
    num ("alClip", "Girthy Soft Clip", -12.0f, 0.0f, 0.0f, 0, 0.1f, "dB");
    flag ("alFf", "Girthy Feed Forward", false);
    flag ("alAutoA", "Girthy Auto Fast Attack", false);
    flag ("alAutoR", "Girthy Auto Fast Release", true);
    flag ("alXfmr", "Girthy Transformer", false);
    flag ("alClipOn", "Girthy Soft Clip On", false);
    flag ("alNvOn", "Girthy Niveau On", false);
    flag ("limOn", "Limiter On", true);
    choice ("limModel", "Limiter Model", { "Full", "Slam", "Future" }, 0);
    num ("ceiling", "Ceiling", -6.0f, -0.6f, -1.0f, 0, 0.1f, "dB");
    num ("bmIn", "Full Input", 0.0f, 20.0f, 0.0f, 0, 0.1f, "dB");
    num ("bmTh", "Full Threshold", -18.0f, 0.0f, -5.0f, 0, 0.1f, "dB");
    num ("bmOut", "Full Output", -10.0f, 12.0f, 0.0f, 0, 0.1f, "dB");
    num ("bmRelease", "Full Release", 5.0f, 1000.0f, 100.0f, 100, 1.0f, "ms");
    choice ("bmColor", "Full Color", { "OFF", "ODD A", "ODD B" }, 1);
    num ("bmDrive", "Full Color Drive", 0.0f, 100.0f, 8.0f, 0, 1.0f, "%");
    flag ("bmClip", "Full Clip", false);
    num ("slIn", "Slam Input", 0.0f, 24.0f, 1.0f, 0, 1.0f, "dB");
    num ("slOut", "Slam Output", -10.0f, 10.0f, 0.0f, 0, 1.0f, "dB");
    num ("slElop", "Slam ELOP Threshold", 0.0f, 26.0f, 20.0f, 0, 1.0f, "");
    choice ("slRatio", "Slam Ratio", { "10:1", "5:1", "3:1", "2:1", "AUTO HF" }, 2);
    choice ("slSc", "Slam SC Hz", { "FLAT", "100", "200" }, 0);
    num ("slFet", "Slam FET Threshold", 0.0f, 10.0f, 8.0f, 0, 0.5f, "");
    choice ("slAttack", "Slam Attack", { "VF", "F", "M" }, 1);
    choice ("slRel", "Slam Release", { "CLIP", "10 ms", "25 ms", "50 ms", "100 ms", "200 ms", "300 ms", "500 ms", "800 ms", "1.2 s", "2 s" }, 5);
    num ("slDrive", "Slam Tube Drive", 0.0f, 100.0f, 5.0f, 0, 1.0f, "%");
    choice ("slVu", "Slam VU Source", { "GR", "I/P", "O/P" }, 0);
    // Future: a transparent loudness limiter worked from faders.
    auto ms = [&] (const String& id, const String& name, float lo, float hi, float def, float centre)
    {
        NormalisableRange<float> r (lo, hi, 0.01f);
        r.setSkewForCentre (centre);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
               AudioParameterFloatAttributes().withLabel ("ms")
                   .withStringFromValueFunction ([] (float v, int) { return String (v, v < 10.0f ? 2 : 0) + " ms"; })
                   .withValueFromStringFunction ([] (const String& text) { return text.getFloatValue(); })));
    };
    num ("oxIn", "Future Input Gain", -18.0f, 18.0f, 0.0f, 0, 0.1f, "dB");
    num ("oxTh", "Future Threshold", -18.0f, 0.0f, -5.0f, 0, 0.1f, "dB");
    ms ("oxAtt", "Future Attack", 0.05f, 1.0f, 0.3f, 0.3f);
    ms ("oxRel", "Future Release", 0.05f, 1000.0f, 100.0f, 80.0f);
    num ("oxKnee", "Future Soft Knee", 0.0f, 10.0f, 3.0f, 0, 0.1f, "dB");
    num ("oxEnh", "Future Enhance", 0.0f, 125.0f, 0.0f, 0, 1.0f, "%");
    num ("oxOut", "Future Output Trim", -18.0f, 0.0f, 0.0f, 0, 0.1f, "dB");
    flag ("oxAuto", "Future Auto Gain", true);
    choice ("irVu", "Thiccly VU Source", { "GR", "0 dB", "+10 dB" }, 0);
    num ("tilt", "Tilt", -6.0f, 6.0f, 0.0f, 0, 0.1f, "dB");
    num ("smooth", "Smooth", 0.0f, 100.0f, 0.0f, 0, 1.0f, "%");
    num ("focus", "Smooth Focus", 0.0f, 100.0f, 50.0f, 0, 1.0f, "%");
    num ("spark", "Sparkle", 0.0f, 100.0f, 0.0f, 0, 1.0f, "%");
    num ("sparkMix", "Sparkle Mix", 0.0f, 100.0f, 100.0f, 0, 1.0f, "%");
    flag ("wumbo", "Wumbo", false);
    num ("pump", "Comp Pump", 0.0f, 100.0f, 50.0f, 0, 1.0f, "%");

    for (int b = 0; b < brother::kBands; ++b)
    {
        const auto n = "Band " + String (b + 1) + " ";
        const float f = 30.0f * std::pow (16000.0f / 30.0f, b / float (brother::kBands - 1));
        flag (bandId (b, "on"), n + "On", false);
        choice (bandId (b, "type"), n + "Type", { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" }, 0);
        num (bandId (b, "freq"), n + "Freq", 20, 20000, f, 640, 0.01f, "Hz");
        num (bandId (b, "gain"), n + "Gain", -18, 18, 0, 0, 0.1f, "dB");
        num (bandId (b, "q"), n + "Q", 0.1f, 18, 1, 1.5f, 0.01f, "");
    }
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
        for (size_t i = 0; i < global.size(); ++i) global[i] = raw (kIds[i]);
    }

    void prepareToPlay (double sr, int) override
    {
        engine.prepare (sr);
        loud.prepare (sr);
        for (size_t i = 0; i < cutEdge.size(); ++i) cutEdge[i] = 20.0 * std::pow (1000.0, i / double (cut.size()));
        setLatencySamples (engine.latency());
        for (auto& d : bypassLine) d.assign ((size_t) engine.latency(), 0.0f);
        bypassPos = 0;
    }
    // Bypassed audio is delayed by the same amount as processed audio, so tracks stay lined up
    // and switching bypass in the DAW does not jump in time.
    void processBlockBypassed (AudioBuffer<float>& buf, MidiBuffer&) override
    {
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            float l = buf.getSample (0, i), r = buf.getNumChannels() > 1 ? buf.getSample (1, i) : l;
            delayDry (l, r);
            buf.setSample (0, i, l);
            if (buf.getNumChannels() > 1) buf.setSample (1, i, r);
        }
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
        float peak = 0, inPk = 0, cg = 0, lg = 0, og = 0, fg = 0;
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            double l = L[i], r = stereo ? R[i] : L[i];
            inPk = jmax (inPk, (float) std::abs (l), (float) std::abs (r));
            float dryL = (float) l, dryR = (float) r;
            delayDry (dryL, dryR);                          // keeps the bypass path ready
            engine.process (l, r, p);
            loud.add (l, r);
            L[i] = (float) l;
            if (stereo) R[i] = (float) r;
            peak = jmax (peak, (float) std::abs (l), (float) std::abs (r));
            cg = jmax (cg, (float) engine.comp.gainReductionDb());    lg = jmax (lg, (float) engine.limiter.gainReductionDb());
            og = jmax (og, (float) engine.limiter.optoReductionDb()); fg = jmax (fg, (float) engine.limiter.fetReductionDb());
            const auto w = writePos.load (std::memory_order_relaxed);
            scope[(size_t) (w % scope.size())].store ((float) (0.5 * (l + r)), std::memory_order_relaxed);
            writePos.store (w + 1, std::memory_order_release);
        }
        if (resetLoudness.exchange (false)) loud.reset();
        lufsM.store ((float) loud.momentary); lufsS.store ((float) loud.shortTerm); lufsI.store ((float) loud.integrated);
        rms.store ((float) loud.rmsDb); peakHold.store ((float) loud.peakDb);
        dreamLo.store ((float) engine.dream.lowReductionDb()); dreamHi.store ((float) engine.dream.highReductionDb());
        for (int b = 0; b < 3; ++b) sparkGr[(size_t) b].store ((float) engine.spark.reductionDb (b));
        compGr.store (jmax (cg, compGr.load())); limGr.store (jmax (lg, limGr.load()));
        optoGr.store (jmax (og, optoGr.load())); fetGr.store (jmax (fg, fetGr.load()));
        inPeak.store (jmax (inPk, inPeak.load()));
        if (engine.smoother.frameCount() != lastFrame)          // hand the SMOOTH cut curve to the display
        {
            lastFrame = engine.smoother.frameCount();
            for (size_t i = 0; i < cut.size(); ++i)
            {
                cut[i].store ((float) engine.smoother.deepestBetween (cutEdge[i], cutEdge[i + 1]), std::memory_order_relaxed);
            }
        }
        outPeak.store (jmax (peak, outPeak.load()));
        blocks.fetch_add (1, std::memory_order_release);
    }

    void delayDry (float& l, float& r)
    {
        if (bypassLine[0].empty()) return;
        std::swap (l, bypassLine[0][bypassPos]);
        std::swap (r, bypassLine[1][bypassPos]);
        bypassPos = (bypassPos + 1) % bypassLine[0].size();
    }
    std::array<std::vector<float>, 2> bypassLine;
    size_t bypassPos = 0;

    // Translates each model's front panel into the engine's generic controls.
    brother::Params readParams() const
    {
        auto v  = [this] (P::Id i) { return (double) global[(size_t) i]->load(); };
        auto n  = [&] (P::Id i) { return roundToInt (v (i)); };
        auto on = [&] (P::Id i) { return v (i) > 0.5; };
        brother::Params p;

        auto& c = p.comp;
        c.on = on (P::compOn);
        c.model = (brother::CompModel) n (P::compModel);
        c.drive = v (P::drive) / 100; c.mix = v (P::mix) / 100; c.width = v (P::width) / 100; c.pump = v (P::pump) / 100;
        if (c.model == brother::CompModel::Manly)
        {
            const double inputs[] = { -8, -4, -2, -1, 0, 1, 2, 4, 8 }, recovery[] = { 8000, 4000, 600, 400, 200 };
            c.inDb = inputs[jlimit (0, 8, n (P::muIn))];
            c.threshold = v (P::muThresh) >= 5 ? -36 + 3.6 * v (P::muThresh) : -18 - 5.0 * (5 - v (P::muThresh));   // lower half digs deeper
            c.attackMs = 70 - 4.5 * v (P::muAttack);       // clockwise is faster, as on the unit
            c.releaseMs = recovery[jlimit (0, 4, n (P::muRecovery))];
            c.outDb = v (P::muOut);
            c.limitMode = on (P::muMode);
            c.scFreq = on (P::muHp) ? 100 : 10;
        }
        else if (c.model == brother::CompModel::Hard)
        {
            const double attack[] = { 0.5, 2, 8, 20, 50, 100 }, release[] = { 50, 120, 300, 600, 1200, 2500 };
            const double rectAtt[] = { 1.0, 1.3, 2.0, 0.6, 0.45, 0.3 }, rectRel[] = { 1.0, 1.4, 2.0, 0.8, 0.65, 0.5 };
            const int rect = jlimit (0, 5, n (P::irRect)), bias = n (P::irBias), eqType = n (P::irSc);
            c.inDb = -12 + 2 * n (P::irIn); c.outDb = -12 + 2 * n (P::irOut);
            c.threshold = -0.9 * v (P::irThresh) - 0.4 * jmax (0.0, v (P::irThresh) - 18) - bias * 3.0;
            c.ratio = 2.0 + bias * 0.75;
            c.attackMs = attack[jlimit (0, 5, n (P::irAttack))] * rectAtt[rect];
            c.releaseMs = release[jlimit (0, 5, n (P::irRelease))] * rectRel[rect];
            const int types[] = { 0, 1, 0, 2, 3 }; const double freqs[] = { 20, 4000, 150, 1000, 3000 };
            c.scType = types[jlimit (0, 4, eqType)]; c.scFreq = freqs[jlimit (0, 4, eqType)];
            c.tone = n (P::irTone) - 1;
        }
        else
        {
            c.threshold = v (P::alThresh); c.ratio = v (P::alRatio);
            c.attackMs = v (P::alAttack); c.releaseMs = v (P::alRelease);
            c.outDb = v (P::alGain); c.scFreq = v (P::alScFreq);
            c.feedForward = on (P::alFf); c.autoAttack = on (P::alAutoA); c.autoRelease = on (P::alAutoR);
            c.transformer = on (P::alXfmr);
            c.tiltDb = on (P::alNvOn) ? v (P::alNvGain) : 0; c.tiltHz = v (P::alNvFreq);
            c.clipDb = on (P::alClipOn) ? v (P::alClip) : 24;
        }

        for (size_t b = 0; b < brother::kBands; ++b)
        {
            const auto& s = bandPtr[b];
            p.bands[b] = { s[0]->load() > 0.5f, (brother::FilterType) (int) s[1]->load(), s[2]->load(), s[3]->load(), s[4]->load() };
        }
        p.tilt = v (P::tilt);
        p.smooth = v (P::smooth) / 100;
        p.focus = v (P::focus) / 100;

        p.dream = v (P::dream) / 100;
        p.spark = v (P::spark) / 100;
        p.sparkMix = v (P::sparkMix) / 100;
        p.eqPost = n (P::eqPos) == 1;
        p.buffs = { on (P::buffsOn), (brother::SatStyle) n (P::satStyle), v (P::sat) / 100, v (P::satColor) / 100,
                    v (P::satHp), v (P::warmth) / 100, v (P::air) / 100, v (P::satMix) / 100, on (P::wumbo) };

        auto& m = p.lim;
        m.on = on (P::limOn);
        m.model = (brother::LimModel) n (P::limModel);
        m.ceilingDb = v (P::ceiling);
        if (m.model == brother::LimModel::Full)
        {
            m.input = v (P::bmIn); m.output = v (P::bmOut); m.releaseMs = v (P::bmRelease);
            m.color = n (P::bmColor) == 0 ? 0.0 : v (P::bmDrive) / 100;
            m.asym = n (P::bmColor) == 2 ? 0.8 : 0.0;
            m.clip = on (P::bmClip);
            m.thresholdDb = v (P::bmTh);
        }
        else if (m.model == brother::LimModel::Slam)
        {
            const double ratios[] = { 10, 5, 3, 2, 4 }, attacks[] = { 0.1, 1, 10 };
            const double rel[] = { 10, 10, 25, 50, 100, 200, 300, 500, 800, 1200, 2000 };
            m.input = v (P::slIn); m.output = v (P::slOut);
            m.optoDb = v (P::slElop) >= 26 ? 0.0 : (26 - v (P::slElop)) + 3.0;
            m.optoRatio = ratios[jlimit (0, 4, n (P::slRatio))]; m.optoAutoHf = n (P::slRatio) == 4; m.optoSc = n (P::slSc);
            m.fetDb = v (P::slFet) >= 10 ? 0.0 : (10 - v (P::slFet)) * 1.6 + 1.5;          // counter-clockwise limits more
            m.fetAttackMs = attacks[jlimit (0, 2, n (P::slAttack))];
            m.releaseMs = rel[jlimit (0, 10, n (P::slRel))]; m.clip = n (P::slRel) == 0;
            m.color = v (P::slDrive) / 100; m.asym = 1.0;
        }
        else
        {
            m.input = v (P::oxIn); m.output = v (P::oxOut);
            m.attackMs = v (P::oxAtt); m.releaseMs = v (P::oxRel); m.kneeDb = v (P::oxKnee);
            m.enhance = v (P::oxEnh) / 100; m.autoGain = on (P::oxAuto);
            m.color = 0; m.asym = 0;
            m.thresholdDb = v (P::oxTh);
        }
        return p;
    }

    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "Crush"; }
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
        auto xml = getXmlFromBinary (data, size);
        if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return;
        auto tree = ValueTree::fromXml (*xml);
        for (auto* id : { "bmTh", "oxTh" })              // projects saved before THRESHOLD existed keep their level
            if (! tree.getChildWithProperty ("id", id).isValid())
                tree.appendChild (ValueTree ("PARAM", { { "id", id }, { "value", 0.0f } }), nullptr);
        state.replaceState (tree);
    }

    APVTS state;
    std::array<std::atomic<float>, 16384> scope {};
    std::atomic<float> lufsM { -100 }, lufsS { -100 }, lufsI { -100 }, rms { -100 }, peakHold { -100 }, dreamLo { 0 }, dreamHi { 0 };
    std::array<std::atomic<float>, 3> sparkGr {};
    std::atomic<bool> resetLoudness { false };
    std::atomic<uint32> writePos { 0 };
    std::atomic<float> compGr { 0 }, limGr { 0 }, outPeak { 0 }, inPeak { 0 }, optoGr { 0 }, fetGr { 0 };
    std::array<std::atomic<float>, 240> cut {};
    std::atomic<uint32> blocks { 0 };
    // What the screen is showing this frame (only the window reads and writes this).
    struct Live { float comp = 0, lim = 0, opto = 0, fet = 0, in = 0, out = 0; } live;

private:
    std::atomic<float>* raw (const String& id) { return state.getRawParameterValue (id); }
    std::array<std::array<std::atomic<float>*, 5>, brother::kBands> bandPtr {};
    std::array<std::atomic<float>*, P::count> global {};
    brother::Engine engine;
    brother::Loudness loud;
    unsigned lastFrame = 0;
    std::array<double, 241> cutEdge {};
};

// ============================================================== look
struct Theme
{
    bool dark;
    Colour skyTop, skyBottom, flame, accent, textTop, textBottom, capTop, capBottom, selected, ink, panel, glow, core;
};
static const Theme kHulk { false,
    Colour (0xff2a0202), Colour (0xff000000), Colour (0xffff5a1e), Colour (0xffff2e1c), Colour (0xfffff0ea), Colour (0xffff6a48),
    Colour (0xff2c0a0a), Colour (0xff000000), Colour (0xff8c0806), Colour (0xff060000), Colour (0xe2050000),
    Colour (0xffff1406), Colour (0xffffe0d4) };
static const Theme kHollywood { true,
    Colour (0xff05040e), Colour (0xff000000), Colour (0xff6a58ff), Colour (0xff9a86ff), Colour (0xfff2efff), Colour (0xff8890ff),
    Colour (0xff100e1c), Colour (0xff000000), Colour (0xff201650), Colour (0xff000001), Colour (0xee000001),
    Colour (0xff6a34ff), Colour (0xffece4ff) };

// Seconds since the last screen frame, and movement towards a value with its own rise and fall times.
static float frameDt = 1.0f / 60.0f;
static float follow (float v, float target, float rise, float fall)
{
    return v + (1.0f - std::exp (-frameDt / jmax (0.001f, target > v ? rise : fall))) * (target - v);
}

// A plasma-globe filament: a soft, writhing tendril. Changing the phase makes it drift.
static Path filament (Point<float> a, Point<float> b, float sway, float phase)
{
    const auto d = b - a;
    const float len = jmax (1.0f, d.getDistanceFromOrigin());
    const Point<float> normal (-d.y / len, d.x / len);
    const int steps = jlimit (10, 90, (int) (len / 6.0f));
    Path path;
    path.startNewSubPath (a);
    for (int i = 1; i <= steps; ++i)
    {
        const float t = i / (float) steps;
        const float grip = std::sin (MathConstants<float>::pi * jmin (0.93f, t));      // held at the core and the glass
        const float wave = std::sin (t * 7.0f + phase) + 0.55f * std::sin (t * 17.0f - phase * 1.7f + 1.3f)
                         + 0.25f * std::sin (t * 41.0f + phase * 2.3f);
        path.lineTo (a + d * t + normal * (sway * grip * wave * 0.6f));
    }
    return path;
}

// Thin side branches skip the widest halo and the white core: you can't see either, and they cost the most.
static void drawFilament (Graphics& g, const Theme& t, const Path& path, float width, float alpha, bool branch = false)
{
    const std::pair<float, Colour> layers[] = { { 7.0f, t.glow.withAlpha (0.13f) }, { 3.2f, t.glow.withAlpha (0.38f) },
                                                { 1.5f, t.accent.withAlpha (0.9f) }, { 0.55f, t.core } };
    for (int i = branch ? 1 : 0; i < (branch ? 3 : 4); ++i)
    {
        g.setColour (layers[i].second.withMultipliedAlpha (alpha));
        g.strokePath (path, PathStrokeType (width * layers[i].first,        // soft halos need no rounded corners
                                            i < 2 ? PathStrokeType::beveled : PathStrokeType::curved, PathStrokeType::rounded));
    }
}

// The hot spot where a filament meets the glass.
static void drawSpark (Graphics& g, const Theme& t, Point<float> at, float radius, float alpha)
{
    ColourGradient glow (t.core.withAlpha (alpha), at.x, at.y, t.glow.withAlpha (0.0f), at.x + radius, at.y, true);
    glow.addColour (0.3, t.accent.withAlpha (0.75f * alpha));
    g.setGradientFill (glow);
    g.fillEllipse (Rectangle<float> (radius * 2, radius * 2).withCentre (at));
}

// Neon lettering. Laying out the letters and their outlines is the slow part, so each piece is made once and kept.
struct NeonText { Path letters, halo, edge; };
static const NeonText& neonText (const Typeface::Ptr& face, const String& text, Rectangle<float> area, float height)
{
    static std::map<String, NeonText> made;
    const auto key = text + "|" + area.toString() + "|" + String (height, 2);
    if (auto found = made.find (key); found != made.end()) return found->second;
    if (made.size() > 300) made.clear();
    GlyphArrangement glyphs;
    glyphs.addFittedText (Font (FontOptions (face).withHeight (height)), text, (int) area.getX(), (int) area.getY(),
                          (int) area.getWidth(), (int) area.getHeight(), Justification::centred, 1, 0.6f);
    auto& n = made[key];
    glyphs.createPath (n.letters);
    // outlines are built four times finer than needed, so they stay crisp on high resolution screens
    PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (n.halo, n.letters, {}, 4.0f);
    PathStrokeType (2.6f).createStrokedPath (n.edge, n.letters, {}, 4.0f);
    return n;
}
static void drawNeon (Graphics& g, const Theme& t, const Typeface::Ptr& face, const String& text,
                      Rectangle<float> area, float height)
{
    if (! g.clipRegionIntersects (area.expanded (6).toNearestInt())) return;
    const auto& n = neonText (face, text, area, height);
    g.setColour (t.glow.withAlpha (0.28f));  g.fillPath (n.halo);
    g.setColour (Colours::black);            g.fillPath (n.edge);
    g.setGradientFill (ColourGradient (t.textTop, 0, area.getY(), t.textBottom, 0, area.getBottom(), false));
    g.fillPath (n.letters);
}

// Smooth random wandering between -1 and 1, used to make glows flicker and bolts writhe.
static float wander (double now, double rate, int stream)
{
    const double at = now * rate + stream * 0.37;
    const auto step = (int64) std::floor (at);
    float f = (float) (at - (double) step); f = f * f * (3 - 2 * f);
    auto pick = [stream] (int64 k) { return Random (k * 2654435761LL + stream * 97).nextFloat() * 2.0f - 1.0f; };
    return pick (step) * (1 - f) + pick (step + 1) * f;
}
// The brightness of a live electric glow: a quick shimmer with the odd short dropout.
static float flicker (double now, int stream)
{
    const float shimmer = 0.86f + 0.14f * wander (now, 23.0, stream + 40);
    return wander (now, 13.0, stream + 71) < -0.55f ? shimmer * 0.62f : shimmer;
}
static float shownValue (const Component& c, float actual)          // the eased position, when there is one
{ return (float) c.getProperties().getWithDefault ("shown", actual); }

struct BrotherLook : LookAndFeel_V4
{
    BrotherLook() : lettering (Typeface::createSystemTypefaceFor (BinaryData::AudiowideRegular_ttf, BinaryData::AudiowideRegular_ttfSize))
    { setTheme (false); }

    void setTheme (bool dark)
    {
        theme = dark ? kHollywood : kHulk;
        setColour (Slider::textBoxTextColourId, Colours::white);
        setColour (Slider::textBoxBackgroundColourId, Colours::black.withAlpha (0.38f));
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Label::textColourId, theme.accent);
        setColour (ComboBox::backgroundColourId, theme.ink);
        setColour (ComboBox::outlineColourId, theme.accent);
        setColour (ComboBox::textColourId, Colours::white);
        setColour (ComboBox::arrowColourId, theme.accent);
        setColour (PopupMenu::backgroundColourId, theme.ink);
        setColour (PopupMenu::highlightedBackgroundColourId, theme.selected);
        setColour (ResizableWindow::backgroundColourId, theme.ink);
        setColour (Slider::thumbColourId, theme.core);
        setColour (Slider::trackColourId, theme.accent);
        setColour (Slider::backgroundColourId, theme.ink);
    }
    Theme theme = kHulk;
    Typeface::Ptr lettering;

    void drawButtonText (Graphics& g, TextButton& b, bool, bool) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (8, 1);
        drawNeon (g, theme, lettering, b.getButtonText(), r, jmin (21.0f, r.getHeight() * 0.72f));
    }

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float actual, float a0, float a1, Slider& s) override
    {
        const bool small = jmin (w, h) < 48;
        auto area = Rectangle<int> (x, y, w, h).toFloat().reduced (small ? 2.0f : 5.0f);
        const float d = jmin (area.getWidth(), area.getHeight()), r = d / 2;
        const auto c = area.getCentre();
        const float pos = shownValue (s, actual);
        const float angle = a0 + pos * (a1 - a0), alpha = s.isEnabled() ? 1.0f : 0.3f;
        const bool hot = s.isMouseOverOrDragging();
        const PathStrokeType round (small ? 2.5f : 4.0f, PathStrokeType::curved, PathStrokeType::rounded);
        const float heat = (float) s.getProperties().getWithDefault ("heat", 0.0f);
        const float phase = (float) s.getProperties().getWithDefault ("phase", 0.0f);    // runs only while the knob is alive
        const double now = heat > 0 ? Time::getMillisecondCounterHiRes() * 0.001 : 0.0;
        const float seed = (float) (s.getWidth() * 7 + s.getX());
        const float shine = heat > 0 ? flicker (now, (int) seed) : 1.0f, live = heat * shine;

        Path track, value;
        track.addCentredArc (c.x, c.y, r - 2, r - 2, 0, a0, a1, true);
        value.addCentredArc (c.x, c.y, r - 2, r - 2, 0, a0, angle, true);
        g.setColour (Colours::white.withAlpha (0.10f * alpha));
        g.strokePath (track, round);
        g.setColour (theme.accent.withAlpha (((hot ? 0.35f : 0.18f) + 0.35f * live) * alpha));
        g.strokePath (value, PathStrokeType (small ? 5.0f : 10.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (theme.accent.withAlpha (alpha));
        g.strokePath (value, round);

        auto cap = Rectangle<float> (d - (small ? 10 : 18), d - (small ? 10 : 18)).withCentre (c);
        if (live > 0.01f)                                   // flickering halo around the cap while it is held
        {
            g.setColour (theme.glow.withAlpha (0.32f * live * alpha)); g.drawEllipse (cap.expanded (2.5f), small ? 3.0f : 4.5f);
            g.setColour (theme.core.withAlpha (0.50f * live * alpha)); g.drawEllipse (cap.expanded (1.0f), 1.0f);
        }
        g.setColour (Colours::black.withAlpha (0.45f * alpha));
        g.fillEllipse (cap.translated (0, small ? 2.0f : 4.0f));
        g.setGradientFill (ColourGradient (theme.capTop.withAlpha (alpha), c.x, cap.getY(),
                                           theme.capBottom.withAlpha (alpha), c.x, cap.getBottom(), false));
        g.fillEllipse (cap);
        g.setColour (Colours::white.withAlpha ((hot ? 0.45f : 0.22f) * alpha));
        g.drawEllipse (cap.reduced (0.5f), 1.0f);

        // Pointer: a plasma filament from the core to the glass.
        const float len = cap.getWidth() * 0.46f;
        if (heat > 0) drawSpark (g, theme, c, len * 1.05f, 0.17f * live * alpha);
        // Four fine strays rest on the big knobs. From the moment the knob is grabbed until it is let go they
        // whip around at random, throw forks, glow and flicker.
        if (len > 24.0f)
        {
            const float homes[] = { 1.15f, 2.4f, -2.4f, -1.15f };
            for (int i = 0; i < 4; ++i)
            {
                const float drift = heat > 0 ? heat * 0.95f * wander (now, 8.0, i + 1) : 0.0f;
                const float reach = 0.90f + (heat > 0 ? 0.10f * wander (now, 8.0, i + 9) * heat : 0.0f);
                const float spit = heat > 0 ? heat * flicker (now, i + 3) : 0.0f;
                const auto end = c.getPointOnCircumference (len * reach, angle + homes[i] + drift);
                const auto line = filament (c, end, len * (0.13f + 0.20f * heat), seed + 2.0f * (float) i + pos * 9.0f + phase * (13.0f + 3.0f * (float) i));
                drawFilament (g, theme, line, jmax (0.45f, len * 0.009f) * (1.0f + 1.4f * heat), (0.08f + 0.36f * spit) * alpha);
                if (heat > 0.05f)
                {
                    const auto from = line.getPointAlongPath (line.getLength() * (0.55f + 0.2f * wander (now, 8.0, i + 17)));
                    const auto fork = from.getPointOnCircumference (len * 0.28f, angle + homes[i] + drift + 1.3f * wander (now, 8.0, i + 23));
                    drawFilament (g, theme, filament (from, fork, len * 0.09f, phase * 21.0f + (float) i), jmax (0.4f, len * 0.007f), 0.26f * spit * alpha, true);
                    drawSpark (g, theme, end, len * 0.19f, 0.40f * spit * alpha);
                }
            }
        }
        // The indicator: one bold bolt from the hub to the edge, with a black bed so it reads at a glance.
        const auto tip = c.getPointOnCircumference (len, angle);
        const auto pointer = filament (c, tip, len * 0.06f, seed + pos * 12.0f + phase * 9.0f);
        const float bold = jmax (2.0f, len * 0.085f);
        const PathStrokeType::JointStyle joint = PathStrokeType::curved;
        g.setColour (Colours::black.withAlpha (0.7f * alpha));
        g.strokePath (pointer, PathStrokeType (bold * 2.4f, joint, PathStrokeType::rounded));
        if (live > 0.01f)
        {
            g.setColour (theme.glow.withAlpha (0.45f * live * alpha));
            g.strokePath (pointer, PathStrokeType (bold * 3.6f, joint, PathStrokeType::rounded));
        }
        g.setColour (theme.accent.withAlpha (alpha));
        g.strokePath (pointer, PathStrokeType (bold * 1.5f, joint, PathStrokeType::rounded));
        g.setColour (theme.core.withAlpha (alpha));
        g.strokePath (pointer, PathStrokeType (bold * 0.65f, joint, PathStrokeType::rounded));
        drawSpark (g, theme, c, len * 0.20f, (0.6f + 0.4f * live) * alpha);
    }

    void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        const float round = jmin (9.0f, r.getHeight() / 3);
        // how lit and how hovered it looks right now (eased every screen frame)
        const float on = (float) b.getProperties().getWithDefault ("lit", b.getToggleState() ? 1.0f : 0.0f);
        const float hover = (float) b.getProperties().getWithDefault ("hover", over ? 1.0f : 0.0f);
        if (on > 0.01f) { g.setColour (theme.glow.withAlpha (0.30f * on)); g.drawRoundedRectangle (r.expanded (0.5f), round, 3.0f); }
        auto top = theme.ink.brighter (0.10f).withAlpha (0.90f).interpolatedWith (theme.selected.brighter (0.25f), on);
        auto bottom = theme.ink.withAlpha (0.92f).interpolatedWith (theme.selected.darker (0.25f), on);
        top = top.brighter (0.12f * hover); bottom = bottom.brighter (0.12f * hover);
        if (down) { top = top.darker (0.25f); bottom = bottom.darker (0.1f); }
        g.setGradientFill (ColourGradient (top, 0, r.getY(), bottom, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, round);
        g.setColour (theme.accent.withAlpha (jmax (0.28f + 0.42f * hover, 0.95f * on)));
        g.drawRoundedRectangle (r, round, 1.0f);
        if (on > 0.01f) { g.setColour (theme.core.withAlpha (0.9f * on)); g.fillRoundedRectangle (r.getCentreX() - r.getWidth() * 0.18f * on, r.getBottom() - 2.5f, r.getWidth() * 0.36f * on, 2.0f, 1.0f); }
    }
    // Sliders and faders. While one is held, plasma crackles along the lit track and jumps from the cap.
    void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float sliderAt, float, float, Slider::SliderStyle style, Slider& s) override
    {
        const bool up = style == Slider::LinearVertical;
        const float fx = (float) x, fy = (float) y, fw = (float) w, fh = (float) h, run = jmax (1.0f, up ? fh : fw);
        const float pos = shownValue (s, up ? (fy + fh - sliderAt) / run : (sliderAt - fx) / run);
        const Point<float> start = up ? Point<float> (fx + fw * 0.5f, fy + fh) : Point<float> (fx, fy + fh * 0.5f);
        const Point<float> end = up ? start.translated (0, -fh) : start.translated (fw, 0);
        const Point<float> at = start + (end - start) * pos;
        const float heat = (float) s.getProperties().getWithDefault ("heat", 0.0f);
        const float phase = (float) s.getProperties().getWithDefault ("phase", 0.0f);
        const double now = heat > 0 ? Time::getMillisecondCounterHiRes() * 0.001 : 0.0;
        const int stream = s.getWidth() + s.getX() * 3;
        const float live = heat > 0 ? heat * flicker (now, stream) : 0.0f;
        const float alpha = s.isEnabled() ? 1.0f : 0.3f;

        const Rectangle<float> track (Point<float> (start.x - (up ? 3 : 0), start.y - (up ? 0 : 3)), Point<float> (end.x + (up ? 3 : 0), end.y + (up ? 0 : 3)));
        const Rectangle<float> lit (Point<float> (start.x - (up ? 3 : 0), start.y - (up ? 0 : 3)), Point<float> (at.x + (up ? 3 : 0), at.y + (up ? 0 : 3)));
        if (up)                                            // scale marks beside the slot
            for (int i = 0; i <= 10; ++i)
            {
                const float ty = fy + fh * (float) i / 10.0f, reach = i % 5 == 0 ? 9.0f : 5.0f;
                g.setColour (Colours::white.withAlpha (i % 5 == 0 ? 0.45f : 0.2f));
                g.fillRect (start.x - 9 - reach, ty - 0.5f, reach, 1.0f);
                g.fillRect (start.x + 9, ty - 0.5f, reach, 1.0f);
            }
        g.setColour (Colours::black.withAlpha (0.75f)); g.fillRoundedRectangle (track, 3);
        g.setColour (theme.glow.withAlpha ((0.30f + 0.20f * live) * alpha)); g.fillRoundedRectangle (lit.expanded (up ? 3 + 2 * live : 0, up ? 0 : 3 + 2 * live), 6);
        g.setGradientFill (ColourGradient (theme.accent.darker (0.3f).withAlpha (alpha), start.x, start.y, theme.core.withAlpha (alpha), at.x + 0.01f, at.y + 0.01f, false));
        g.fillRoundedRectangle (lit, 3);

        const float size = up ? jmin (21.0f, fw * 0.4f) : jmin (11.0f, fh * 0.55f);
        if (heat > 0)                                      // plasma from the foot of the slot to the cap
        {
            const float length = start.getDistanceFrom (at);
            for (int i = 0; i < 3 && length > 6.0f; ++i)
            {
                const float spit = heat * flicker (now, stream + 5 + i);
                const float side = (i - 1) * size * 0.55f * (0.6f + 0.4f * wander (now, 9.0, stream + i));
                const auto from = start + (up ? Point<float> (side, 0) : Point<float> (0, side));
                const auto line = filament (from, at, size * (0.55f + 0.35f * wander (now, 8.0, stream + 11 + i)), phase * (14.0f + 3.0f * (float) i) + 2.0f * (float) i);
                drawFilament (g, theme, line, 0.55f + 0.35f * heat, 0.55f * spit * alpha, i != 1);
            }
            for (int i = 0; i < 2; ++i)                    // short jumps off the cap
            {
                const float turn = MathConstants<float>::pi * wander (now, 11.0, stream + 31 + i);
                const auto tip = at.getPointOnCircumference (size * (1.25f + 0.45f * wander (now, 9.0, stream + 41 + i)), turn + (float) i * MathConstants<float>::pi);
                drawFilament (g, theme, filament (at, tip, size * 0.25f, phase * 19.0f + (float) i), 0.5f, 0.6f * live * alpha, true);
            }
            drawSpark (g, theme, at, size * 1.6f, 0.55f * live * alpha);
        }
        const auto cap = up ? Rectangle<float> (jmin (46.0f, fw * 0.72f), 22).withCentre (at) : Rectangle<float> (9, jmin (22.0f, fh)).withCentre (at);
        g.setColour (theme.glow.withAlpha ((0.40f + 0.30f * live) * alpha)); g.fillRoundedRectangle (cap.expanded (2.5f + 1.5f * live), 7);
        if (up)
        {
            g.setGradientFill (ColourGradient (theme.capTop.brighter (0.35f), at.x, cap.getY(), theme.capBottom, at.x, cap.getBottom(), false));
            g.fillRoundedRectangle (cap, 4);
            g.setColour (Colours::white.withAlpha (0.35f * alpha)); g.drawRoundedRectangle (cap.reduced (0.5f), 4, 1.0f);
            g.setColour (theme.core.withAlpha (alpha)); g.fillRoundedRectangle (cap.withSizeKeepingCentre (cap.getWidth() - 8, 3), 1.5f);
        }
        else { g.setColour (theme.core.withAlpha (alpha)); g.fillRoundedRectangle (cap, 4); }
    }
};

static const Theme& themeOf (const Component& c)
{
    if (auto* l = dynamic_cast<BrotherLook*> (&c.getLookAndFeel())) return l->theme;
    return kHulk;
}

// ============================================================== widgets
// Glow and glide for any slider, stepped once per screen refresh.
struct Motion
{
    bool held = false, started = false;
    float heat = 0, shown = 0, phase = 0, poke = 0;
    void tick (Slider& s)
    {
        const float actual = (float) s.valueToProportionOfLength (s.getValue());
        // Your own moves show instantly; changes from presets or automation glide into place.
        const bool direct = held || s.isMouseOverOrDragging() || ! started;
        float next = direct ? actual : follow (shown, actual, 0.045f, 0.045f);
        if (std::abs (next - actual) < 0.001f) next = actual;
        const bool moved = std::abs (next - shown) > 0.0001f || ! started;
        shown = next; started = true;
        poke = jmax (0.0f, poke - frameDt);                              // a turn of the mouse wheel
        float h = follow (heat, held || poke > 0 ? 1.0f : 0.0f, 0.025f, 0.16f);
        if (h < 0.02f && ! held && poke <= 0) h = 0;
        const bool alive = h > 0 || heat > 0;
        heat = h;
        phase = std::fmod (phase + frameDt * heat, 1000.0f);
        if (! moved && ! alive) return;
        s.getProperties().set ("shown", shown);
        s.getProperties().set ("heat", heat);
        s.getProperties().set ("phase", phase);
        s.repaint();
    }
};

struct Knob : Component
{
    Knob (bool isBare = false) : bare (isBare)
    {
        slider.onDragStart = [this] { motion.held = true; motion.tick (slider); };     // alive from the click...
        slider.onDragEnd   = [this] { motion.held = false; };                          // ...until it is let go
        slider.onValueChange = [this] { if (! motion.held && slider.isMouseOverOrDragging()) motion.poke = 0.25f; };
        slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (bare ? Slider::NoTextBox : Slider::TextBoxBelow, false, 70, 18);
        label.setJustificationType (Justification::centred);
        label.setFont (FontOptions (14.0f, Font::bold));
        slider.setRepaintsOnMouseActivity (true);
        slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        addAndMakeVisible (slider);
        if (! bare) addAndMakeVisible (label);
    }
    void upright() { slider.setSliderStyle (Slider::LinearVertical); slider.setSliderSnapsToMousePosition (false); resized(); }
    void attach (APVTS& s, const String& id, const String& text)
    {
        attachment.reset();
        label.setText (text, dontSendNotification);
        attachment = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
        if (auto* p = s.getParameter (id)) slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }
    void resized() override
    {
        auto r = getLocalBounds();
        if (! bare) label.setBounds (r.removeFromTop (18));
        if (slider.getSliderStyle() == Slider::LinearVertical) r.removeFromTop (6);        // room for the fader cap
        slider.setBounds (r);
    }
    bool bare;
    Motion motion;
    Slider slider; Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// Whatever has just appeared eases in over a few frames instead of popping.
struct FadeIn
{
    void start (Component& c) { finish(); target = &c; t = 0; c.setAlpha (0.2f); }
    bool tick()                                   // true on the frame it completes
    {
        if (target == nullptr) return false;
        t = jmin (1.0f, t + frameDt / 0.15f);
        target->setAlpha (0.2f + 0.8f * (1.0f - (1.0f - t) * (1.0f - t)));
        if (t < 1.0f) return false;
        target = nullptr;
        return true;
    }
    void finish() { if (target != nullptr) target->setAlpha (1.0f); target = nullptr; }
    Component* target = nullptr;
    float t = 0;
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

static void layRow (Rectangle<int> r, std::initializer_list<Component*> items)
{
    const int w = r.getWidth() / (int) items.size();
    for (auto* c : items) c->setBounds (r.removeFromLeft (w).reduced (6, 0));
}

static void paintPanel (Graphics& g, Component& c)
{
    const auto& t = themeOf (c);
    const auto r = c.getLocalBounds().toFloat().reduced (0.5f);
    g.setGradientFill (ColourGradient (t.panel.brighter (0.05f), 0, r.getY(), t.panel.withMultipliedAlpha (1.12f), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 14);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.07f), 0, r.getY(), Colours::transparentWhite, 0, r.getY() + 90, false));
    g.fillRoundedRectangle (r, 14);                                          // glass sheen
    g.setGradientFill (ColourGradient (t.accent.withAlpha (0.75f), 0, r.getY(), t.accent.withAlpha (0.16f), 0, r.getBottom(), false));
    g.drawRoundedRectangle (r, 14, 1);
}

// ============================================================== EQ tab
// Lightning in a plasma globe: each bolt wanders, forks, crackles and now and then jumps somewhere else.
struct Plasma
{
    static constexpr int kBolts = 7;
    struct Bolt { float pos = 0.5f, drift = 0, bright = 0.7f, reach = 0.7f; double next = 0; int64 seed = 1; };

    // amount is how deep the compression is, kick is how suddenly it just dug in.
    void advance (double now, float amount, float kickNow)
    {
        const float dt = (float) jlimit (0.0, 0.05, now - last);
        const bool hit = kickNow > 0.3f && kickNow > kick + 0.12f;          // a fresh pump restrikes several at once
        kick = jmax (kickNow, kick * std::exp (-dt / 0.11f));
        last = now;
        for (auto& b : bolts)
        {
            if (hit && rng.nextFloat() < 0.65f) b.next = 0;
            if (now >= b.next)                                   // strike: a new path to a new spot
            {
                b.pos = rng.nextFloat(); b.drift = (rng.nextFloat() - 0.5f) * 1.4f;
                b.bright = 1.0f; b.seed = rng.nextInt64();
                const float u = rng.nextFloat();
                b.reach = rng.nextInt (6) == 0 ? 1.0f : 0.22f + 0.68f * u;       // mostly uneven, now and then all the way
                const float wait = rng.nextFloat();
                b.next = now + 0.05 + (0.85 - 0.6 * amount) * wait * wait;        // mostly quick, sometimes it lingers
            }
            b.pos += (b.drift + (rng.nextFloat() - 0.5f) * 3.0f) * dt;
            if (b.pos < 0.0f || b.pos > 1.0f) { b.pos = jlimit (0.0f, 1.0f, b.pos); b.drift = -b.drift; }
            b.bright += (0.55f + 0.2f * rng.nextFloat() - b.bright) * jmin (1.0f, dt * 9.0f);
        }
    }
    // A jagged line made by repeatedly knocking midpoints sideways. The shape holds, the edges crackle.
    static Path jagged (Point<float> a, Point<float> b, float rough, int64 seed, int64 crackle)
    {
        Random shape (seed), jitter (seed ^ (crackle * 7919));
        std::array<float, 33> off {};
        float size = rough;
        for (int step = 16; step > 0; step /= 2, size *= 0.56f)
            for (int i = step; i < 32; i += step * 2)
                off[(size_t) i] = 0.5f * (off[(size_t) (i - step)] + off[(size_t) (i + step)])
                                + size * ((shape.nextFloat() - 0.5f) * 1.6f + (jitter.nextFloat() - 0.5f) * 0.7f);
        const auto d = b - a;
        const float len = jmax (1.0f, d.getDistanceFromOrigin());
        const Point<float> normal (-d.y / len, d.x / len);
        Path path;
        path.startNewSubPath (a);
        for (int i = 1; i <= 32; ++i) path.lineTo (a + d * (i / 32.0f) + normal * off[(size_t) i]);
        return path;
    }
    void draw (Graphics& g, const Theme& t, Point<float> from, float radius, float a0, float a1, float amount, float shimmer = 1.0f) const
    {
        const float presence = jmin (1.0f, amount * 3.5f) * shimmer;           // so it fades out, not blinks off
        const auto crackle = (int64) (last * 30.0);
        const int count = jlimit (2, kBolts, 2 + (int) (amount * 4.0f + kick * 3.0f));
        for (int n = 0; n < count; ++n)
        {
            const auto& b = bolts[(size_t) n];
            const float length = radius * jlimit (0.16f, 0.98f, b.reach * (0.45f + 0.6f * amount + 0.4f * kick));
            const auto to = from.getPointOnCircumference (length, a0 + b.pos * (a1 - a0));
            const float alpha = jmin (1.0f, b.bright * (0.5f + 0.55f * amount + 0.4f * kick)) * presence;
            const auto main = jagged (from, to, (9.0f + 20.0f * amount + 10.0f * kick) * (0.5f + 0.6f * b.reach), b.seed, crackle);
            drawFilament (g, t, main, (0.4f + 0.75f * amount + 0.55f * kick) * (0.6f + 0.6f * b.bright), alpha);
            Random fork (b.seed + 11);
            for (int f = 0; f < (b.bright > 0.72f ? 2 : 1); ++f)        // branches flare on a fresh strike
            {
                const auto start = main.getPointAlongPath (main.getLength() * (0.35f + 0.45f * fork.nextFloat()));
                const float turn = a0 + b.pos * (a1 - a0) + (fork.nextFloat() - 0.5f) * 2.2f;
                const auto end = start.getPointOnCircumference (length * (0.1f + 0.3f * fork.nextFloat()), turn);
                drawFilament (g, t, jagged (start, end, 8.0f, b.seed + 31 + f, crackle), 0.45f + 0.35f * amount, alpha * 0.7f, true);
            }
            drawSpark (g, t, to, (3.0f + 8.0f * amount) * (0.6f + 0.6f * b.bright), alpha);
        }
        drawSpark (g, t, from.translated (0, -radius * 0.2f), 10.0f + 18.0f * amount, 0.5f * amount * presence);
    }
    std::array<Bolt, kBolts> bolts;
    double last = 0;
    float kick = 0;
    Random rng;
};

struct Analyzer : Component
{
    Analyzer (BrotherProcessor& pr) : p (pr) { level.fill (-90.0f); crest.fill (-90.0f); setOpaque (true); }

    static constexpr float kMin = 20, kMax = 20000;
    float xFor (float f) const { return getWidth() * std::log (f / kMin) / std::log (kMax / kMin); }
    float fFor (float x) const { return kMin * std::pow (kMax / kMin, jlimit (0.0f, 1.0f, x / getWidth())); }
    float yFor (float db) const { return getHeight() * (0.5f - db / 40.0f); }          // EQ scale: +/-20 dB
    float dbFor (float y) const { return (0.5f - y / getHeight()) * 40.0f; }

    void update()
    {
        std::array<float, 16384> data {};
        std::array<float, 8192> quick {};
        const auto w = p.writePos.load (std::memory_order_acquire);
        for (uint32 i = 0; i < 8192; ++i) data[i] = p.scope[(size_t) ((w + 8192 + i) % 16384)].load (std::memory_order_relaxed);
        std::copy (data.begin() + 4096, data.begin() + 8192, quick.begin());
        std::array<float, 4096> snap {};
        std::copy (data.begin() + 6144, data.begin() + 8192, snap.begin());
        window.multiplyWithWindowingTable (data.data(), 8192);
        fft.performFrequencyOnlyForwardTransform (data.data());
        quickWindow.multiplyWithWindowingTable (quick.data(), 4096);
        quickFft.performFrequencyOnlyForwardTransform (quick.data());
        snapWindow.multiplyWithWindowingTable (snap.data(), 2048);
        snapFft.performFrequencyOnlyForwardTransform (snap.data());

        float moved = 0;
        const double sr = p.getSampleRate() > 0 ? p.getSampleRate() : 48000;
        for (size_t i = 0; i < level.size(); ++i)
        {
            const float t = i / float (level.size() - 1), f = kMin * std::pow (kMax / kMin, t);
            // short windows up top so hats and snares show the moment they happen, long ones down low for detail
            const int size = f > 3500.0f ? 2048 : f > 900.0f ? 4096 : 8192;
            const float* bins = f > 3500.0f ? snap.data() : f > 900.0f ? quick.data() : data.data();
            // one column per step: the loudest bin inside it, or interpolation where bins are wider than columns
            const float half = std::pow (kMax / kMin, 0.5f / (float) (level.size() - 1));
            const float lo = f / half * size / (float) sr, hi = f * half * size / (float) sr;
            float mag = 0;
            if (hi - lo < 1.0f)
            {
                const float at = f * size / (float) sr;
                const int bin = jmin ((int) at, size / 2 - 2);
                mag = jmap (at - (float) bin, bins[bin], bins[bin + 1]);
            }
            else for (int bin = (int) std::ceil (lo); bin <= (int) hi && bin < size / 2; ++bin) mag = jmax (mag, bins[bin]);
            mag /= size / 4.0f;
            const float db = Decibels::gainToDecibels (mag, -90.0f) + 4.5f * std::log2 (f / 1000.0f);   // display slope
            const float next = follow (level[i], jmax (db, -90.0f), 0.005f, 0.09f);
            moved = jmax (moved, next > -84.0f || level[i] > -84.0f ? std::abs (next - level[i]) : 0.0f);
            level[i] = next;
        }
        // SMOOTH cut line
        for (size_t i = 0; i < shown.size(); ++i)
        {
            const float next = follow (shown[i], p.cut[i].load (std::memory_order_relaxed), 0.012f, 0.05f);
            moved = jmax (moved, std::abs (next - shown[i]) * 3.0f);
            shown[i] = next;
        }
        lively = moved > 0.04f ? 1.5f : jmax (0.0f, lively - frameDt);
        const bool tracing = trace();
        const auto now = controlsHash();
        if (moved > 0.04f || tracing || now != seen) { seen = now; repaint(); }
    }
    // GHOST LINE: where the mix has been peaking over the last second or so. It rests on top of the
    // spectrum, gets knocked upward by each new peak, and sinks back gently.
    bool trace()                                  // true while the line needs redrawing
    {
        constexpr int reach = 7, count = 720;
        std::array<float, count> tallest {};
        for (int i = 0; i < count; ++i)
        {
            float m = -90.0f;
            for (int j = jmax (0, i - reach); j <= jmin (count - 1, i + reach); ++j) m = jmax (m, level[(size_t) j]);
            tallest[(size_t) i] = m;
        }
        const float dt = jmin (frameDt, 0.033f);
        bool visible = false, changing = false;
        for (int i = 0; i < count; ++i)
        {
            float sum = 0;                        // smoothing the tallest points never dips under a peak
            const int lo = jmax (0, i - reach), hi = jmin (count - 1, i + reach);
            for (int j = lo; j <= hi; ++j) sum += tallest[(size_t) j];
            const float target = sum / (float) (hi - lo + 1);
            auto& top = crest[(size_t) i]; auto& up = lift[(size_t) i]; auto& speed = rise[(size_t) i];
            const float before = top;
            if (target >= top)
            {
                if (target - top > 0.3f) speed += jmin (target - top, 6.0f) * 22.0f;
                top = follow (top, target, 0.03f, 0.03f);
                wait[(size_t) i] = 1.1f;
            }
            else if ((wait[(size_t) i] -= frameDt) <= 0)
                top = jmax (target, top - (target < -84.0f ? 34.0f : 7.0f) * frameDt);
            speed += (-220.0f * up - 9.0f * speed) * dt;          // a soft spring: the bounce
            up = jlimit (-3.0f, 11.0f, up + speed * dt);
            visible = visible || top > -80.0f;
            changing = changing || std::abs (top - before) > 0.02f || std::abs (speed) > 2.0f;
        }
        const bool was = ghosting;
        ghosting = visible;
        return changing || (visible && lively > 0) || was != visible;
    }
    void drawGhost (Graphics& g, const Theme& t)
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        const double now = Time::getMillisecondCounterHiRes() * 0.001;
        Random jitter ((int64) (now * 24.0) * 7919 + 5);
        const float phase = (float) std::fmod (now * 6.0, MathConstants<double>::twoPi);
        Path bolt;
        std::vector<Point<float>> stretch;                    // the line's knots, for the little tendrils
        stretch.reserve (100);
        Point<float> last, highest (0, H);
        bool pen = false;
        for (int k = 0; k <= 90; ++k)
        {
            const size_t i = (size_t) jmin (719, k * 8);
            const float shake = (jitter.nextFloat() - 0.5f) * 3.4f, kink = (jitter.nextFloat() - 0.5f) * 8.0f;
            if (crest[i] <= -80.0f) { pen = false; continue; }
            const Point<float> at (W * (float) i / 719.0f,
                                   jlimit (3.0f, H - 3.0f, H * (-crest[i] / 84.0f) - 8.0f - lift[i] + shake + std::sin ((float) k * 0.7f - phase) * 1.3f));
            if (! pen) bolt.startNewSubPath (at);
            else { bolt.lineTo ((last + at) * 0.5f + Point<float> (0, kink)); bolt.lineTo (at); }   // a kink between every knot
            last = at; pen = true;
            stretch.push_back (at);
            if (at.y < highest.y) highest = at;
        }
        const float glow = flicker (now, 91);
        if (stretch.size() > 8)
        {
            Random where ((int64) (now * 7.0) * 131 + 9);     // short forks that jump around the line
            for (int f = 0; f < 5; ++f)
            {
                const auto from = stretch[(size_t) where.nextInt ((int) stretch.size())];
                const auto to = from + Point<float> ((where.nextFloat() - 0.5f) * 30.0f, -6.0f - 13.0f * where.nextFloat());
                bolt.addPath (Plasma::jagged (from, to, 6.0f, where.nextInt64(), (int64) (now * 24.0)));   // stroked with the line
            }
        }
        // one wide halo, a bright body and a hot centre: the forks share the strokes, so they cost little
        g.setColour (t.glow.withAlpha (0.24f * glow));   g.strokePath (bolt, PathStrokeType (7.0f, PathStrokeType::beveled, PathStrokeType::butt));
        g.setColour (t.accent.withAlpha (0.85f * glow)); g.strokePath (bolt, PathStrokeType (2.2f, PathStrokeType::beveled, PathStrokeType::rounded));
        g.setColour (t.core.withAlpha (0.9f * glow));    g.strokePath (bolt, PathStrokeType (0.8f, PathStrokeType::beveled, PathStrokeType::butt));
        if (stretch.size() > 8) drawSpark (g, t, highest, 9.0f, 0.85f * glow);    // the tallest build-up
        const auto chip = Rectangle<float> (W - 142.0f, 10, 100, 20);
        g.setColour (Colours::black.withAlpha (0.7f)); g.fillRoundedRectangle (chip, 10);
        g.setColour (t.core); g.setFont (FontOptions (12.0f, Font::bold));
        g.drawText ("PEAK GHOST", chip, Justification::centred);
    }
    // Changes whenever anything drawn from the controls changes.
    double controlsHash() const
    {
        const auto k = p.readParams();
        double h = k.tilt * 3.1 + k.smooth * 7.7 + selected * 0.013;
        for (int b = 0; b < brother::kBands; ++b)
        {
            const auto& s = k.bands[(size_t) b];
            if (s.on) h = h * 1.0137 + (b + 1) * (s.freq + 31.0 * s.gain + 977.0 * s.q + 13.0 * (int) s.type);
        }
        return h;
    }
    // Background, grid and scale numbers never change, so they are drawn once into a sharp image.
    void drawGrid (float scale)
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        const auto& t = themeOf (*this);
        grid = Image (Image::RGB, jmax (1, roundToInt (W * scale)), jmax (1, roundToInt (H * scale)), true);
        gridDark = t.dark; gridScale = scale;
        Graphics g (grid);
        g.addTransform (AffineTransform::scale (grid.getWidth() / W, grid.getHeight() / H));
        g.fillAll (t.ink);
        g.setGradientFill (ColourGradient (t.ink.interpolatedWith (t.glow, 0.13f), W * 0.5f, 0, t.ink, W * 0.5f, H, false));
        g.fillRect (getLocalBounds());
        g.setFont (FontOptions (10.0f, Font::bold));
        for (float f : { 30.f, 40.f, 60.f, 80.f, 300.f, 400.f, 600.f, 800.f, 3000.f, 4000.f, 6000.f, 8000.f, 15000.f })
        { g.setColour (Colours::white.withAlpha (0.028f)); g.fillRect (xFor (f), 0.0f, 1.0f, H); }
        for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
        { g.setColour (Colours::white.withAlpha (0.085f)); g.fillRect (xFor (f), 0.0f, 1.0f, H); }
        for (int db : { -12, -6, 0, 6, 12 })
        {
            g.setColour (Colours::white.withAlpha (db == 0 ? 0.2f : 0.055f)); g.fillRect (0.0f, yFor ((float) db), W, 1.0f);
            g.setColour (Colours::white.withAlpha (0.35f));
            g.drawText ((db > 0 ? "+" : "") + String (db), (int) W - 32, (int) yFor ((float) db) - 6, 26, 12, Justification::right);
        }
    }

    void paint (Graphics& g) override
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        const auto& t = themeOf (*this);
        g.fillAll (t.ink);
        const auto frame = getLocalBounds().toFloat().reduced (0.5f);
        Path rounded; rounded.addRoundedRectangle (frame, 14);
        Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (rounded);
        const float scale = jlimit (0.5f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        if (grid.isNull() || gridDark != t.dark || std::abs (scale - gridScale) > 0.01f) drawGrid (scale);
        g.drawImage (grid, getLocalBounds().toFloat());

        Path spec;
        auto pt = [&] (size_t i) { return Point<float> (W * i / float (level.size() - 1), H * jlimit (0.0f, 1.0f, -level[i] / 84.0f)); };
        spec.startNewSubPath (pt (0));
        for (size_t i = 1; i < level.size(); ++i) spec.lineTo (pt (i));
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
        g.setGradientFill (rainbow (0.5f)); g.fillPath (fill);
        g.setGradientFill (ColourGradient (Colours::transparentBlack, 0, H * 0.35f, t.ink.withAlpha (0.82f), 0, H, false));
        g.fillPath (fill);                                                   // colour fades into the floor
        g.setGradientFill (rainbow (0.25f)); g.strokePath (spec, PathStrokeType (3));
        g.setGradientFill (rainbow (1.0f));  g.strokePath (spec, PathStrokeType (1.0f));
        if (ghosting) drawGhost (g, t);

        g.setFont (FontOptions (10.0f, Font::bold)); g.setColour (Colours::white.withAlpha (0.6f));
        for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
            g.drawText (f < 1000 ? String ((int) f) : String ((int) f / 1000) + "k", (int) xFor (f) - 20, (int) H - 15, 40, 12, Justification::centred);

        // Combined EQ curve.
        const auto params = p.readParams();
        const double sr = p.getSampleRate() > 0 ? p.getSampleRate() : 48000;
        std::vector<brother::SvfCoefs> cs;
        for (auto& b : params.bands) if (b.on) cs.push_back (brother::SvfCoefs::make (b.type, b.freq, b.q, b.gain, sr));
        cs.push_back (brother::SvfCoefs::make (brother::FilterType::LowShelf, 900, 0.4, -params.tilt, sr));
        cs.push_back (brother::SvfCoefs::make (brother::FilterType::HighShelf, 900, 0.4, params.tilt, sr));
        // Each band glows in its own colour, the selected one strongest.
        const float zero = yFor (0.0f);
        int index = 0;
        for (int band = 0; band < brother::kBands; ++band)
        {
            if (! params.bands[(size_t) band].on) continue;
            const auto& c = cs[(size_t) index++];
            Path shape;
            shape.startNewSubPath (0, zero);
            for (int x = 0; x <= getWidth(); x += 4)
                shape.lineTo ((float) x, yFor ((float) jlimit (-30.0, 30.0, c.magnitudeDb (fFor ((float) x), sr))));
            Path line (shape);                                   // outline without the flat baseline
            shape.lineTo (W, zero); shape.closeSubPath();
            const auto col = Colour::fromHSV (band / (float) brother::kBands, 0.8f, 1.0f, 1.0f);
            g.setColour (col.withAlpha (band == selected ? 0.24f : 0.11f)); g.fillPath (shape);
            if (band == selected) { g.setColour (col.withAlpha (0.8f)); g.strokePath (line, PathStrokeType (1.0f)); }
        }
        Path curve;
        for (int x = 0; x <= getWidth(); x += 2)
        {
            double db = 0;
            for (auto& c : cs) db += c.magnitudeDb (fFor ((float) x), sr);
            const float y = yFor ((float) jlimit (-30.0, 30.0, db));
            if (x == 0) curve.startNewSubPath (0, y); else curve.lineTo ((float) x, y);
        }
        g.setColour (t.glow.withAlpha (0.2f));        g.strokePath (curve, PathStrokeType (9.0f));
        g.setColour (Colours::white.withAlpha (0.25f)); g.strokePath (curve, PathStrokeType (4.5f));
        g.setColour (Colours::white);                 g.strokePath (curve, PathStrokeType (2.0f));

        // SMOOTH: a white-hot magenta line hanging from the top shows where, and how hard, it is cutting.
        if (params.smooth > 0)
        {
            Path cuts, area;
            area.startNewSubPath (0, 0);
            for (size_t i = 0; i < shown.size(); ++i)
            {
                const float x = W * (i + 0.5f) / (float) shown.size(), y = 4.0f + H * 0.55f * jlimit (0.0f, 1.0f, shown[i] / 30.0f);
                if (i == 0) cuts.startNewSubPath (x, y); else cuts.lineTo (x, y);
                area.lineTo (x, y);
            }
            area.lineTo (W, 0); area.closeSubPath();
            g.setColour (Colour (0xffff2bd6).withAlpha (0.28f)); g.fillPath (area);
            g.setColour (Colour (0xffff2bd6).withAlpha (0.35f)); g.strokePath (cuts, PathStrokeType (6));
            g.setColour (Colour (0xffffb3f2));                   g.strokePath (cuts, PathStrokeType (1.8f));
            g.setFont (FontOptions (12.0f, Font::bold));
            g.setColour (Colours::black.withAlpha (0.7f)); g.fillRoundedRectangle (10, 10, 96, 20, 10);
            g.setColour (Colour (0xffffb3f2)); g.drawText ("SMOOTH CUT", 10, 10, 96, 20, Justification::centred);
        }

        for (int b = 0; b < brother::kBands; ++b)
        {
            const auto& s = params.bands[(size_t) b];
            if (! s.on) continue;
            const bool sel = b == selected;
            const auto at = node (s);
            const auto col = Colour::fromHSV (b / (float) brother::kBands, 0.85f, 1.0f, 1.0f);
            const auto dot = Rectangle<float> (20, 20).withCentre (at);
            g.setColour (col.withAlpha (sel ? 0.35f : 0.18f)); g.fillEllipse (dot.expanded (sel ? 8.0f : 4.0f));
            g.setColour (t.ink);                               g.fillEllipse (dot);
            g.setColour (col);                                 g.drawEllipse (dot, 2.5f);
            if (sel) { g.setColour (Colours::white); g.drawEllipse (dot.expanded (4), 1.2f); }
            g.setColour (Colours::white); g.setFont (FontOptions (11.0f, Font::bold));
            g.drawText (String (b + 1), dot, Justification::centred);
        }
        if (const auto& s = params.bands[(size_t) selected]; s.on)          // readout beside the selected band
        {
            const auto at = node (s);
            const String text = (s.freq >= 1000 ? String (s.freq / 1000, 2) + " kHz" : String (roundToInt (s.freq)) + " Hz")
                              + (hasGain (s.type) ? "   " + String (s.gain > 0 ? "+" : "") + String (s.gain, 1) + " dB" : String())
                              + "   Q " + String (s.q, 1);
            const auto chip = Rectangle<float> (168, 22).withCentre ({ jlimit (90.0f, W - 90.0f, at.x), at.y > 56 ? at.y - 30 : at.y + 30 });
            g.setColour (t.ink.withAlpha (0.92f)); g.fillRoundedRectangle (chip, 11);
            g.setColour (Colour::fromHSV (selected / (float) brother::kBands, 0.8f, 1.0f, 1.0f)); g.drawRoundedRectangle (chip, 11, 1.2f);
            g.setColour (Colours::white); g.setFont (FontOptions (11.0f, Font::bold));
            g.drawText (text, chip, Justification::centred);
        }
        g.setColour (t.accent.withAlpha (0.55f)); g.drawRoundedRectangle (frame, 14, 1.4f);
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
    dsp::FFT fft { 13 };
    dsp::WindowingFunction<float> window { 8192, dsp::WindowingFunction<float>::hann, false };
    dsp::FFT quickFft { 12 };
    dsp::WindowingFunction<float> quickWindow { 4096, dsp::WindowingFunction<float>::hann, false };
    dsp::FFT snapFft { 11 };
    dsp::WindowingFunction<float> snapWindow { 2048, dsp::WindowingFunction<float>::hann, false };
    Image grid;
    float gridScale = 0;
    bool gridDark = false;
    double seen = 0;
    std::array<float, 720> level {}, crest {}, lift {}, rise {}, wait {};
    std::array<float, 240> shown {};
    float lively = 0;
    bool ghosting = false;
    int selected = 0, dragging = -1;
    std::function<void (int)> onSelect;
};

struct EqPage : Component
{
    EqPage (BrotherProcessor& pr) : p (pr), analyzer (pr), position (pr.state, "eqPos", { "PRE COMP", "POST COMP" })
    {
        addAndMakeVisible (position);
        for (int i = 0; i < brother::kBands; ++i) bandBox.addItem ("Band " + String (i + 1), i + 1);
        typeBox.addItemList ({ "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" }, 1);
        onButton.setClickingTogglesState (true);
        hint.setText ("Double-click: add / remove band.  Drag: move.  Scroll: width.", dontSendNotification);
        hint.setJustificationType (Justification::centred);
        hint.setColour (Label::textColourId, Colours::white.withAlpha (0.55f));
        analyzer.setOpaque (true);
        tilt.attach (p.state, "tilt", "TILT");
        smooth.attach (p.state, "smooth", "SMOOTH");
        focus.attach (p.state, "focus", "FOCUS");
        for (Component* c : std::initializer_list<Component*> { &analyzer, &bandBox, &typeBox, &onButton, &freq, &gain, &q, &tilt, &smooth, &focus, &hint })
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
    void paint (Graphics& g) override
    {
        paintPanel (g, *this);
        const auto& t = themeOf (*this);
        const char* titles[] = { "BAND", "SHAPE", "TONE" };
        for (int i = 0; i < 3; ++i)
        {
            const auto card = cards[i].toFloat();
            g.setColour (t.ink.withAlpha (0.82f)); g.fillRoundedRectangle (card, 14);
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.08f), 0, card.getY(), Colours::transparentWhite, 0, card.getY() + 60, false));
            g.fillRoundedRectangle (card, 14);
            g.setColour (t.accent.withAlpha (0.4f)); g.drawRoundedRectangle (card, 14, 1.0f);
            if (auto* l = dynamic_cast<BrotherLook*> (&getLookAndFeel()))
                drawNeon (g, t, l->lettering, titles[i], card.withHeight (20).translated (0, 4), 12);
        }
        const auto box = smoothBox.toFloat();
        g.setColour (t.ink.withAlpha (0.82f)); g.fillRoundedRectangle (box, 14);
        g.setColour (t.glow.withAlpha (0.14f)); g.fillRoundedRectangle (box, 14);
        g.setColour (t.accent.withAlpha (0.85f)); g.drawRoundedRectangle (box, 14, 1.8f);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto bottom = r.removeFromBottom (164);
        auto row = r.removeFromBottom (32);
        position.setBounds (row.removeFromRight (270).reduced (0, 2));
        hint.setBounds (row);
        analyzer.setBounds (r);
        bottom.removeFromTop (4);
        cards[0] = bottom.removeFromLeft (148);
        smoothBox = bottom.removeFromRight (340);
        bottom.removeFromLeft (8); bottom.removeFromRight (8);
        cards[2] = bottom.removeFromRight (108); bottom.removeFromRight (8);
        cards[1] = bottom;
        auto select = cards[0].withTrimmedTop (26).reduced (10, 4);
        bandBox.setBounds (select.removeFromTop (34).reduced (0, 3));
        typeBox.setBounds (select.removeFromTop (34).reduced (0, 3));
        onButton.setBounds (select.removeFromTop (34).reduced (0, 3));
        layRow (smoothBox.reduced (6, 4), { &smooth, &focus });
        layRow (cards[1].withTrimmedTop (24).reduced (4, 0).withSizeKeepingCentre (cards[1].getWidth() - 8, 116), { &freq, &gain, &q });
        layRow (cards[2].withTrimmedTop (24).withSizeKeepingCentre (100, 116), { &tilt });
    }
    BrotherProcessor& p;
    Analyzer analyzer;
    ModelSwitch position;
    ComboBox bandBox, typeBox;
    TextButton onButton { "BAND ON" };
    Knob freq, gain, q, tilt, smooth, focus;
    Rectangle<int> smoothBox;
    Rectangle<int> cards[3];
    Label hint;
    std::unique_ptr<APVTS::ComboBoxAttachment> typeAttach;
    std::unique_ptr<APVTS::ButtonAttachment> onAttach;
};

// ============================================================== meters

// The glow of a gain reduction meter: lights the moment compression starts, holds the peak for an
// instant, then takes 0.3 s to fade away.
struct Afterglow
{
    bool tick (float grDb)                        // true while there is something to redraw
    {
        const float want = grDb > 0.05f ? std::pow (jlimit (0.0f, 1.0f, grDb / full), 0.5f) : 0.0f;
        const float before = level;
        if (want >= level) { level = peak = want; held = 0.04f; }
        else if ((held -= frameDt) <= 0) level = jmax (want, level - peak * frameDt / 0.3f);
        return level > 0.0f || before > 0.0f;
    }
    float level = 0, peak = 0, held = 0;
    float full = 7.0f;                           // the reduction that lights it completely
};

// Moving-needle meter.
struct VuMeter : Component
{
    void set (float grDb, float levelDb = -100.0f, int mode = 0, float offset = 0)
    {
        gr = follow (gr, grDb, 0.012f, 0.085f);
        const float vu = mode == 0 ? -gr : jlimit (-20.0f, 3.0f, levelDb + 14.0f - offset);
        needle = mode == 0 ? vu : follow (needle, vu, 0.045f, 0.11f);
        source = mode;
        average += (1.0f - std::exp (-frameDt / 0.16f)) * (gr - average);
        const bool shining = after.tick (grDb);
        if (after.level > 0) plasma.advance (Time::getMillisecondCounterHiRes() * 0.001, after.level, jlimit (0.0f, 1.0f, (gr - average) / 2.2f));
        if (shining || std::abs (needle - drawn) > 0.01f)
        {
            drawn = needle;
            repaint();
        }
    }
    static float angleFor (float vu)        // -20..+3 VU across the arc, expanded near zero like a real VU
    {
        const float pos = (std::pow (10.0f, jlimit (-20.0f, 3.0f, vu) / 20.0f) - 0.1f) / (std::pow (10.0f, 3.0f / 20.0f) - 0.1f);
        return -0.85f + 1.7f * pos;
    }
    void paint (Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const float amount = after.level;
        const float shimmer = amount > 0 ? flicker (Time::getMillisecondCounterHiRes() * 0.001, getX() + 3) : 1.0f;
        const auto r = getLocalBounds().toFloat().reduced (7);
        for (int i = 3; i >= 1; --i)                                  // outer glow
        {
            g.setColour (t.glow.withAlpha (amount * shimmer * 0.26f));
            g.drawRoundedRectangle (r.expanded ((float) i * 2.0f), 12, 3.0f);
        }
        const auto face = t.dark ? Colour (0xff05040c) : Colour (0xff100202);
        const auto ink = t.dark ? Colour (0xffd8d2ff) : Colour (0xffffd2c4);
        g.setColour (face.interpolatedWith (t.glow, amount * shimmer * 0.48f));
        g.fillRoundedRectangle (r, 10);
        g.setColour (t.accent.withAlpha (0.55f)); g.drawRoundedRectangle (r, 10, 1.6f);

        const Point<float> pivot (r.getCentreX(), r.getBottom() + r.getHeight() * 0.10f);
        const float radius = r.getHeight() * 0.86f;
        g.setFont (FontOptions (10.0f, Font::bold));
        for (float vu : { -20.f, -10.f, -7.f, -5.f, -3.f, -2.f, -1.f, 0.f, 1.f, 2.f, 3.f })
        {
            const float a = angleFor (vu);
            g.setColour (vu > 0 ? t.flame.brighter (0.3f) : ink);
            g.drawLine ({ pivot.getPointOnCircumference (radius, a), pivot.getPointOnCircumference (radius + 6, a) }, 1.5f);
            if (vu != -2.f && vu != 2.f)
                g.drawText (String (std::abs ((int) vu)), Rectangle<float> (22, 12).withCentre (pivot.getPointOnCircumference (radius + 13, a)), Justification::centred);
        }
        g.setColour (ink);
        g.setFont (FontOptions (12.0f, Font::bold));
        g.drawText (source == 0 ? "GAIN REDUCTION" : "VU", r.withTrimmedTop (r.getHeight() * 0.48f).withHeight (16), Justification::centred);

        Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (r.toNearestInt());
        const float a = angleFor (needle);
        if (amount > 0.01f) plasma.draw (g, t, pivot, radius, a - 0.18f - amount * 0.5f, a + 0.18f + amount * 0.5f, amount, shimmer);
        g.setColour (t.core);
        g.drawLine ({ pivot, pivot.getPointOnCircumference (radius + 5, a) }, 2.2f);
    }
    Plasma plasma;
    Afterglow after;
    float gr = 0, average = 0, needle = 0, drawn = 99;
    int source = 0;
};

// Segmented LED bar, lying down or standing up.
struct LedBar : Component
{
    LedBar (const String& n, float lo, float hi, int segs, bool reduction, bool standing = false)
        : name (n), low (lo), high (hi), segments (segs), isGr (reduction), upright (standing) {}
    void set (float v)
    {
        const float next = follow (value, v, 0.009f, 0.11f);
        const bool shining = isGr && after.tick (v);
        if (std::abs (next - value) > 0.02f || shining) { value = next; repaint(); }
    }
    void paint (Graphics& g) override
    {
        const auto& t = themeOf (*this);
        auto r = getLocalBounds().toFloat();
        g.setColour (Colours::white.withAlpha (0.85f));
        g.setFont (FontOptions (10.0f, Font::bold));
        if (upright) g.drawText (name, r.removeFromTop (16), Justification::centred);
        else g.drawText (name, r.removeFromLeft (44), Justification::centredLeft);
        if (isGr && after.level > 0.01f)
        {
            const float shine = after.level * flicker (Time::getMillisecondCounterHiRes() * 0.001, getY() + 9);
            g.setColour (t.glow.withAlpha (0.50f * shine)); g.fillRoundedRectangle (r, 7);
            g.setColour (t.core.withAlpha (0.75f * shine)); g.drawRoundedRectangle (r.reduced (0.75f), 7, 1.5f);
        }
        const float size = (upright ? r.getHeight() : r.getWidth()) / (float) segments, frac = jlimit (0.0f, 1.0f, (value - low) / (high - low));
        for (int i = 0; i < segments; ++i)
        {
            const float at = i / (float) (segments - 1);
            const bool lit = (i + 0.5f) / segments < frac;
            const auto c = isGr ? t.accent.interpolatedWith (Colour (0xffff2222), at)
                                : at > 0.92f ? Colour (0xffff2b2b) : at > 0.75f ? Colour (0xffffd21f) : Colour (0xff35e06a);
            const auto seg = upright ? Rectangle<float> (r.getX() + 3, r.getBottom() - (float) (i + 1) * size, r.getWidth() - 6, jmax (1.0f, size - 1.5f))
                                     : Rectangle<float> (r.getX() + (isGr ? 4.0f : 0.0f) + i * size * (isGr ? 1.0f - 8.0f / r.getWidth() : 1.0f), r.getY() + (isGr ? 5 : 2),
                                                         jmax (1.0f, size - 1.7f), r.getHeight() - (isGr ? 10 : 4));
            if (lit && isGr) { g.setColour (c.withAlpha (0.3f * frac)); g.fillRect (seg.expanded (1.5f)); }
            g.setColour (lit ? c : c.withAlpha (0.13f));
            g.fillRect (seg);
        }
    }
    String name; float low, high; int segments; bool isGr, upright;
    float value = -100;
    Afterglow after;
};

// A tall glass tube for the fader limiter's gain reduction: it fills from the top, with plasma
// crackling down inside it that glows on and dies away with the limiting.
struct GrTube : Component
{
    static constexpr float kRange = 6.0f;          // this limiter is for a few dB, so the scale spends itself there
    GrTube() { after.full = 3.5f; }
    void set (float db)
    {
        float next = follow (value, db, 0.009f, 0.11f);
        if (next < 0.03f) next = 0;
        const bool shining = after.tick (db);
        average += (1.0f - std::exp (-frameDt / 0.16f)) * (next - average);
        if (after.level > 0) plasma.advance (Time::getMillisecondCounterHiRes() * 0.001, after.level, jlimit (0.0f, 1.0f, (next - average) / 1.2f));
        const bool moved = next != value;
        value = next;
        if (shining || moved) repaint();
    }
    void paint (Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const double now = Time::getMillisecondCounterHiRes() * 0.001;
        const float shimmer = after.level > 0 ? flicker (now, 57) : 1.0f, amount = after.level;
        auto r = getLocalBounds().toFloat();
        g.setColour (t.accent); g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText ("GAIN REDUCTION", r.removeFromTop (18), Justification::centred);
        const auto readout = r.removeFromBottom (24);
        const auto tube = r.withSizeKeepingCentre (76.0f, r.getHeight() - 8);
        for (int i = 4; i >= 1; --i)
        {
            g.setColour (t.glow.withAlpha (0.24f * amount * shimmer));
            g.drawRoundedRectangle (tube.expanded ((float) i * 2.8f), 18, 4.0f);
        }
        g.setColour (Colour (0xff040308).interpolatedWith (t.glow, 0.4f * amount * shimmer)); g.fillRoundedRectangle (tube, 16);
        const float level = jlimit (0.0f, 1.0f, value / kRange);
        const auto inner = tube.reduced (4);
        {
            Graphics::ScopedSaveState clip (g);
            g.reduceClipRegion (inner.toNearestInt());
            const auto fill = inner.withHeight (inner.getHeight() * level);
            g.setGradientFill (ColourGradient (t.glow.withAlpha (0.35f), 0, fill.getY(), t.accent.withAlpha (0.85f), 0, fill.getBottom() + 1, false));
            g.fillRect (fill);
            if (amount > 0.01f)
            {
                const float presence = jmin (1.0f, amount * 3.5f) * shimmer;
                const auto crackle = (int64) (now * 30.0);
                for (int n = 0; n < 6; ++n)
                {
                    const auto& b = plasma.bolts[(size_t) n];
                    const float length = inner.getHeight() * jlimit (0.08f, 1.0f, jmax (level, 0.14f) * (0.55f + 0.65f * b.reach));
                    const Point<float> from (inner.getCentreX() + (n - 2.5f) * 7.0f, inner.getY());
                    const Point<float> to (inner.getX() + inner.getWidth() * (0.06f + 0.88f * b.pos), inner.getY() + length);
                    drawFilament (g, t, Plasma::jagged (from, to, 10.0f + 16.0f * amount, b.seed, crackle), 0.65f + 1.0f * amount, b.bright * presence, n > 2);
                    drawSpark (g, t, to, 6.0f + 11.0f * amount, b.bright * presence);
                }
                if (level > 0.01f)                          // an arc across the tube marks the exact reduction
                {
                    const float y = fill.getBottom();
                    drawFilament (g, t, Plasma::jagged ({ inner.getX(), y }, { inner.getRight(), y }, 6.0f + 6.0f * amount, 9001, crackle),
                                  1.0f + 0.8f * amount, presence);
                    drawSpark (g, t, { inner.getCentreX(), y }, 14.0f + 16.0f * amount, 0.6f * presence);
                }
            }
        }
        g.setColour (t.accent.withAlpha (0.8f)); g.drawRoundedRectangle (tube, 16, 1.8f);
        g.setColour (Colours::white.withAlpha (0.10f)); g.fillRoundedRectangle (tube.withTrimmedRight (tube.getWidth() * 0.72f).reduced (3, 8), 7);
        g.setFont (FontOptions (11.0f, Font::bold));
        for (int db = 0; db <= (int) kRange; ++db)
        {
            const float y = inner.getY() + inner.getHeight() * (float) db / kRange;
            g.setColour (Colours::white.withAlpha (0.6f));
            g.fillRect (tube.getRight() + 4, y - 0.5f, 6.0f, 1.0f);
            g.drawText (String (db), Rectangle<float> (tube.getRight() + 13, y - 6, 20, 12), Justification::centredLeft);
        }
        g.setColour (Colours::white); g.setFont (FontOptions (19.0f, Font::bold));
        g.drawText (value > 0 ? "-" + String (value, 1) + " dB" : String ("0.0 dB"), readout, Justification::centred);
    }
    Plasma plasma;
    Afterglow after;
    float value = 0, average = 0;
};

// ============================================================== faceplates
// A faceplate is a list of controls placed where they sit on that style of hardware.
struct Faceplate : Component
{
    Faceplate (APVTS& s) : state (s) {}
    void knob (const char* id, const char* name, int x, int y, int w, int h)
    {
        auto* k = knobs.add (new Knob());
        k->attach (state, id, name);
        add (k, x, y, w, h);
    }
    void fader (const char* id, const char* name, int x, int y, int w, int h) { knob (id, name, x, y, w, h); knobs.getLast()->upright(); }
    void sw (const char* id, const char* name, StringArray options, int x, int y, int w)
    {
        title (name, x, y, w);
        add (switches.add (new ModelSwitch (state, id, options)), x, y + 17, w, 28);
    }
    void toggle (const char* id, const char* name, int x, int y, int w)
    { add (buttons.add (new PowerButton (state, id, name)), x, y, w, 30); }
    void title (const String& text, int x, int y, int w)
    {
        auto* l = labels.add (new Label ({}, text));
        l->setJustificationType (Justification::centred);
        l->setFont (FontOptions (12.0f, Font::bold));
        add (l, x, y, w, 16);
    }
    void add (Component* c, int x, int y, int w, int h) { addAndMakeVisible (c); c->setBounds (x, y, w, h); }
    APVTS& state;
    OwnedArray<Knob> knobs; OwnedArray<ModelSwitch> switches; OwnedArray<PowerButton> buttons; OwnedArray<Label> labels;
};
// All faceplates are 908 x 418.

// ============================================================== compressor tab
// The one-slider polish control at the top of BUFFS, with what each of its three bands is doing and its blend.
struct SparkBar : Component
{
    SparkBar (BrotherProcessor& pr) : p (pr), mix (true)
    {
        slider.setSliderStyle (Slider::LinearHorizontal);
        slider.setTextBoxStyle (Slider::TextBoxRight, false, 60, 22);
        attachment = std::make_unique<APVTS::SliderAttachment> (p.state, "spark", slider);
        slider.setDoubleClickReturnValue (true, 0.0);
        slider.setRepaintsOnMouseActivity (true);
        addAndMakeVisible (slider);
        mix.attach (p.state, "sparkMix", "");
        mix.slider.onValueChange = [this] { repaint (mixText); if (! mix.motion.held && mix.slider.isMouseOverOrDragging()) mix.motion.poke = 0.25f; };
        addAndMakeVisible (mix);
    }
    void refresh()
    {
        motion.tick (slider);
        bool moved = false;
        for (size_t b = 0; b < 3; ++b)
        {
            const float next = follow (shown[b], p.sparkGr[b].load(), 0.012f, 0.12f);
            if (std::abs (next - shown[b]) > 0.01f) { shown[b] = next; moved = true; }
        }
        if (moved) repaint();
        if (std::abs (motion.shown - tint) > 0.01f) { tint = motion.shown; repaint(); }
    }
    void resized() override
    {
        slider.setBounds (188, 8, getWidth() - 188 - 326, getHeight() - 16);
        mix.setBounds (getWidth() - 48, (getHeight() - 42) / 2, 42, 42);
        mixText = { getWidth() - 98, 6, 48, getHeight() - 12 };
    }
    void paint (Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const auto box = getLocalBounds().toFloat().reduced (1);
        g.setColour (t.ink.withAlpha (0.92f)); g.fillRoundedRectangle (box, 12);
        g.setColour (t.glow.withAlpha (0.12f + 0.25f * tint)); g.fillRoundedRectangle (box, 12);
        g.setColour (t.accent.withAlpha (0.85f)); g.drawRoundedRectangle (box, 12, 1.5f);
        if (auto* l = dynamic_cast<BrotherLook*> (&getLookAndFeel()))
            drawNeon (g, t, l->lettering, "SPARKLE", { 10, 4, 172, (float) getHeight() - 8 }, 22);
        const char* names[] = { "LOW", "MID", "HIGH" };
        for (int b = 0; b < 3; ++b)
        {
            const Rectangle<float> r (getWidth() - 314.0f + 70.0f * b, 9, 64, getHeight() - 18.0f);
            g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (r, 5);
            g.setColour (t.glow.withAlpha (0.85f));
            g.fillRoundedRectangle (r.withWidth (r.getWidth() * jlimit (0.0f, 1.0f, shown[(size_t) b] / 6.0f)), 5);
            g.setColour (Colours::white); g.setFont (FontOptions (10.0f, Font::bold));
            g.drawText (String (names[b]) + " -" + String (shown[(size_t) b], 1), r, Justification::centred);
        }
        auto text = mixText;
        g.setColour (t.accent); g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText ("MIX", text.removeFromTop (text.getHeight() / 2), Justification::centredRight);
        g.setColour (Colours::white);
        g.drawText (String (roundToInt (mix.slider.getValue())) + "%", text, Justification::centredRight);
    }
    BrotherProcessor& p;
    Slider slider;
    Knob mix;
    Motion motion;
    Rectangle<int> mixText;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
    std::array<float, 3> shown {};
    float tint = 0;
};

struct CompPage : Component
{
    CompPage (BrotherProcessor& pr)
        : p (pr), model (pr.state, "compModel", { "Manly", "Thiccly", "Girthy" }), power (pr.state, "compOn", "COMP ON"),
          mu (pr.state), iron (pr.state), alpha (pr.state), extras (pr.state),
          buffs (pr.state), buffsButton (pr.state, "buffsOn", "BUFFS"), spark (pr)
    {
        addChildComponent (buffs);
        addChildComponent (spark);
        spark.slider.onDragStart = [this] { spark.motion.held = true; };
        spark.slider.onDragEnd   = [this] { spark.motion.held = false; };
        addAndMakeVisible (buffsButton);
        buffs.knob ("sat", "SATURATION", 6, 0, 140, 150);
        buffs.knob ("satColor", "COLOR", 150, 6, 116, 130);
        buffs.knob ("satHp", "HIGH PASS", 270, 6, 108, 130);
        buffs.knob ("satMix", "SAT MIX", 382, 6, 108, 130);
        buffs.sw ("satStyle", "SATURATION TYPE", { "HEAT", "ANALOG", "TUBE" }, 498, 48, 224);
        buffs.title ("warm < 50 flat > bright", 140, 136, 140);
        buffs.toggle ("wumbo", "WUMBO", 530, 8, 160);
        buffs.knob ("warmth", "WARMTH", 726, 6, 92, 130);
        buffs.knob ("air", "AIR", 818, 6, 92, 130);
        for (auto* f : { &mu, &iron, &alpha }) addChildComponent (f);
        for (Component* c : std::initializer_list<Component*> { &model, &power, &extras }) addAndMakeVisible (c);

        // Variable-mu: a meter each side, stepped input, threshold, attack, recovery, output.
        mu.add (&muL, 60, 0, 300, 170); mu.add (&muR, 548, 0, 300, 170);
        mu.sw ("muMode", "COMP / LIMIT", { "COMP", "LIMIT" }, 374, 30, 160);
        mu.sw ("muHp", "HP SIDECHAIN", { "OUT", "IN" }, 374, 100, 160);
        mu.knob ("muIn", "DUAL INPUT", 20, 190, 170, 190);
        mu.knob ("muThresh", "THRESHOLD", 200, 190, 160, 190);
        mu.knob ("muAttack", "ATTACK", 374, 215, 160, 165);
        mu.knob ("muRecovery", "RECOVERY", 548, 190, 160, 190);
        mu.knob ("muOut", "OUTPUT", 718, 190, 170, 190);

        // Iron: meters in the middle, a column of controls either side.
        iron.add (&irL, 228, 0, 224, 150); iron.add (&irR, 456, 0, 224, 150);
        iron.knob ("irIn", "INPUT", 4, 0, 108, 130);        iron.knob ("irOut", "OUTPUT", 796, 0, 108, 130);
        iron.knob ("irThresh", "THRESHOLD", 114, 0, 112, 150); iron.knob ("irBias", "TUBE BIAS", 682, 0, 112, 150);
        iron.knob ("irAttack", "ATTACK", 60, 160, 150, 160);   iron.knob ("irRelease", "RELEASE", 226, 160, 150, 160);
        iron.knob ("irRect", "RECTIFIER", 532, 160, 150, 160); iron.knob ("irSc", "SIDECHAIN EQ", 698, 160, 150, 160);
        iron.sw ("irVu", "VU METER", { "GR", "0", "+10" }, 384, 165, 140);
        iron.sw ("irTone", "TAPE / BYP / AIR", { "TAPE", "BYP", "AIR" }, 354, 240, 200);

        // Alpha: twin meters in the centre, dynamics on the left, filters and output on the right.
        alpha.add (&alL, 300, 0, 152, 130); alpha.add (&alR, 456, 0, 152, 130);
        alpha.knob ("alThresh", "THRESH", 0, 0, 100, 130); alpha.knob ("alAttack", "ATTACK", 100, 0, 100, 130);
        alpha.knob ("alRelease", "RELEASE", 0, 140, 100, 130); alpha.knob ("alRatio", "RATIO", 100, 140, 100, 130);
        alpha.toggle ("alFf", "FEED FWD", 196, 40, 100);
        alpha.toggle ("alAutoA", "AUTO ATK", 196, 80, 100);
        alpha.toggle ("alAutoR", "AUTO REL", 196, 120, 100);
        alpha.knob ("alNvGain", "EQ GAIN", 620, 0, 96, 130); alpha.knob ("alNvFreq", "EQ FREQ", 716, 0, 96, 130);
        alpha.toggle ("alNvOn", "EQ ON", 816, 50, 90);
        alpha.knob ("alScFreq", "SC FILTER", 620, 140, 96, 130); alpha.knob ("alClip", "SOFT CLIP", 716, 140, 96, 130);
        alpha.toggle ("alClipOn", "CLIP ON", 816, 190, 90);
        alpha.knob ("alGain", "GAIN", 390, 140, 128, 150);
        alpha.toggle ("alXfmr", "IRON CORE", 260, 200, 120);
        alpha.title ("(MIX and WIDTH are below)", 300, 300, 308);

        
        extras.knob ("drive", "DRIVE", 100, 0, 100, 92);
        extras.knob ("pump", "PUMP", 204, 0, 100, 92);
        extras.knob ("mix", "MIX", 308, 0, 100, 92);
        extras.knob ("width", "WIDTH", 412, 0, 100, 92);

        model.onChange = [this] (int m)
        {
            Faceplate* faces[] = { &mu, &iron, &alpha };
            for (int n = 0; n < 3; ++n) faces[n]->setVisible (n == m);
            if (chosen >= 0 && chosen != m) fade.start (*faces[jlimit (0, 2, m)]);
            chosen = m;
        };
        model.attachment.sendInitialUpdate();
    }
    void refresh()
    {
        const float gr = p.live.comp;
        const float out = Decibels::gainToDecibels (p.live.out, -90.0f) - 6.0f;
        const int src = roundToInt (p.state.getRawParameterValue ("irVu")->load());
        fade.tick();
        const float want = p.state.getRawParameterValue ("buffsOn")->load() > 0.5f ? 1.0f : 0.0f;
        if (opening != want)
        {
            opening = follow (opening, want, 0.055f, 0.055f);
            if (std::abs (opening - want) < 0.004f) opening = want;
            arrange();
        }
        if (spark.isVisible()) spark.refresh();
        if (mu.isVisible()) { muL.set (gr); muR.set (gr); }
        if (iron.isVisible()) { irL.set (gr, out, src, src == 2 ? 10.0f : 0.0f); irR.set (gr, out, src, src == 2 ? 10.0f : 0.0f); }
        if (alpha.isVisible()) { alL.set (gr); alR.set (gr); }
    }
    void paint (Graphics& g) override { paintPanel (g, *this); }
    void resized() override
    {
        power.setBounds (794, 10, 140, 34);
        model.setBounds (14, 10, 764, 34);
        opening = p.state.getRawParameterValue ("buffsOn")->load() > 0.5f ? 1.0f : 0.0f;
        arrange();
    }
    // Everything on this page at any point of the BUFFS opening (0 closed, 1 open).
    void arrange()
    {
        const float a = opening, scale = 1.0f - 0.26f * a;             // the hardware shrinks to make room
        for (auto* f : { &mu, &iron, &alpha })
        {
            f->setBounds (0, 0, 908, 400);
            f->setTransform (AffineTransform::scale (scale).translated ((948 - 908 * scale) / 2, 70.0f - 20.0f * a));
        }
        auto mixed = [a] (int closed, int open) { return roundToInt ((float) closed + a * (float) (open - closed)); };
        buffsButton.setBounds (20, mixed (540, 374), 170, 36);
        extras.setBounds (240, mixed (505, 344), 520, 94);
        const int drop = mixed (60, 0);
        for (auto* c : std::initializer_list<Component*> { &spark, &buffs })
        {
            c->setVisible (a > 0.01f);
            c->setAlpha (jlimit (0.0f, 1.0f, a * a * 1.02f));
        }
        spark.setBounds (12, 438 + drop, 924, 46);
        buffs.setBounds (12, 486 + drop, 924, 152);
    }
    float opening = 0;
    FadeIn fade;
    int chosen = -1;
    BrotherProcessor& p;
    ModelSwitch model; PowerButton power;
    VuMeter muL, muR, irL, irR, alL, alR;
    Faceplate mu, iron, alpha, extras, buffs;
    PowerButton buffsButton;
    SparkBar spark;
};

// ============================================================== limiter tab
struct LimPage : Component
{
    LimPage (BrotherProcessor& pr)
        : p (pr), model (pr.state, "limModel", { "Full", "Slam", "Future" }), power (pr.state, "limOn", "LIMITER ON"),
          full (pr.state), slam (pr.state), future (pr.state), extras (pr.state)
    {
        for (auto* f : { &full, &slam, &future }) addChildComponent (f);
        for (Component* c : std::initializer_list<Component*> { &model, &power, &extras }) addAndMakeVisible (c);

        // Full: big input on the left, big output on the right, touch screen in the middle.
        full.knob ("bmIn", "INPUT LEVEL", 0, 20, 170, 200);
        full.knob ("bmOut", "OUTPUT GAIN", 738, 20, 170, 200);
        full.add (&screen, 184, 0, 540, 210);
        screen.addAndMakeVisible (bmIn);  bmIn.setBounds (20, 20, 500, 24);
        screen.addAndMakeVisible (bmOut); bmOut.setBounds (20, 56, 500, 24);
        screen.addAndMakeVisible (bmGr);  bmGr.setBounds (20, 104, 500, 34);
        full.sw ("bmColor", "COLOR", { "OFF", "ODD A", "ODD B" }, 196, 214, 250);
        full.toggle ("bmClip", "CLIP", 470, 231, 110);
        full.knob ("bmDrive", "P1  COLOR DRIVE", 200, 285, 130, 110);
        full.knob ("bmTh", "THRESHOLD", 372, 265, 164, 134);
        full.knob ("bmRelease", "P2  RELEASE", 578, 285, 130, 110);

        // Slam: two needle meters, two LED ladders, ELOP section left of FET section.
        slam.add (&slL, 0, 0, 260, 140); slam.add (&slR, 648, 0, 260, 140);
        slam.add (&slOpto, 280, 30, 350, 22); slam.add (&slFet, 280, 64, 350, 22);
        slam.sw ("slVu", "VU SOURCE", { "GR", "I/P", "O/P" }, 370, 92, 170);
        slam.title ("- - - ELOP  OPTO - - -", 130, 146, 260); slam.title ("- - - FET - - -", 520, 146, 260);
        slam.knob ("slIn", "INPUT", 0, 165, 110, 140);    slam.knob ("slOut", "OUTPUT", 798, 165, 110, 140);
        slam.knob ("slElop", "THRESHOLD", 130, 165, 130, 140);
        slam.knob ("slRatio", "RATIO", 270, 165, 120, 140);
        slam.knob ("slFet", "THRESHOLD", 520, 165, 130, 140);
        slam.knob ("slRel", "RELEASE", 660, 165, 120, 140);
        slam.sw ("slSc", "SC HZ", { "FLAT", "100", "200" }, 150, 320, 220);
        slam.sw ("slAttack", "ATTACK", { "VF", "F", "M" }, 540, 320, 220);
        slam.knob ("slDrive", "TUBE DRIVE", 404, 190, 100, 130);

        // Future: faders, with the gain reduction tube in the middle.
        future.add (&oxIn, 98, 14, 30, 330); future.add (&oxGr, 494, 0, 150, 366); future.add (&oxOut, 870, 14, 30, 330);
        future.fader ("oxIn", "INPUT", 8, 0, 88, 350);
        future.fader ("oxTh", "THRESHOLD", 134, 0, 96, 350);
        future.fader ("oxAtt", "ATTACK", 234, 0, 84, 350);
        future.fader ("oxRel", "RELEASE", 320, 0, 84, 350);
        future.fader ("oxKnee", "SOFT KNEE", 406, 0, 84, 350);
        future.fader ("oxEnh", "ENHANCE", 654, 0, 96, 350);
        future.fader ("oxOut", "OUTPUT TRIM", 762, 0, 102, 350);
        future.toggle ("oxAuto", "AUTO GAIN", 254, 362, 230);

        extras.title ("CRUSH SAFETY", 0, 34, 150);
        extras.knob ("ceiling", "CEILING", 160, 0, 110, 96);
        extras.add (&peak, 290, 20, 340, 40);
        extras.title ("Clip protection stays on even when the limiter is off.", 290, 66, 340);
        peak.setJustificationType (Justification::centred);
        peak.setFont (FontOptions (24.0f, Font::bold));

        model.onChange = [this] (int m)
        {
            Faceplate* faces[] = { &full, &slam, &future };
            for (int n = 0; n < 3; ++n) faces[n]->setVisible (n == m);
            if (chosen >= 0 && chosen != m) fade.start (*faces[jlimit (0, 2, m)]);
            chosen = m;
        };
        model.attachment.sendInitialUpdate();
    }
    void refresh()
    {
        fade.tick();
        const float gr = p.live.lim, outNow = p.live.out, inNow = p.live.in;
        const float out = Decibels::gainToDecibels (outNow, -90.0f), in = Decibels::gainToDecibels (inNow, -90.0f);
        held = jmax (outNow, held * std::exp (-frameDt / 0.9f));
        peak.setText ("OUT PEAK  " + String (Decibels::gainToDecibels (held, -90.0f), 1) + " dBFS", dontSendNotification);
        if (full.isVisible()) { bmIn.set (in); bmOut.set (out); bmGr.set (gr); }
        if (slam.isVisible())
        {
            const int src = roundToInt (p.state.getRawParameterValue ("slVu")->load());
            const float level = (src == 1 ? in : out) - 6.0f;
            slL.set (gr, level, src); slR.set (gr, level, src);
            slOpto.set (p.live.opto); slFet.set (p.live.fet + jmax (0.0f, gr - p.live.opto - p.live.fet));
        }
        if (future.isVisible()) { oxIn.set (in); oxOut.set (out); oxGr.set (gr); }
    }
    void paint (Graphics& g) override { paintPanel (g, *this); }
    void resized() override
    {
        power.setBounds (774, 10, 160, 34);
        model.setBounds (14, 10, 744, 34);
        for (auto* f : { &full, &slam, &future }) f->setBounds (20, 74, 908, 400);
        extras.setBounds (20, 510, 908, 98);
    }

    struct Screen : Component
    {
        void paint (Graphics& g) override
        {
            g.setColour (Colour (0xff04070c)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8);
            g.setColour (themeOf (*this).accent.withAlpha (0.6f)); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 8, 2);
        }
    };

    BrotherProcessor& p;
    ModelSwitch model; PowerButton power;
    Screen screen;
    LedBar bmIn { "IN", -22, 0, 42, false }, bmOut { "OUT", -22, 0, 42, false }, bmGr { "GR", 0, 12.5f, 42, true };
    VuMeter slL, slR;
    LedBar slOpto { "OPTO", 0, 16, 16, true }, slFet { "FET", 0, 16, 16, true };
    LedBar oxIn { "IN", -36, 0, 36, false, true }, oxOut { "OUT", -36, 0, 36, false, true };
    GrTube oxGr;
    Label peak;
    Faceplate full, slam, future, extras;
    float held = 0;
    FadeIn fade;
    int chosen = -1;
};

// ============================================================== presets
// Starting points, written as "control=value". Anything not listed goes back to its default.
// compModel 0 Manly, 1 Thiccly, 2 Girthy.  limModel 0 Full, 1 Slam, 2 Future.  satStyle 0 Heat, 1 Analog, 2 Tube.
// bN=freq/gain/q[/type]   type 0 bell, 1 low shelf, 2 high shelf, 3 low cut, 4 high cut.
// "... Style" names are our own takes on a producer's sound, not their presets and not endorsed by them.
struct Preset { const char* folder; const char* name; const char* settings; };
static const Preset kPresets[] = {
    { "", "Default", "" },
    { "Rock", "Classic Rock Console",
      "compModel=0 muThresh=5.2 muAttack=4 muRecovery=2 drive=10 b0=28/0/0.7/3 b1=90/1/0.9 b2=350/-1/1 b3=3000/0.8/0.8 b4=12000/1/0.7/2 buffsOn=1 satStyle=1 sat=22 satColor=40 satHp=80 warmth=20 air=9 spark=15 dream=20 smooth=15 focus=50 limModel=1 slIn=2 slElop=23 slFet=9 slRel=6 slDrive=15" },
    { "Rock", "Modern Rock Wall",
      "compModel=1 irThresh=16 irAttack=3 irRelease=2 irSc=2 irTone=2 b0=30/0/0.7/3 b1=70/1.2/1 b2=400/-1.5/1.1 b3=2800/1/0.9 b4=10000/1.2/0.7/2 buffsOn=1 satStyle=0 sat=22 satColor=55 satHp=100 air=12 spark=35 dream=30 smooth=20 focus=50 limModel=0 bmIn=5 bmRelease=80" },
    { "Rock", "CLA Style Radio Rock",
      "compModel=1 irThresh=19 irAttack=2 irRelease=1 irSc=2 pump=60 b0=32/0/0.7/3 b1=100/1.5/0.9 b2=500/-1.2/1 b3=4000/1.5/0.8 b4=14000/2/0.7/2 buffsOn=1 satStyle=1 sat=26 satColor=60 satHp=110 air=18 spark=30 dream=25 smooth=20 focus=50 limModel=0 bmIn=6 bmRelease=60" },
    { "Rock", "Andy Wallace Style Big Room",
      "compModel=0 muThresh=5 muAttack=3 muRecovery=2 b0=30/0/0.7/3 b1=60/1/1 b2=250/-0.8/1 b3=1800/0.8/0.9 b4=8000/1/0.7/2 buffsOn=1 satStyle=1 sat=18 satColor=45 satHp=80 warmth=15 air=6 spark=20 dream=20 smooth=10 focus=50 limModel=0 bmIn=4 bmRelease=150" },
    { "Rock", "Dan Lancaster Style Arena",
      "compModel=2 alThresh=-17 alRatio=2 alAttack=30 alRelease=120 alScFreq=110 width=108 pump=55 b0=28/0/0.8/3 b1=55/1.2/1 b2=300/-1.5/1.1 b3=3200/1/1 b4=11000/1.8/0.7/2 buffsOn=1 satStyle=0 sat=20 satColor=58 satHp=120 air=15 spark=45 dream=35 smooth=25 focus=50 limModel=2 oxIn=6 oxAtt=0.4 oxRel=110 oxKnee=3 oxEnh=25" },
    { "Rock", "Garage and Fuzz",
      "compModel=0 muThresh=5 muAttack=6 muRecovery=3 b0=40/0/0.7/3 b1=120/1/1 b2=700/-0.8/1 b3=5000/-0.6/1 buffsOn=1 satStyle=2 sat=34 satColor=42 satHp=90 warmth=20 dream=20 smooth=25 focus=35 limModel=1 slIn=1 slElop=23 slFet=9 slRel=5 slDrive=30" },
    { "Metal", "Braunstein Style Holy Weight",
      "compModel=2 alThresh=-18 alRatio=3 alAttack=3 alRelease=100 alScFreq=100 alAutoR=1 b0=30/0/0.7/3 b1=47/1.2/1.2 b2=390/-1.8/1.3 b3=16000/2/0.7/2 buffsOn=1 satStyle=2 sat=14 satColor=48 satHp=120 spark=20 dream=30 smooth=25 focus=60 limModel=0 bmIn=5 bmRelease=60" },
    { "Metal", "Putney Style Heavy Glue",
      "compModel=1 irThresh=18 irAttack=3 irRelease=1 irSc=2 mix=100 b0=30/0/0.7/3 b1=80/1.5/1 b2=320/-1.8/1.2 b3=1600/0.8/0.9 b4=9000/1/0.7/2 buffsOn=1 satStyle=1 sat=24 satColor=48 satHp=110 warmth=10 spark=25 dream=40 smooth=30 focus=50 limModel=0 bmIn=6 bmRelease=55" },
    { "Metal", "Bogren Style Scandinavian",
      "compModel=0 muThresh=5 muAttack=3 muRecovery=2 width=106 b0=28/0/0.7/3 b1=65/1/1 b2=280/-1.2/1.1 b3=2200/0.6/0.9 b4=4500/-0.8/2 b5=12000/1.5/0.7/2 buffsOn=1 satStyle=1 sat=14 satColor=52 satHp=110 air=12 spark=20 dream=35 smooth=30 focus=60 limModel=2 oxIn=5 oxAtt=0.24 oxRel=180 oxKnee=3 oxEnh=20" },
    { "Metal", "Odeholm Style Thall Crush",
      "compModel=2 alThresh=-19 alRatio=3 alAttack=10 alRelease=60 alScFreq=140 alClipOn=1 alClip=-3 alAutoR=1 pump=62 b0=32/0/0.8/3 b1=50/1.5/1.2 b2=240/-2.2/1.3 b3=900/-1/1 b4=2500/1.2/1 b5=5500/-1/2.5 buffsOn=1 satStyle=0 sat=24 satColor=62 satHp=160 spark=30 dream=55 smooth=45 focus=70 limModel=0 bmIn=6 bmRelease=30 bmClip=1" },
    { "Metal", "Nolly Style Tight Djent",
      "compModel=2 alThresh=-16 alRatio=2 alAttack=30 alRelease=120 alScFreq=120 alAutoR=1 b0=32/0/0.8/3 b1=60/1/1.2 b2=250/-2/1.3 b3=800/-0.8/1 b4=2200/1/1 b5=4500/-1/2.5 b6=12000/1.5/0.7/2 buffsOn=1 satStyle=0 sat=16 satColor=60 satHp=150 air=9 spark=25 dream=45 smooth=35 focus=60 limModel=2 oxIn=6 oxAtt=0.48 oxRel=70 oxKnee=3 oxEnh=25" },
    { "Metal", "Thrash Attack",
      "compModel=2 alThresh=-15 alRatio=2.5 alAttack=20 alRelease=90 alScFreq=100 b0=35/0/0.7/3 b1=100/1/1 b2=450/-1/1 b3=3200/1/0.9 b4=6500/-0.8/2 buffsOn=1 satStyle=0 sat=22 satColor=62 satHp=130 dream=35 smooth=30 focus=50 limModel=0 bmIn=6 bmRelease=50" },
    { "Metal", "Death and Black",
      "compModel=1 irThresh=14 irAttack=3 irRelease=1 irSc=2 b0=30/0/0.7/3 b1=75/1/1 b2=300/-1.5/1.1 b3=3500/-1/1.5 b4=9000/-0.5/1 buffsOn=1 satStyle=2 sat=14 satColor=42 satHp=100 warmth=20 dream=45 smooth=45 focus=55 limModel=2 oxIn=4 oxAtt=0.08 oxRel=110 oxKnee=5 oxEnh=20" },
    { "Metal", "Classic Heavy Metal",
      "compModel=1 irThresh=17 irAttack=3 irRelease=2 irSc=2 b0=28/0/0.7/3 b1=80/1.5/1 b2=320/-1.5/1.2 b3=1500/0.6/0.9 b4=4200/-0.8/2 b5=11000/1.2/0.7/2 buffsOn=1 satStyle=1 sat=20 satColor=50 satHp=120 spark=15 dream=35 smooth=25 focus=50 limModel=0 bmIn=6 bmRelease=70" },
    { "Metal", "Doom and Sludge",
      "compModel=0 muThresh=5.2 muAttack=4 muRecovery=2 b0=26/0/0.7/3 b1=55/1.2/0.9 b2=400/-1.2/1 b3=3000/0.8/0.8 buffsOn=1 satStyle=2 sat=30 satColor=32 satHp=60 warmth=30 dream=30 smooth=20 focus=30 limModel=1 slIn=0 slElop=23 slFet=9 slRel=6 slDrive=30" },
    { "Hardcore and Punk", "Prenc Style Loud Core",
      "compModel=2 alThresh=-14 alRatio=2 alAttack=30 alRelease=80 alScFreq=120 alClipOn=1 alClip=-3 b0=30/0/0.8/3 b1=60/1/1.1 b2=300/-1.5/1.2 b3=10000/1/0.7/2 buffsOn=1 satStyle=0 sat=14 satColor=55 satHp=140 dream=35 smooth=30 focus=60 limModel=2 oxIn=6 oxAtt=0.56 oxRel=45 oxKnee=3 oxEnh=40" },
    { "Hardcore and Punk", "Metalcore Impact",
      "compModel=2 alThresh=-17 alRatio=2 alAttack=30 alRelease=100 alScFreq=110 alAutoR=1 b0=30/0/0.8/3 b1=55/1.5/1.1 b2=280/-1.8/1.2 b3=2500/0.8/1 b4=10000/1.5/0.7/2 buffsOn=1 satStyle=0 sat=20 satColor=58 satHp=130 air=12 spark=35 dream=40 smooth=30 focus=50 limModel=2 oxIn=6 oxAtt=0.56 oxRel=70 oxKnee=3 oxEnh=35" },
    { "Hardcore and Punk", "Beatdown Hardcore",
      "compModel=1 irThresh=18 irAttack=1 irRelease=0 irSc=2 irBias=1 pump=68 b0=35/0/0.7/3 b1=90/1.5/1 b2=400/-1/1 b3=1800/1/1 b4=5000/-0.6/2 buffsOn=1 satStyle=1 sat=32 satColor=45 satHp=90 dream=35 smooth=25 focus=50 limModel=1 slIn=2 slElop=22 slFet=8.5 slRel=4 slDrive=30" },
    { "Hardcore and Punk", "Post Hardcore Air",
      "compModel=0 muThresh=4.8 muAttack=4 muRecovery=3 b0=28/0/0.7/3 b1=80/1/1 b2=350/-1.2/1.1 b3=2800/0.6/0.9 b4=11000/1.5/0.7/2 buffsOn=1 satStyle=2 sat=18 satColor=55 satHp=100 air=15 spark=25 dream=30 smooth=25 focus=50 limModel=0 bmIn=5 bmRelease=90" },
    { "Hardcore and Punk", "Punk Raw",
      "compModel=1 irThresh=18 irAttack=1 irRelease=0 irSc=2 b0=40/0/0.7/3 b1=110/1/1 b2=500/-1/1 b3=2500/1.2/0.9 buffsOn=1 satStyle=0 sat=30 satColor=58 satHp=110 dream=25 smooth=20 focus=50 limModel=1 slIn=1 slElop=22 slFet=9 slRel=4 slDrive=25" },
    { "Hardcore and Punk", "Pop Punk Shine",
      "compModel=1 irThresh=17 irAttack=2 irRelease=1 irSc=2 b0=34/0/0.7/3 b1=90/1/1 b2=450/-1.2/1 b3=3500/1/0.9 b4=13000/2/0.7/2 buffsOn=1 satStyle=0 sat=18 satColor=62 satHp=120 air=21 spark=40 dream=30 smooth=25 focus=50 limModel=0 bmIn=6 bmRelease=60" },
    { "Electronic", "Nihil Young Style Melodic Techno",
      "compModel=1 irThresh=15 irAttack=3 irRelease=1 irSc=2 b0=25/0/0.7/3 b1=48/1/1.2 b2=250/-1/1.2 b3=12000/1/0.7/2 buffsOn=1 satStyle=1 sat=20 satColor=40 satHp=70 warmth=20 dream=30 smooth=30 focus=50 limModel=2 oxIn=6 oxAtt=0.24 oxRel=180 oxKnee=3 oxEnh=20" },
    { "Electronic", "Skrillex Style Slam Bass",
      "compModel=2 alThresh=-15 alRatio=2 alAttack=15 alRelease=70 alScFreq=160 alClipOn=1 alClip=-3 pump=65 b0=26/0/0.8/3 b1=45/1.5/1.2 b2=300/-1.8/1.2 b3=3500/-0.8/1.5 b4=12000/2/0.7/2 buffsOn=1 satStyle=0 sat=22 satColor=58 satHp=180 air=12 spark=45 dream=55 smooth=40 focus=65 limModel=0 bmIn=6 bmRelease=30 bmClip=1" },
    { "Electronic", "Noisia Style Surgical Neuro",
      "compModel=2 alThresh=-14 alRatio=2 alAttack=10 alRelease=60 alScFreq=200 b0=24/0/0.8/3 b1=55/0.8/1.3 b2=220/-1.2/1.6 b3=2800/-1/2.5 b4=7000/-0.6/2 b5=15000/1.2/0.7/2 buffsOn=1 satStyle=0 sat=12 satColor=55 satHp=200 dream=50 smooth=50 focus=85 limModel=2 oxIn=6 oxAtt=0.64 oxRel=45 oxKnee=3 oxEnh=20" },
    { "Electronic", "Fred Style Warm Club",
      "compModel=0 muThresh=5 muAttack=5 muRecovery=3 pump=66 b0=28/0/0.7/3 b1=70/1.2/0.9 b2=600/-0.8/0.9 b3=9000/-0.6/0.8/2 buffsOn=1 satStyle=2 sat=28 satColor=36 satHp=60 warmth=35 dream=20 smooth=20 focus=30 limModel=1 slIn=1 slElop=23 slFet=9 slRel=6 slDrive=25" },
    { "Electronic", "House Pump",
      "compModel=2 alThresh=-19 alRatio=3 alAttack=30 alRelease=220 alScFreq=30 alAutoR=0 width=112 pump=70 b0=25/0/0.7/3 b1=50/1.5/1 b2=300/-1/1 b3=12000/1.5/0.7/2 buffsOn=1 satStyle=1 sat=16 satColor=50 satHp=60 warmth=15 air=18 dream=25 smooth=15 focus=50 limModel=2 oxIn=6 oxAtt=0.08 oxRel=180 oxKnee=5 oxEnh=25" },
    { "Electronic", "Peak Time Techno",
      "compModel=1 irThresh=18 irAttack=3 irRelease=0 irSc=2 b0=25/0/0.7/3 b1=48/1.5/1.2 b2=250/-1.5/1.2 b3=8000/0.8/0.8/2 buffsOn=1 satStyle=0 sat=28 satColor=45 satHp=90 spark=20 dream=35 smooth=20 focus=50 limModel=1 slIn=2 slElop=23 slFet=9 slRel=4 slDrive=20" },
    { "Electronic", "Drum and Bass Loud",
      "compModel=2 alThresh=-15 alRatio=2 alAttack=15 alRelease=70 alScFreq=140 b0=28/0/0.8/3 b1=55/1/1 b2=200/-1.5/1.2 b3=10000/1.2/0.7/2 buffsOn=1 satStyle=0 sat=16 satColor=60 satHp=150 air=12 spark=30 dream=45 smooth=25 focus=50 limModel=2 oxIn=6 oxAtt=0.72 oxRel=45 oxKnee=3 oxEnh=26" },
    { "Electronic", "Dubstep Weapon",
      "compModel=2 alThresh=-14 alRatio=2 alAttack=25 alRelease=90 alScFreq=180 alClipOn=1 alClip=-2 b0=25/0/0.8/3 b1=42/1/1.2 b2=350/-1.5/1.2 b3=3000/-0.8/1.5 b4=11000/1.5/0.7/2 buffsOn=1 satStyle=0 sat=18 satColor=55 satHp=180 spark=20 dream=50 smooth=40 focus=60 limModel=0 bmIn=6 bmRelease=40 bmClip=1" },
    { "Hip Hop and Trap", "Mike Dean Style Analog Heat",
      "compModel=0 muThresh=5.2 muAttack=4 muRecovery=2 drive=30 b0=24/0/0.7/3 b1=45/1.2/1 b2=350/-1/1 b3=12000/1.2/0.7/2 buffsOn=1 satStyle=2 sat=32 satColor=40 satHp=60 warmth=30 air=9 spark=30 dream=25 smooth=20 focus=40 limModel=1 slIn=1 slElop=23 slFet=9 slRel=6 slDrive=30" },
    { "Hip Hop and Trap", "Metro Style Dark Trap",
      "compModel=2 alThresh=-15 alRatio=2 alAttack=40 alRelease=120 alScFreq=160 alClipOn=1 alClip=-2 b0=24/0/0.7/3 b1=42/1.5/1.1 b2=300/-1.2/1.1 b3=7000/-0.8/1 b4=14000/0.8/0.7/2 buffsOn=1 satStyle=1 sat=18 satColor=42 satHp=120 dream=40 smooth=30 focus=45 limModel=0 bmIn=6 bmRelease=70 bmClip=1" },
    { "Hip Hop and Trap", "808 Forward",
      "compModel=2 alThresh=-13 alRatio=1.6 alAttack=60 alRelease=160 alScFreq=200 b0=22/0/0.7/3 b1=40/2/1 b2=220/-1.5/1.2 b3=10000/1/0.7/2 buffsOn=1 satStyle=1 sat=20 satColor=35 satHp=20 warmth=35 dream=20 smooth=20 focus=50 limModel=2 oxIn=5 oxAtt=0.08 oxRel=300 oxKnee=5 oxEnh=15" },
    { "Hip Hop and Trap", "Boom Bap Tape",
      "compModel=1 irThresh=17 irAttack=4 irRelease=1 irSc=2 irTone=0 b0=30/0/0.7/3 b1=80/1.5/0.9 b2=500/-0.8/1 b3=8000/-0.8/0.8/2 buffsOn=1 satStyle=2 sat=36 satColor=34 satHp=50 warmth=30 dream=15 smooth=20 focus=30 limModel=1 slIn=0 slElop=24 slFet=9.5 slRel=5 slDrive=30" },
    { "Pop and Indie", "Serban Style Chart Pop",
      "compModel=2 alThresh=-16 alRatio=1.8 alAttack=30 alRelease=100 alScFreq=100 b0=28/0/0.7/3 b1=90/0.8/1 b2=300/-1/1.1 b3=3000/0.6/0.9 b4=12000/2/0.7/2 buffsOn=1 satStyle=1 sat=12 satColor=58 satHp=120 air=24 spark=45 dream=35 smooth=30 focus=55 limModel=0 bmIn=5 bmRelease=100" },
    { "Pop and Indie", "Antonoff Style Warm Retro",
      "compModel=0 muThresh=5.4 muAttack=4 muRecovery=2 b0=35/0/0.7/3 b1=150/0.8/0.9 b2=2500/-0.6/0.9 b3=9000/-0.5/0.7/2 buffsOn=1 satStyle=2 sat=28 satColor=36 satHp=70 warmth=20 dream=20 smooth=20 focus=30 limModel=1 slIn=0 slElop=23 slFet=9 slRel=7 slDrive=25" },
    { "Pop and Indie", "Hyperpop Overdrive",
      "compModel=2 alThresh=-18 alRatio=3 alAttack=5 alRelease=60 alScFreq=150 alClipOn=1 alClip=-4 pump=66 b0=30/0/0.8/3 b1=60/1.5/1 b2=400/-1.5/1 b3=4000/1/0.9 b4=14000/2.5/0.7/2 buffsOn=1 satStyle=0 sat=40 satColor=70 satHp=150 air=21 spark=60 dream=50 smooth=35 focus=60 limModel=0 bmIn=6 bmRelease=25 bmClip=1" },
    { "Pop and Indie", "Alt and Indie Open",
      "compModel=0 muThresh=5.5 muAttack=3 muRecovery=2 b0=25/0/0.7/3 b1=250/-1/0.9 b2=5000/0.8/0.8 buffsOn=1 satStyle=2 sat=20 satColor=45 satHp=60 warmth=30 air=12 dream=15 smooth=15 focus=50 limModel=2 oxIn=4 oxAtt=0.08 oxRel=180 oxKnee=5 oxEnh=10" },
    { "Tools", "Sparkle Polish Only",
      "compOn=0 buffsOn=1 sat=0 spark=65 limModel=0 bmIn=3 bmRelease=120" },
    { "Tools", "Gentle Glue",
      "compModel=0 muThresh=5.2 muAttack=3 muRecovery=2 pump=45 dream=15 smooth=10 focus=50 limModel=0 bmIn=2 bmRelease=150" },
    { "Tools", "Heavy Smooth Pump",
      "compModel=1 irThresh=22 irAttack=2 irRelease=2 irSc=2 pump=72 dream=20 smooth=15 focus=50 limModel=0 bmIn=4 bmRelease=120" },
    { "Tools", "Flat and Loud",
      "compModel=2 alThresh=-12 alRatio=1.6 alAttack=30 alRelease=100 alScFreq=100 pump=25 dream=30 smooth=25 focus=50 limModel=2 oxIn=8 oxAtt=0.4 oxRel=110 oxKnee=3 oxEnh=35" },
    { "Tools", "Parallel Smash",
      "compModel=1 irThresh=30 irAttack=0 irRelease=0 irSc=2 mix=40 irOut=9 dream=20 smooth=20 focus=50 limModel=0 bmIn=4 bmRelease=80" },
    { "Tools", "Harshness Tamer",
      "compOn=0 dream=60 smooth=55 focus=70 limModel=0 bmIn=2 bmRelease=120" },
};

static void applyPreset (APVTS& state, int index)
{
    if (! isPositiveAndBelow (index, numElementsInArray (kPresets))) return;
    auto put = [&] (const String& id, float value)
    {
        if (auto* p = state.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
        else jassertfalse;
    };
    for (auto* base : state.processor.getParameters())
        if (auto* p = dynamic_cast<RangedAudioParameter*> (base))
        { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    if (index > 0) { put ("bmTh", 0); put ("oxTh", 0); }        // presets set their own drive; only Default starts pulled down
    for (auto& token : StringArray::fromTokens (kPresets[index].settings, " ", ""))
    {
        if (token.isEmpty()) continue;
        const auto key = token.upToFirstOccurrenceOf ("=", false, false), value = token.fromFirstOccurrenceOf ("=", false, false);
        if (value.containsChar ('/'))
        {
            const int b = key.substring (1).getIntValue();
            const auto v = StringArray::fromTokens (value, "/", "");
            put (bandId (b, "freq"), v[0].getFloatValue()); put (bandId (b, "gain"), v[1].getFloatValue());
            put (bandId (b, "q"), v[2].getFloatValue());    put (bandId (b, "type"), v[3].getFloatValue());
            put (bandId (b, "on"), 1);
        }
        else put (key, value.getFloatValue());
    }
    state.state.setProperty ("presetName", kPresets[index].name, nullptr);
}

// ============================================================== loudness strip
struct LoudnessMeter : Component
{
    LoudnessMeter (BrotherProcessor& pr) : p (pr) {}
    void refresh()
    {
        const float m = p.lufsM.load(), peakNow = Decibels::gainToDecibels (p.live.out, -90.0f);
        const float oldL = barL, oldP = barP, oldHold = hold;
        barL = follow (barL, jmax (m, -60.0f), 0.015f, 0.12f);
        barP = follow (barP, peakNow, 0.009f, 0.16f);
        if (peakNow >= hold) { hold = peakNow; holdFor = 1.2f; }
        else if ((holdFor -= frameDt) <= 0) hold = jmax (barP, hold - 20.0f * frameDt);
        bool numbers = false;
        if ((textFor -= frameDt) <= 0)                        // numbers change ten times a second so they can be read
        {
            textFor = 0.1f;
            const std::array<float, 5> now { m, p.lufsS.load(), p.lufsI.load(), p.peakHold.load(), p.rms.load() };
            for (size_t i = 0; i < now.size(); ++i) numbers = numbers || std::abs (now[i] - values[i]) > 0.049f;
            if (numbers) values = now;
        }
        if (numbers) repaint();
        else if (std::abs (barL - oldL) > 0.03f || std::abs (barP - oldP) > 0.03f || std::abs (hold - oldHold) > 0.03f)
            repaint (0, 28, getWidth(), 300);
    }
    void mouseDown (const MouseEvent&) override { p.resetLoudness = true; textFor = 0; }
    static float frac (float db) { return jlimit (0.0f, 1.0f, (db + 36.0f) / 36.0f); }
    void paint (Graphics& g) override
    {
        paintPanel (g, *this);
        const auto& t = kHollywood;                           // the same colour ramp in red and dark mode
        auto r = getLocalBounds().reduced (8);
        g.setColour (t.accent); g.setFont (FontOptions (14.0f, Font::bold));
        g.drawText ("LOUDNESS", r.removeFromTop (20), Justification::centred);
        auto area = r.removeFromTop (300).reduced (6, 8).toFloat();
        auto names = area.removeFromBottom (13);
        const auto scale = area.removeFromLeft (20);
        g.setFont (FontOptions (9.0f, Font::bold));
        for (int db = 0; db >= -36; db -= 6)
        {
            const float y = area.getBottom() - area.getHeight() * frac ((float) db);
            g.setColour (Colours::white.withAlpha (0.4f));
            g.drawText (String (db), Rectangle<float> (scale.getX() - 2, y - 6, 19, 12), Justification::centredRight);
        }
        const ColourGradient ramp (t.accent, 0, area.getBottom(), Colour (0xffff2a2a), 0, area.getY(), false);
        const float levels[] = { barL, barP };
        const char* titles[] = { "LUFS", "PEAK" };
        for (int b = 0; b < 2; ++b)
        {
            const auto bar = Rectangle<float> (area.getX() + 6 + b * 33.0f, area.getY(), 27, area.getHeight());
            g.setColour (Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (bar, 4);
            const float top = bar.getBottom() - bar.getHeight() * frac (levels[b]);
            g.setGradientFill (ramp);
            for (float y = bar.getBottom() - 4; y >= top - 0.5f; y -= 5.0f)          // fine LED segments
                g.fillRect (bar.getX() + 2, y, bar.getWidth() - 4, 3.6f);
            g.setColour (Colours::white.withAlpha (0.7f));
            g.drawText (titles[b], Rectangle<float> (bar.getX() - 4, names.getY(), 35, 13), Justification::centred);
        }
        g.setColour (Colours::white);
        g.fillRect (area.getX() + 39, area.getBottom() - area.getHeight() * frac (hold) - 1, 27.0f, 2.0f);
        const char* labels[] = { "MOMENTARY", "SHORT", "INTEGRATED", "PEAK dBFS", "RMS dB" };
        for (int i = 0; i < 5; ++i)
        {
            g.setColour (Colours::white.withAlpha (0.55f)); g.setFont (FontOptions (10.0f, Font::bold));
            g.drawText (labels[i], r.removeFromTop (13), Justification::centred);
            g.setColour (i == 2 ? t.accent : Colours::white); g.setFont (FontOptions (20.0f, Font::bold));
            g.drawText (values[(size_t) i] <= -59.9f && i < 3 ? String ("--") : values[(size_t) i] <= -99 ? String ("--") : String (values[(size_t) i], 1), r.removeFromTop (27), Justification::centred);
        }
        g.setColour (Colours::white.withAlpha (0.45f)); g.setFont (FontOptions (10.0f));
        g.drawText ("click to reset", r.removeFromBottom (14), Justification::centred);
    }
    BrotherProcessor& p;
    std::array<float, 5> values { -100, -100, -100, -100, -100 };
    float barL = -60, barP = -90, hold = -90, holdFor = 0, textFor = 0;
};

// The picture of the old look, fading away over the new one when MODE changes.
struct Fader : Component
{
    Fader() { setInterceptsMouseClicks (false, false); }
    void paint (Graphics& g) override { g.setOpacity (jlimit (0.0f, 1.0f, left)); g.drawImage (shot, getLocalBounds().toFloat()); }
    Image shot;
    float left = 0;
};

// Steps the glide and glow of every knob and button that is on screen.
static void animate (Component& c)
{
    if (! c.isVisible()) return;
    if (auto* k = dynamic_cast<Knob*> (&c)) k->motion.tick (k->slider);
    else if (auto* b = dynamic_cast<TextButton*> (&c))
    {
        auto& props = b->getProperties();
        const float on = b->getToggleState() ? 1.0f : 0.0f, over = b->isOver() ? 1.0f : 0.0f;
        const float lit = (float) props.getWithDefault ("lit", on), hover = (float) props.getWithDefault ("hover", over);
        auto ease = [] (float v, float to) { const float n = follow (v, to, 0.03f, 0.055f); return std::abs (n - to) < 0.01f ? to : n; };
        const float lit2 = ease (lit, on), hover2 = ease (hover, over);
        const bool first = ! props.contains ("lit");
        props.set ("lit", lit2); props.set ("hover", hover2);
        if (first || lit2 != lit || hover2 != hover) b->repaint();
    }
    for (auto* child : c.getChildren()) animate (*child);
}

// ============================================================== main view (drawn at 1100x884, scaled by the editor)
class MainView : public Component
{
public:
    MainView (BrotherProcessor& pr) : p (pr), comp (pr), eq (pr), lim (pr), loudness (pr)
    {
        addAndMakeVisible (loudness);
        {   // one folder per style
            auto& menu = *presets.getRootMenu();
            menu.addItem (1, kPresets[0].name);
            PopupMenu folder;
            int chosen = 0;
            const String last = p.state.state.getProperty ("presetName", "");
            for (int i = 0; i < numElementsInArray (kPresets); ++i)
            {
                if (last == kPresets[i].name) chosen = i + 1;
                if (i == 0) continue;
                folder.addItem (i + 1, kPresets[i].name);
                if (i + 1 == numElementsInArray (kPresets) || String (kPresets[i + 1].folder) != kPresets[i].folder)
                { menu.addSubMenu (kPresets[i].folder, folder); folder.clear(); }
            }
            presets.setTextWhenNothingSelected ("PRESETS");
            presets.setSelectedId (chosen, dontSendNotification);
        }
        presets.onChange = [this] { applyPreset (p.state, presets.getSelectedId() - 1); };
        addAndMakeVisible (presets);
        dream.setSliderStyle (Slider::LinearHorizontal);
        dream.setTextBoxStyle (Slider::TextBoxRight, false, 60, 22);
        dreamAttach = std::make_unique<APVTS::SliderAttachment> (p.state, "dream", dream);
        dream.setDoubleClickReturnValue (true, 0.0);
        dream.setRepaintsOnMouseActivity (true);
        dream.onDragStart = [this] { dreamMotion.held = true; };
        dream.onDragEnd   = [this] { dreamMotion.held = false; };
        addAndMakeVisible (dream);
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
        theme.setButtonText ("MODE A");
        theme.onClick = [this] { p.state.state.setProperty ("dark", theme.getToggleState(), nullptr); applyTheme(); };
        addAndMakeVisible (theme);
        addChildComponent (fader);
        setSize (1100, 884);
        showTab (0);
        sync = VBlankAttachment (this, [this] (double seconds) { frame (seconds); });
    }

    // The new page fades in on top of the old one, so there is never a blank flash.
    void showTab (int i)
    {
        Component* pages[] = { &comp, &eq, &lim };
        for (int n = 0; n < 3; ++n) tabs[n].setToggleState (n == i, dontSendNotification);
        if (i == tab) return;
        pageFade.finish();
        for (int n = 0; n < 3; ++n) if (n != tab) pages[n]->setVisible (false);
        pages[i]->setVisible (true);
        if (tab >= 0) { pages[i]->toFront (false); pageFade.start (*pages[i]); fader.toFront (false); }
        tab = i;
    }

    void paint (Graphics& g) override
    {
        const bool dark = themeOf (*this).dark;
        const float scale = jlimit (0.5f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        lastScale = scale;
        Skin& skin = skins[dark ? 1 : 0];
        if (skin.back.isNull()) build (dark, scale);
        else if (std::abs (scale - skin.scale) > 0.005f && std::abs (scale - pending) > 0.005f)
        { pending = scale; settle = 0.15f; }                   // redraw sharp once the resizing stops

        g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
        g.drawImage (skin.back, getLocalBounds().toFloat());

        // Plasma: three groups breathe at their own pace and flash when they strike. Kept off the panels.
        {
            Graphics::ScopedSaveState state (g);
            g.excludeClipRegion (comp.getBounds());
            g.excludeClipRegion (loudness.getBounds());
            if (g.isClipEmpty()) return;
            const double seconds = Time::getMillisecondCounterHiRes() * 0.001;
            for (int i = 0; i < kGroups; ++i)
            {
                const float breath = 0.5f + 0.5f * (float) std::sin (MathConstants<double>::twoPi * seconds / (2.6 + 0.5 * i) + 2.1 * i);
                const float glow = jmin (1.0f, 0.12f + 0.30f * breath + 0.75f * strike[i] * flicker (seconds, i));
                for (int r = 0; r < 3; ++r)
                {
                    if (! g.clipRegionIntersects (region (r))) continue;
                    g.setOpacity (glow);
                    g.drawImage (skin.plasma[i][shape[i]][r], region (r).toFloat());
                }
            }
            g.setOpacity (1.0f);
            g.drawImage (skin.logo, { 550.0f - kLogoWide / 2, 2, kLogoWide, kLogoWide * (float) skin.logo.getHeight() / (float) skin.logo.getWidth() }, RectanglePlacement::stretchToFit);
        }
        drawDreamcatcher (g);
    }

    // Dreamcatcher name and its two live reduction readouts.
    void drawDreamcatcher (Graphics& g)
    {
        const auto& t = themeOf (*this);
        if (auto* l = dynamic_cast<BrotherLook*> (&getLookAndFeel()))
            drawNeon (g, t, l->lettering, "DREAMCATCHER", { 24, 154, 210, 34 }, 23);
        const float values[] = { dreamLow, dreamHigh };
        const char* names[] = { "LOWS", "HIGHS" };
        for (int i = 0; i < 2; ++i)
        {
            const Rectangle<float> r (854.0f + i * 116, 158, 108, 26);
            if (! g.clipRegionIntersects (r.toNearestInt())) continue;
            g.setColour (t.ink.withAlpha (0.9f)); g.fillRoundedRectangle (r, 8);
            g.setColour (t.glow.withAlpha (jlimit (0.0f, 0.9f, values[i] / 8.0f))); g.fillRoundedRectangle (r, 8);
            g.setColour (Colours::white); g.setFont (FontOptions (12.0f, Font::bold));
            g.drawText (String (names[i]) + "  -" + String (values[i], 1) + " dB", r, Justification::centred);
        }
    }

    void applyTheme()
    {
        const bool dark = p.state.state.getProperty ("dark", false);
        auto* l = dynamic_cast<BrotherLook*> (&getLookAndFeel());
        const bool change = l != nullptr && l->theme.dark != dark;
        if (change && isShowing() && lastScale > 0)          // keep a picture of the old look to fade from
        {
            fader.shot = createComponentSnapshot (getLocalBounds(), true, lastScale);
            fader.left = 1.0f; fader.setVisible (true); fader.toFront (false);
        }
        theme.setToggleState (dark, dontSendNotification);
        theme.setButtonText (dark ? "MODE B" : "MODE A");
        if (change)
        {
            l->setTheme (dark);
            if (auto* parent = getParentComponent()) parent->sendLookAndFeelChange();
            repaint();
        }
    }

    void resized() override
    {
        presets.setBounds (16, 36, 210, 32);
        theme.setBounds (getWidth() - 112, 36, 96, 32);
        dream.setBounds (240, 156, 600, 30);
        for (int i = 0; i < 3; ++i) tabs[i].setBounds (230 + i * 214, 192, 206, 36);
        comp.setBounds (14, 234, 948, 642); eq.setBounds (14, 234, 948, 642); lim.setBounds (14, 234, 948, 642);
        loudness.setBounds (970, 234, 116, 642);
        fader.setBounds (getLocalBounds());
    }

    // The artwork and lightning are drawn once per MODE into images at the screen's real resolution,
    // so animation never redraws them and they stay sharp at any window size.
    static Rectangle<int> region (int r)
    { return r == 0 ? Rectangle<int> (0, 0, 1100, 234) : r == 1 ? Rectangle<int> (0, 234, 14, 650) : Rectangle<int> (1086, 234, 14, 650); }

    void build (bool dark, float scale)
    {
        Skin& skin = skins[dark ? 1 : 0];
        const Theme& t = dark ? kHollywood : kHulk;
        const float W = 1100, H = 884;
        skin.scale = scale;
        if (logo.isNull()) logo = ImageFileFormat::loadFrom (BinaryData::logo_png, BinaryData::logo_pngSize);
        {   // shrink in halves first: one big jump leaves jagged edges
            const int want = jmax (1, roundToInt (kLogoWide * scale));
            Image small = logo;
            while (small.getWidth() >= want * 2)
                small = small.rescaled (small.getWidth() / 2, small.getHeight() / 2, Graphics::highResamplingQuality);
            skin.logo = small.rescaled (want, jmax (1, roundToInt ((float) want * (float) logo.getHeight() / (float) logo.getWidth())), Graphics::highResamplingQuality);
        }
        const Image art = dark ? ImageFileFormat::loadFrom (BinaryData::bg_dark_jpg, BinaryData::bg_dark_jpgSize)
                               : ImageFileFormat::loadFrom (BinaryData::bg_red_jpg, BinaryData::bg_red_jpgSize);
        skin.back = Image (Image::RGB, roundToInt (W * scale), roundToInt (H * scale), true);
        {
            Graphics g (skin.back);
            g.addTransform (AffineTransform::scale (skin.back.getWidth() / W, skin.back.getHeight() / H));
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.drawImage (art, { 0, 0, W, H }, RectanglePlacement::fillDestination);
            g.setGradientFill (ColourGradient (Colours::black.withAlpha (dark ? 0.20f : 0.0f), 0, 0,
                                               Colours::black.withAlpha (dark ? 0.40f : 0.20f), 0, H, false));
            g.fillAll();
            // a pool of shadow with a rim of colour behind the logo, so it stands out from the city in both modes
            g.addTransform (AffineTransform::scale (1.0f, 0.34f, 550.0f, 78.0f));
            const Rectangle<float> pool (230.0f, -242.0f, 640.0f, 640.0f);
            ColourGradient halo (t.glow.withAlpha (0.0f), 550, 78, t.glow.withAlpha (0.0f), 870, 78, true);
            halo.addColour (0.45, t.glow.withAlpha (dark ? 0.20f : 0.10f));
            halo.addColour (0.72, t.glow.withAlpha (dark ? 0.26f : 0.16f));
            g.setGradientFill (halo); g.fillEllipse (pool);
            ColourGradient shade (Colours::black.withAlpha (dark ? 0.82f : 0.80f), 550, 78, Colours::transparentBlack, 830, 78, true);
            shade.addColour (0.55, Colours::black.withAlpha (dark ? 0.66f : 0.64f));
            g.setGradientFill (shade); g.fillEllipse (pool);
        }
        for (int group = 0; group < kGroups; ++group)
            for (int variant = 0; variant < 2; ++variant)             // a strike changes to the other shape
                for (int r = 0; r < 3; ++r)
                {
                    const auto area = region (r);
                    auto& image = skin.plasma[group][variant][r];
                    image = Image (Image::ARGB, roundToInt ((float) area.getWidth() * scale), roundToInt ((float) area.getHeight() * scale), true);
                    Graphics f (image);
                    f.addTransform (AffineTransform::translation ((float) -area.getX(), (float) -area.getY()).scaled (scale));
                    drawLightning (f, t, group, variant);
                }
    }

    static void drawLightning (Graphics& f, const Theme& t, int group, int variant)
    {
        const Point<float> core (550, 76);
        const Point<float> glass[] = { { 6, 14 }, { 4, 214 }, { 300, 2 }, { 800, 2 }, { 1095, 24 }, { 1097, 209 }, { 3, 474 }, { 1097, 514 } };
        int n = 0;
        for (auto end : glass)
        {
            if (n++ % kGroups != group) continue;
            const float phase = (float) n * 2.17f + (float) variant * 2.6f;
            const auto touch = end.translated (14.0f * std::sin (phase), 10.0f * std::cos (phase * 1.3f));
            const float length = core.getDistanceFrom (touch);
            const auto main = filament (core, touch, 12.0f + length * 0.05f, phase);
            drawFilament (f, t, main, n % 2 == 0 ? 2.3f : 1.7f, 0.95f);
            for (int fork = 0; fork < 2; ++fork)
            {
                const float p1 = phase + 1.9f * (float) fork;
                const auto from = main.getPointAlongPath (main.getLength() * (0.35f + 0.3f * (float) fork + 0.1f * std::sin (p1)));
                const auto stray = from + (touch - core) * 0.18f + Point<float> (34.0f * std::cos (p1), 30.0f * std::sin (p1));
                drawFilament (f, t, filament (from, stray, 9.0f, p1 * 1.4f), 0.9f, 0.6f);
            }
            drawSpark (f, t, touch, 18.0f, 0.9f);
        }
        if (group == 0) drawSpark (f, t, core, 70.0f, 0.6f);
    }

    // One step per screen refresh. Screens up to 90 Hz run at their full rate; faster ones at an even fraction.
    void frame (double seconds)
    {
        const double passed = seconds - lastSeconds;
        if (passed >= 0 && passed < 0.0105) return;
        lastSeconds = seconds;
        frameDt = (float) jlimit (0.001, 0.1, passed);
        if (! isShowing()) return;                              // no drawing work while the window is hidden
        applyTheme();                                           // also picks up a theme restored with a project
        const auto blocks = p.blocks.load (std::memory_order_acquire);
        if (blocks != lastBlocks)                                // new audio since the last frame
        {
            lastBlocks = blocks; quiet = 0;
            p.live = { p.compGr.exchange (0), p.limGr.exchange (0), p.optoGr.exchange (0), p.fetGr.exchange (0),
                       p.inPeak.exchange (0), p.outPeak.exchange (0) };
        }
        else if ((quiet += frameDt) > 0.2f) p.live = {};          // transport stopped: let the meters fall

        // lightning
        const double now = Time::getMillisecondCounterHiRes() * 0.001;
        for (int i = 0; i < kGroups; ++i)
        {
            strike[i] *= std::exp (-frameDt / 0.19f);
            if (again[i] > 0 && now >= again[i]) { strike[i] = 0.65f; again[i] = 0; }         // the flicker after a strike
            else if (now >= next[i] && now - lastStrike > 0.7)                                // never a rapid strobe
            {
                strike[i] = 0.75f + 0.25f * rng.nextFloat();
                shape[i] ^= 1;
                again[i] = rng.nextInt (3) == 0 ? now + 0.13 : 0;
                next[i] = now + 0.6 + 2.6 * std::pow (rng.nextFloat(), 2.0f);
                lastStrike = now;
            }
        }
        // every frame while a bolt is flashing; half as often for the slow breathing in between
        if ((lightning += frameDt) >= (strike[0] + strike[1] + strike[2] > 0.12f ? 0.0f : 1.0f / 30.0f))
        {
            lightning = 0;
            repaint (0, 0, getWidth(), 234);
            repaint (0, 234, 14, getHeight() - 234);
            repaint (getWidth() - 14, 234, 14, getHeight() - 234);
        }

        if (fader.isVisible())
        {
            fader.left -= frameDt / 0.18f;
            if (fader.left <= 0) { fader.setVisible (false); fader.shot = {}; }
            else fader.repaint();
        }
        if (settle > 0 && (settle -= frameDt) <= 0)             // the window stopped resizing
        {
            const bool dark = themeOf (*this).dark;
            build (dark, pending); skins[dark ? 0 : 1] = {}; prepare = 0.8f;
            repaint();
        }
        else if (settle <= 0 && prepare > 0 && (prepare -= frameDt) <= 0 && lastScale > 0)
        {   // have the other MODE ready, so the first switch is instant too
            const bool other = ! themeOf (*this).dark;
            if (skins[other ? 1 : 0].back.isNull()) build (other, lastScale);
        }

        Component* pages[] = { &comp, &eq, &lim };
        if (pageFade.tick())
            for (int n = 0; n < 3; ++n) pages[n]->setVisible (n == tab);
        dreamMotion.tick (dream);
        animate (*this);
        loudness.refresh();
        const float lo = p.dreamLo.load(), hi = p.dreamHi.load();
        const float showLo = follow (dreamLow, lo, 0.012f, 0.09f), showHi = follow (dreamHigh, hi, 0.012f, 0.09f);
        if (std::abs (showLo - dreamLow) > 0.01f || std::abs (showHi - dreamHigh) > 0.01f)
        { dreamLow = showLo; dreamHigh = showHi; repaint (850, 154, 240, 34); }
        if (tab == 1) eq.analyzer.update();
        if (tab == 0) comp.refresh();
        if (tab == 2) lim.refresh();
    }

    BrotherProcessor& p;
    static constexpr int kGroups = 3;
    static constexpr float kLogoWide = 430.0f;
    struct Skin { Image back, logo, plasma[kGroups][2][3]; float scale = 0; };
    Skin skins[2];
    Image logo;
    Fader fader;
    FadeIn pageFade;
    Motion dreamMotion;
    int tab = -1;
    float lastScale = 0, pending = 0, settle = 0, prepare = 0.8f;
    float strike[kGroups] {};
    double next[kGroups] {}, again[kGroups] {}, lastStrike = 0;
    int shape[kGroups] {};
    Random rng;
    double lastSeconds = 0;
    float quiet = 0, lightning = 0;
    uint32 lastBlocks = 0;
    TextButton theme;
    TextButton tabs[3];
    CompPage comp; EqPage eq; LimPage lim;
    LoudnessMeter loudness;
    ComboBox presets;
    Slider dream;
    std::unique_ptr<APVTS::SliderAttachment> dreamAttach;
    float dreamLow = 0, dreamHigh = 0;
    VBlankAttachment sync;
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
        setResizeLimits (770, 619, 1650, 1326);
        getConstrainer()->setFixedAspectRatio (1100.0 / 884.0);
        setSize (1100, 884);
    }
    ~BrotherEditor() override { setLookAndFeel (nullptr); }
    void resized() override { view.setTransform (AffineTransform::scale (getWidth() / 1100.0f)); }

private:
    BrotherLook look;
    MainView view;
};

AudioProcessorEditor* BrotherProcessor::createEditor() { return new BrotherEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BrotherProcessor(); }
