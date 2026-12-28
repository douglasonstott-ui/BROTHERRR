// Brother - plugin wrapper and interface.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <BinaryData.h>
#include "Engine.h"

using namespace juce;
using APVTS = AudioProcessorValueTreeState;


static String bandId (int b, const char* what) { return "b" + String (b) + what; }

namespace P { enum Id { dream, eqPos, buffsOn, satStyle, satMix, laLook, sat, satColor, satHp, warmth, air, compOn, compModel, drive, mix, width, muIn, muThresh, muAttack, muRecovery, muOut, muMode, muHp, irIn, irOut, irThresh, irBias, irAttack, irRelease, irRect, irSc, irTone, alThresh, alAttack, alRelease, alRatio, alGain, alScFreq, alNvGain, alNvFreq, alClip, alFf, alAutoA, alAutoR, alXfmr, alClipOn, alNvOn, limOn, limModel, ceiling, bmIn, bmOut, bmRelease, bmColor, bmDrive, bmClip, slIn, slOut, slElop, slRatio, slSc, slFet, slAttack, slRel, slDrive, slVu, laIn, laInTrim, laRel, laOut, laOutTrim, laTrans, laXfmr, laWidth, laWidthOn, laBypass, irVu, tilt, smooth, focus, count }; }
static const char* const kIds[P::count] = { "dream", "eqPos", "buffsOn", "satStyle", "satMix", "laLook", "sat", "satColor", "satHp", "warmth", "air", "compOn", "compModel", "drive", "mix", "width", "muIn", "muThresh", "muAttack", "muRecovery", "muOut", "muMode", "muHp", "irIn", "irOut", "irThresh", "irBias", "irAttack", "irRelease", "irRect", "irSc", "irTone", "alThresh", "alAttack", "alRelease", "alRatio", "alGain", "alScFreq", "alNvGain", "alNvFreq", "alClip", "alFf", "alAutoA", "alAutoR", "alXfmr", "alClipOn", "alNvOn", "limOn", "limModel", "ceiling", "bmIn", "bmOut", "bmRelease", "bmColor", "bmDrive", "bmClip", "slIn", "slOut", "slElop", "slRatio", "slSc", "slFet", "slAttack", "slRel", "slDrive", "slVu", "laIn", "laInTrim", "laRel", "laOut", "laOutTrim", "laTrans", "laXfmr", "laWidth", "laWidthOn", "laBypass", "irVu", "tilt", "smooth", "focus" };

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
    choice ("compModel", "Comp Model", { "Manly", "Thicc", "Girth" }, 0);
    num ("drive", "Drive", 0.0f, 100.0f, 20.0f, 0, 1.0f, "%");
    num ("mix", "Mix", 0.0f, 100.0f, 100.0f, 0, 1.0f, "%");
    num ("width", "Width", 0.0f, 150.0f, 100.0f, 0, 1.0f, "%");
    choice ("muIn", "Manly Input", { "-8", "-4", "-2", "-1", "0", "+1", "+2", "+4", "+8" }, 4);
    num ("muThresh", "Manly Threshold", 0.0f, 10.0f, 5.0f, 0, 0.1f, "");
    num ("muAttack", "Manly Attack", 0.0f, 10.0f, 5.0f, 0, 0.1f, "");
    choice ("muRecovery", "Manly Recovery", { "8 s", "4 s", "0.6 s", "0.4 s", "0.2 s" }, 2);
    num ("muOut", "Manly Output", -12.0f, 12.0f, 0.0f, 0, 0.1f, "dB");
    choice ("muMode", "Manly Mode", { "COMPRESS", "LIMIT" }, 0);
    choice ("muHp", "Manly HP SC", { "OUT", "IN" }, 1);
    choice ("irIn", "Thicc Input", { "-12 dB", "-10 dB", "-8 dB", "-6 dB", "-4 dB", "-2 dB", "0 dB", "+2 dB", "+4 dB", "+6 dB", "+8 dB", "+10 dB", "+12 dB" }, 6);
    choice ("irOut", "Thicc Output", { "-12 dB", "-10 dB", "-8 dB", "-6 dB", "-4 dB", "-2 dB", "0 dB", "+2 dB", "+4 dB", "+6 dB", "+8 dB", "+10 dB", "+12 dB" }, 6);
    num ("irThresh", "Thicc Threshold", 0.0f, 40.0f, 18.0f, 0, 1.0f, "");
    choice ("irBias", "Thicc Tube Bias", { "LOW", "MID", "HIGH" }, 0);
    choice ("irAttack", "Thicc Attack", { "1 Fast", "2", "3", "4", "5", "6 Slow" }, 2);
    choice ("irRelease", "Thicc Release", { "1 Fast", "2", "3", "4", "5", "6 Slow" }, 2);
    choice ("irRect", "Thicc Rectifier", { "1mF Ge", "2mF Ge", "3.3mF LED", "330nF Si", "220nF Ge", "100nF Ge/Si" }, 3);
    choice ("irSc", "Thicc SC EQ", { "OFF", "EQ1 LP", "EQ2 HP", "EQ3 BP", "EQ4" }, 0);
    choice ("irTone", "Thicc Tone", { "TAPE ROLL", "BYPASS", "AIRBASS" }, 1);
    num ("alThresh", "Girth Threshold", -40.0f, 0.0f, -18.0f, 0, 0.1f, "dB");
    num ("alAttack", "Girth Attack", 0.1f, 130.0f, 20.0f, 20, 0.1f, "ms");
    num ("alRelease", "Girth Release", 20.0f, 1500.0f, 250.0f, 300, 1.0f, "ms");
    num ("alRatio", "Girth Ratio", 1.1f, 10.0f, 2.0f, 3, 0.1f, ": 1");
    num ("alGain", "Girth Gain", -6.0f, 18.0f, 0.0f, 0, 0.1f, "dB");
    num ("alScFreq", "Girth SC Freq", 20.0f, 500.0f, 80.0f, 100, 1.0f, "Hz");
    num ("alNvGain", "Girth Niveau Gain", -4.0f, 4.0f, 0.0f, 0, 0.1f, "dB");
    num ("alNvFreq", "Girth Niveau Freq", 100.0f, 5000.0f, 700.0f, 700, 1.0f, "Hz");
    num ("alClip", "Girth Soft Clip", -12.0f, 0.0f, 0.0f, 0, 0.1f, "dB");
    flag ("alFf", "Girth Feed Forward", false);
    flag ("alAutoA", "Girth Auto Fast Attack", false);
    flag ("alAutoR", "Girth Auto Fast Release", true);
    flag ("alXfmr", "Girth Transformer", false);
    flag ("alClipOn", "Girth Soft Clip On", false);
    flag ("alNvOn", "Girth Niveau On", false);
    flag ("limOn", "Limiter On", true);
    choice ("limModel", "Limiter Model", { "Full", "Slam", "Future" }, 0);
    num ("ceiling", "Ceiling", -6.0f, -0.6f, -1.0f, 0, 0.1f, "dB");
    num ("bmIn", "Full Input", 0.0f, 20.0f, 0.0f, 0, 0.1f, "dB");
    num ("bmOut", "Full Output", -10.0f, 12.0f, 0.0f, 0, 0.1f, "dB");
    num ("bmRelease", "Full Release", 5.0f, 1000.0f, 100.0f, 100, 1.0f, "ms");
    choice ("bmColor", "Full Color", { "OFF", "ODD A", "ODD B" }, 1);
    num ("bmDrive", "Full Color Drive", 0.0f, 100.0f, 15.0f, 0, 1.0f, "%");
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
    num ("laIn", "Future Input Gain", 0.0f, 24.0f, 4.0f, 0, 2.0f, "dB");
    num ("laInTrim", "Future Input Trim", -2.0f, 2.0f, 0.0f, 0, 0.2f, "dB");
    choice ("laRel", "Future Release", { "2 ms", "5 ms", "10 ms", "25 ms", "50 ms", "100 ms" }, 4);
    num ("laOut", "Future Output Gain", -10.0f, 10.0f, 0.0f, 0, 2.0f, "dB");
    num ("laOutTrim", "Future Output Trim", -2.0f, 2.0f, 0.0f, 0, 0.2f, "dB");
    num ("laTrans", "Future Dynamic Transient", 0.0f, 100.0f, 0.0f, 0, 1.0f, "%");
    flag ("laXfmr", "Future Transformer", true);
    choice ("laWidth", "Future Width", { "1", "2", "3", "4", "5", "6" }, 1);
    flag ("laWidthOn", "Future Width On", false);
    choice ("laLook", "Future Lookahead", { "0.2 ms", "1 ms", "2 ms", "4 ms", "8 ms" }, 3);
    flag ("laBypass", "Future Limiter Bypass", false);
    choice ("irVu", "Thicc VU Source", { "GR", "0 dB", "+10 dB" }, 0);
    num ("tilt", "Tilt", -6.0f, 6.0f, 0.0f, 0, 0.1f, "dB");
    num ("smooth", "Smooth", 0.0f, 100.0f, 0.0f, 0, 1.0f, "%");
    num ("focus", "Smooth Focus", 0.0f, 100.0f, 50.0f, 0, 1.0f, "%");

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
        float peak = 0, inPk = 0;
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
            const auto w = writePos.load (std::memory_order_relaxed);
            scope[(size_t) (w % scope.size())].store ((float) (0.5 * (l + r)), std::memory_order_relaxed);
            writePos.store (w + 1, std::memory_order_release);
        }
        if (resetLoudness.exchange (false)) loud.reset();
        lufsM.store ((float) loud.momentary); lufsS.store ((float) loud.shortTerm); lufsI.store ((float) loud.integrated);
        rms.store ((float) loud.rmsDb); peakHold.store ((float) loud.peakDb);
        dreamLo.store ((float) engine.dream.lowReductionDb()); dreamHi.store ((float) engine.dream.highReductionDb());
        compGr.store ((float) engine.comp.gainReductionDb());
        limGr.store ((float) engine.limiter.gainReductionDb());
        optoGr.store ((float) engine.limiter.optoReductionDb());
        fetGr.store ((float) engine.limiter.fetReductionDb());
        inPeak.store (jmax (inPk, inPeak.load()));
        if (engine.smoother.frameCount() != lastFrame)          // hand the SMOOTH cut curve to the display
        {
            lastFrame = engine.smoother.frameCount();
            for (size_t i = 0; i < cut.size(); ++i)
            {
                const double lo = 20.0 * std::pow (1000.0, i / double (cut.size())), hi = 20.0 * std::pow (1000.0, (i + 1) / double (cut.size()));
                double most = 0;
                most = engine.smoother.deepestBetween (lo, hi);
                cut[i].store ((float) most, std::memory_order_relaxed);
            }
        }
        outPeak.store (jmax (peak, outPeak.load()));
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
        c.drive = v (P::drive) / 100; c.mix = v (P::mix) / 100; c.width = v (P::width) / 100;
        if (c.model == brother::CompModel::Manly)
        {
            const double inputs[] = { -8, -4, -2, -1, 0, 1, 2, 4, 8 }, recovery[] = { 8000, 4000, 600, 400, 200 };
            c.inDb = inputs[jlimit (0, 8, n (P::muIn))];
            c.threshold = -36 + 3.6 * v (P::muThresh);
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
            c.threshold = -0.9 * v (P::irThresh) - bias * 3.0;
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
        p.eqPost = n (P::eqPos) == 1;
        p.buffs = { on (P::buffsOn), (brother::SatStyle) n (P::satStyle), v (P::sat) / 100, v (P::satColor) / 100,
                    v (P::satHp), v (P::warmth) / 100, v (P::air) / 100, v (P::satMix) / 100 };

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
            const double rel[] = { 2, 5, 10, 25, 50, 100 }, looks[] = { 0.2, 1, 2, 4, 8 };
            m.lookMs = looks[jlimit (0, 4, n (P::laLook))];
            m.input = v (P::laIn) + v (P::laInTrim); m.output = v (P::laOut) + v (P::laOutTrim);
            m.releaseMs = rel[jlimit (0, 5, n (P::laRel))];
            m.transient = v (P::laTrans) / 100;
            m.color = on (P::laXfmr) ? 0.07 : 0.0; m.asym = 0.4;
            m.width = on (P::laWidthOn) ? 0.9 + 0.1 * (n (P::laWidth) + 1) : 1.0;
            if (on (P::laBypass)) { m.transient = 0; m.input = jmin (m.input, 0.0); }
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
        if (auto xml = getXmlFromBinary (data, size))
            if (xml->hasTagName (state.state.getType())) state.replaceState (ValueTree::fromXml (*xml));
    }

    APVTS state;
    std::array<std::atomic<float>, 16384> scope {};
    std::atomic<float> lufsM { -100 }, lufsS { -100 }, lufsI { -100 }, rms { -100 }, peakHold { -100 }, dreamLo { 0 }, dreamHi { 0 };
    std::atomic<bool> resetLoudness { false };
    std::atomic<uint32> writePos { 0 };
    std::atomic<float> compGr { 0 }, limGr { 0 }, outPeak { 0 }, inPeak { 0 }, optoGr { 0 }, fetGr { 0 };
    std::array<std::atomic<float>, 240> cut {};

private:
    std::atomic<float>* raw (const String& id) { return state.getRawParameterValue (id); }
    std::array<std::array<std::atomic<float>*, 5>, brother::kBands> bandPtr {};
    std::array<std::atomic<float>*, P::count> global {};
    brother::Engine engine;
    brother::Loudness loud;
    unsigned lastFrame = 0;
};

// ============================================================== look
struct Theme
{
    bool dark;
    Colour skyTop, skyBottom, flame, accent, textTop, textBottom, capTop, capBottom, selected, ink, panel, glow, core;
};
static const Theme kHulk { false,
    Colour (0xff2a0202), Colour (0xff000000), Colour (0xffff5a1e), Colour (0xffff2e1c), Colour (0xfffff0ea), Colour (0xffff6a48),
    Colour (0xff2c0a0a), Colour (0xff000000), Colour (0xff8c0806), Colour (0xff060000), Colour (0xbc040000),
    Colour (0xffff1406), Colour (0xffffe0d4) };
static const Theme kHollywood { true,
    Colour (0xff05040e), Colour (0xff000000), Colour (0xff6a58ff), Colour (0xff9a86ff), Colour (0xfff2efff), Colour (0xff8890ff),
    Colour (0xff100e1c), Colour (0xff000000), Colour (0xff201650), Colour (0xff000001), Colour (0xd4000001),
    Colour (0xff6a34ff), Colour (0xffece4ff) };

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

static void drawFilament (Graphics& g, const Theme& t, const Path& path, float width, float alpha)
{
    const std::pair<float, Colour> layers[] = { { 7.0f, t.glow.withAlpha (0.13f) }, { 3.2f, t.glow.withAlpha (0.38f) },
                                                { 1.5f, t.accent.withAlpha (0.9f) }, { 0.55f, t.core } };
    for (auto& [mult, colour] : layers)
    {
        g.setColour (colour.withMultipliedAlpha (alpha));
        g.strokePath (path, PathStrokeType (width * mult, PathStrokeType::curved, PathStrokeType::rounded));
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

// Brush lettering with torn, spiky edges and a heavy black outline.
static void drawNeon (Graphics& g, const Theme& t, const Typeface::Ptr& face, const String& text,
                      Rectangle<float> area, float height)
{
    GlyphArrangement glyphs;
    glyphs.addFittedText (Font (FontOptions (face).withHeight (height)), text, (int) area.getX(), (int) area.getY(),
                          (int) area.getWidth(), (int) area.getHeight(), Justification::centred, 1, 0.6f);
    Path path;
    glyphs.createPath (path);
    g.setColour (t.glow.withAlpha (0.28f));  g.strokePath (path, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colours::black);            g.strokePath (path, PathStrokeType (2.6f));
    g.setGradientFill (ColourGradient (t.textTop, 0, area.getY(), t.textBottom, 0, area.getBottom(), false));
    g.fillPath (path);
}

struct BrotherLook : LookAndFeel_V4
{
    BrotherLook() : lettering (Typeface::createSystemTypefaceFor (BinaryData::AudiowideRegular_ttf, BinaryData::AudiowideRegular_ttfSize))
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

        // Pointer: a plasma filament from the core to the glass, with two faint strays.
        const float len = cap.getWidth() * 0.46f;
        const float seed = (float) (s.getWidth() * 7 + s.getX());
        // While a big knob is turned the strays wake up: they brighten, wander and a third one appears.
        const float heat = len > 24.0f ? (float) s.getProperties().getWithDefault ("heat", 0.0f) : 0.0f;
        const float time = heat > 0 ? (float) std::fmod (Time::getMillisecondCounterHiRes() * 0.001, 1000.0) : 0.0f;
        for (int i = 0; i < (heat > 0 ? 4 : 2); ++i)
        {
            const float home = i == 0 ? 2.25f : i == 1 ? -1.9f : i == 2 ? 3.35f : -0.95f;
            const float drift = heat * 0.45f * std::sin (time * (3.1f + 0.7f * (float) i) + 2.0f * (float) i);
            const auto stray = c.getPointOnCircumference (len * 0.92f, angle + home + drift);
            const float lit = i < 2 ? 0.30f + 0.35f * heat : 0.50f * heat;
            drawFilament (g, theme, filament (c, stray, len * (0.20f + 0.08f * heat), seed + 2.0f * (float) i + pos * 9.0f + time * 9.0f * heat),
                          jmax (0.6f, len * 0.018f) * (1.0f + 0.5f * heat), lit * alpha);
            if (heat > 0) drawSpark (g, theme, stray, len * 0.13f, 0.55f * heat * alpha);
        }
        const auto tip = c.getPointOnCircumference (len, angle);
        drawFilament (g, theme, filament (c, tip, len * 0.14f, seed + pos * 12.0f), jmax (1.1f, len * 0.045f), alpha);
        drawSpark (g, theme, c, len * 0.34f, 0.85f * alpha);
        drawSpark (g, theme, tip, len * 0.26f, alpha);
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
struct Knob : Component, private Timer
{
    Knob() { slider.onValueChange = [this] { if (slider.isMouseOverOrDragging()) { heat = 1.0f; startTimerHz (30); } }; slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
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
    void timerCallback() override
    {
        if (! slider.isMouseButtonDown()) heat *= 0.90f;           // fades over about a second after letting go
        if (heat < 0.03f) { heat = 0; stopTimer(); }
        slider.getProperties().set ("heat", heat);
        slider.repaint();
    }
    Slider slider; Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
    float heat = 0;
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
    g.setColour (t.panel); g.fillRoundedRectangle (c.getLocalBounds().toFloat(), 18);
    g.setColour (t.accent.withAlpha (0.45f)); g.drawRoundedRectangle (c.getLocalBounds().toFloat().reduced (0.5f), 18, 1);
}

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
        std::array<float, 16384> data {};
        const auto w = p.writePos.load (std::memory_order_acquire);
        for (uint32 i = 0; i < 8192; ++i) data[i] = p.scope[(size_t) ((w + 8192 + i) % 16384)].load (std::memory_order_relaxed);
        window.multiplyWithWindowingTable (data.data(), 8192);
        fft.performFrequencyOnlyForwardTransform (data.data());

        const double sr = p.getSampleRate() > 0 ? p.getSampleRate() : 48000;
        for (size_t i = 0; i < level.size(); ++i)
        {
            const float t = i / float (level.size() - 1), f = kMin * std::pow (kMax / kMin, t);
            // one column per step: the loudest bin inside it, or interpolation where bins are wider than columns
            const float half = std::pow (kMax / kMin, 0.5f / (float) (level.size() - 1));
            const float lo = f / half * 8192 / (float) sr, hi = f * half * 8192 / (float) sr;
            float mag = 0;
            if (hi - lo < 1.0f)
            {
                const float at = f * 8192 / (float) sr;
                const int bin = jmin ((int) at, 4094);
                mag = jmap (at - (float) bin, data[(size_t) bin], data[(size_t) bin + 1]);
            }
            else for (int bin = (int) std::ceil (lo); bin <= (int) hi && bin < 4096; ++bin) mag = jmax (mag, data[(size_t) bin]);
            mag /= 2048.0f;
            const float db = Decibels::gainToDecibels (mag, -90.0f) + 4.5f * std::log2 (f / 1000.0f);   // display slope
            level[i] += (db > level[i] ? 0.8f : 0.22f) * (jmax (db, -90.0f) - level[i]);
        }
        repaint();
    }

    void paint (Graphics& g) override
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        g.fillAll (themeOf (*this).dark ? Colour (0xff010104) : Colour (0xff050000));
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
        g.setGradientFill (rainbow (0.45f)); g.fillPath (fill);
        g.setGradientFill (rainbow (0.25f)); g.strokePath (spec, PathStrokeType (3));
        g.setGradientFill (rainbow (1.0f));  g.strokePath (spec, PathStrokeType (1.0f));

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

        // SMOOTH: a white-hot magenta line hanging from the top shows where, and how hard, it is cutting.
        if (params.smooth > 0)
        {
            Path cuts, area;
            area.startNewSubPath (0, 0);
            for (size_t i = 0; i < shown.size(); ++i)
            {
                shown[i] += 0.4f * (p.cut[i].load (std::memory_order_relaxed) - shown[i]);
                const float x = W * (i + 0.5f) / (float) shown.size(), y = 4.0f + H * 0.55f * jlimit (0.0f, 1.0f, shown[i] / 30.0f);
                if (i == 0) cuts.startNewSubPath (x, y); else cuts.lineTo (x, y);
                area.lineTo (x, y);
            }
            area.lineTo (W, 0); area.closeSubPath();
            g.setColour (Colour (0xffff2bd6).withAlpha (0.28f)); g.fillPath (area);
            g.setColour (Colour (0xffff2bd6).withAlpha (0.35f)); g.strokePath (cuts, PathStrokeType (6));
            g.setColour (Colour (0xffffb3f2));                   g.strokePath (cuts, PathStrokeType (1.8f));
            g.setFont (FontOptions (12.0f, Font::bold));
            g.drawText ("SMOOTH CUT", 8, 6, 100, 14, Justification::left);
        }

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
    dsp::FFT fft { 13 };
    dsp::WindowingFunction<float> window { 8192, dsp::WindowingFunction<float>::hann, false };
    std::array<float, 720> level {};
    std::array<float, 240> shown {};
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
        const auto box = smoothBox.toFloat();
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
        auto select = bottom.removeFromLeft (150).reduced (4, 6);
        bandBox.setBounds (select.removeFromTop (28)); select.removeFromTop (6);
        typeBox.setBounds (select.removeFromTop (28)); select.removeFromTop (6);
        onButton.setBounds (select.removeFromTop (28));
        smoothBox = bottom.removeFromRight (340).withTrimmedTop (4);
        layRow (smoothBox.reduced (6, 4), { &smooth, &focus });
        layRow (bottom.removeFromLeft (300).withSizeKeepingCentre (300, 112), { &freq, &gain, &q });
        layRow (bottom.withSizeKeepingCentre (jmin (110, bottom.getWidth()), 112), { &tilt });
    }
    BrotherProcessor& p;
    Analyzer analyzer;
    ModelSwitch position;
    ComboBox bandBox, typeBox;
    TextButton onButton { "BAND ON" };
    Knob freq, gain, q, tilt, smooth, focus;
    Rectangle<int> smoothBox;
    Label hint;
    std::unique_ptr<APVTS::ComboBoxAttachment> typeAttach;
    std::unique_ptr<APVTS::ButtonAttachment> onAttach;
};

// ============================================================== meters
// Lightning in a plasma globe: each bolt wanders, forks, crackles and now and then jumps somewhere else.
struct Plasma
{
    static constexpr int kBolts = 7;
    struct Bolt { float pos = 0.5f, drift = 0, bright = 0.7f; double next = 0; int64 seed = 1; };

    void advance (double now)
    {
        const float dt = (float) jlimit (0.0, 0.05, now - last);
        last = now;
        for (auto& b : bolts)
        {
            if (now >= b.next)                                   // strike: a new path to a new spot
            {
                b.pos = rng.nextFloat(); b.drift = (rng.nextFloat() - 0.5f) * 1.4f;
                b.bright = 1.0f; b.seed = rng.nextInt64();
                const float wait = rng.nextFloat();
                b.next = now + 0.07 + 0.75 * wait * wait;        // mostly quick, sometimes it lingers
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
    void draw (Graphics& g, const Theme& t, Point<float> from, float radius, float a0, float a1, float amount) const
    {
        const auto crackle = (int64) (last * 30.0);
        const int count = jmin (kBolts, 2 + (int) (amount * 5.5f));
        for (int n = 0; n < count; ++n)
        {
            const auto& b = bolts[(size_t) n];
            const auto to = from.getPointOnCircumference (radius * 0.96f, a0 + b.pos * (a1 - a0));
            const float alpha = jmin (1.0f, b.bright * (0.55f + 0.55f * amount));
            const auto main = jagged (from, to, 13.0f + 17.0f * amount, b.seed, crackle);
            drawFilament (g, t, main, 0.55f + 0.75f * amount, alpha);
            Random fork (b.seed + 11);
            for (int f = 0; f < (b.bright > 0.72f ? 2 : 1); ++f)        // branches flare on a fresh strike
            {
                const auto start = main.getPointAlongPath (main.getLength() * (0.35f + 0.45f * fork.nextFloat()));
                const float turn = a0 + b.pos * (a1 - a0) + (fork.nextFloat() - 0.5f) * 2.2f;
                const auto end = start.getPointOnCircumference (radius * (0.12f + 0.22f * fork.nextFloat()), turn);
                drawFilament (g, t, jagged (start, end, 8.0f, b.seed + 31 + f, crackle), 0.45f + 0.35f * amount, alpha * 0.7f);
            }
            drawSpark (g, t, to, (3.0f + 8.0f * amount) * (0.6f + 0.6f * b.bright), alpha);
        }
        drawSpark (g, t, from.translated (0, -radius * 0.2f), 10.0f + 18.0f * amount, 0.5f * amount);
    }
    std::array<Bolt, kBolts> bolts;
    double last = 0;
    Random rng;
};

// Moving-needle meter.
struct VuMeter : Component
{
    void set (float grDb, float levelDb = -100.0f, int mode = 0, float offset = 0)
    {
        gr += 0.22f * (grDb - gr);
        const float vu = mode == 0 ? -gr : jlimit (-20.0f, 3.0f, levelDb + 14.0f - offset);
        needle += 0.22f * (vu - needle);
        source = mode;
        if (gr > 0.05f) plasma.advance (Time::getMillisecondCounterHiRes() * 0.001);
        if (gr > 0.05f || std::abs (needle - drawn) > 0.02f || wasLive)
        {
            wasLive = gr > 0.05f;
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
        const float amount = jlimit (0.0f, 1.0f, gr / 10.0f);
        const auto r = getLocalBounds().toFloat().reduced (7);
        for (int i = 3; i >= 1; --i)                                  // outer glow
        {
            g.setColour (t.glow.withAlpha (amount * 0.22f));
            g.drawRoundedRectangle (r.expanded ((float) i * 2.0f), 12, 3.0f);
        }
        const auto face = t.dark ? Colour (0xff05040c) : Colour (0xff100202);
        const auto ink = t.dark ? Colour (0xffd8d2ff) : Colour (0xffffd2c4);
        g.setColour (face.interpolatedWith (t.glow, amount * 0.45f));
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
        if (gr > 0.2f) plasma.draw (g, t, pivot, radius, a - 0.18f - amount * 0.5f, a + 0.18f + amount * 0.5f, amount);
        g.setColour (t.core);
        g.drawLine ({ pivot, pivot.getPointOnCircumference (radius + 5, a) }, 2.2f);
    }
    Plasma plasma;
    float gr = 0, needle = 0, drawn = 99;
    int source = 0;
    bool wasLive = false;
};

// Segmented LED bar.
struct LedBar : Component
{
    LedBar (const String& n, float lo, float hi, int segs, bool reduction) : name (n), low (lo), high (hi), segments (segs), isGr (reduction) {}
    void set (float v)
    {
        const float next = v > value ? v : value + 0.2f * (v - value);
        if (std::abs (next - value) > 0.02f || (isGr && next > 0.2f)) { value = next; repaint(); }
    }
    void paint (Graphics& g) override
    {
        const auto& t = themeOf (*this);
        auto r = getLocalBounds().toFloat();
        g.setColour (Colours::white.withAlpha (0.85f));
        g.setFont (FontOptions (10.0f, Font::bold));
        g.drawText (name, r.removeFromLeft (44), Justification::centredLeft);
        const float w = r.getWidth() / segments, frac = jlimit (0.0f, 1.0f, (value - low) / (high - low));
        for (int i = 0; i < segments; ++i)
        {
            const float at = i / (float) (segments - 1);
            const bool lit = (i + 0.5f) / segments < frac;
            const auto c = isGr ? t.accent.interpolatedWith (Colour (0xffff2222), at)
                                : at > 0.92f ? Colour (0xffff2b2b) : at > 0.75f ? Colour (0xffffd21f) : Colour (0xff35e06a);
            const auto seg = Rectangle<float> (r.getX() + i * w, r.getY() + 2, jmax (1.0f, w - 1.5f), r.getHeight() - 4);
            if (lit && isGr) { g.setColour (c.withAlpha (0.3f * frac)); g.fillRect (seg.expanded (1.5f)); }
            g.setColour (lit ? c : c.withAlpha (0.13f));
            g.fillRect (seg);
        }
    }
    String name; float low, high; int segments; bool isGr;
    float value = -100;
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
struct CompPage : Component
{
    CompPage (BrotherProcessor& pr)
        : p (pr), model (pr.state, "compModel", { "Manly", "Thicc", "Girth" }), power (pr.state, "compOn", "COMP ON"),
          mu (pr.state), iron (pr.state), alpha (pr.state), extras (pr.state),
          buffs (pr.state), buffsButton (pr.state, "buffsOn", "BUFFS")
    {
        addChildComponent (buffs);
        addAndMakeVisible (buffsButton);
        buffs.knob ("sat", "SATURATION", 6, 6, 140, 150);
        buffs.knob ("satColor", "COLOR", 150, 16, 116, 130);
        buffs.knob ("satHp", "HIGH PASS", 270, 16, 108, 130);
        buffs.knob ("satMix", "SAT MIX", 382, 16, 108, 130);
        buffs.sw ("satStyle", "SATURATION TYPE", { "HEAT", "ANALOG", "TUBE" }, 498, 48, 224);
        buffs.title ("warm < 50 flat > bright", 140, 146, 140);
        buffs.knob ("warmth", "WARMTH", 726, 16, 92, 130);
        buffs.knob ("air", "AIR", 818, 16, 92, 130);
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

        
        extras.knob ("drive", "DRIVE", 160, 0, 110, 96);
        extras.knob ("mix", "MIX", 280, 0, 110, 96);
        extras.knob ("width", "WIDTH", 400, 0, 110, 96);

        model.onChange = [this] (int m) { mu.setVisible (m == 0); iron.setVisible (m == 1); alpha.setVisible (m == 2); };
        model.attachment.sendInitialUpdate();
    }
    void refresh()
    {
        const float gr = p.compGr.load();
        const float out = Decibels::gainToDecibels (p.outPeak.load(), -90.0f) - 6.0f;
        const int src = roundToInt (p.state.getRawParameterValue ("irVu")->load());
        if (buffs.isVisible() != (p.state.getRawParameterValue ("buffsOn")->load() > 0.5f)) resized();
        if (mu.isVisible()) { muL.set (gr); muR.set (gr); }
        if (iron.isVisible()) { irL.set (gr, out, src, src == 2 ? 10.0f : 0.0f); irR.set (gr, out, src, src == 2 ? 10.0f : 0.0f); }
        if (alpha.isVisible()) { alL.set (gr); alR.set (gr); }
        p.outPeak.store (0);
    }
    void paint (Graphics& g) override { paintPanel (g, *this); }
    void resized() override
    {
        power.setBounds (794, 10, 140, 34);
        model.setBounds (14, 10, 764, 34);
        const bool open = p.state.getRawParameterValue ("buffsOn")->load() > 0.5f;
        const float scale = open ? 0.82f : 1.0f;                       // the hardware shrinks to make room
        for (auto* f : { &mu, &iron, &alpha })
        {
            f->setBounds (0, 0, 908, 400);
            f->setTransform (AffineTransform::scale (scale).translated ((948 - 908 * scale) / 2, open ? 52.0f : 70.0f));
        }
        buffsButton.setBounds (20, open ? 410 : 540, 170, 36);
        extras.setBounds (240, open ? 380 : 505, 520, 98);
        buffs.setVisible (open);
        buffs.setBounds (12, 476, 924, 162);
    }
    BrotherProcessor& p;
    ModelSwitch model; PowerButton power;
    VuMeter muL, muR, irL, irR, alL, alR;
    Faceplate mu, iron, alpha, extras, buffs;
    PowerButton buffsButton;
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
        full.sw ("bmColor", "COLOR", { "OFF", "ODD A", "ODD B" }, 196, 225, 250);
        full.toggle ("bmClip", "CLIP", 470, 242, 110);
        full.knob ("bmDrive", "P1  COLOR DRIVE", 200, 285, 150, 110);
        full.knob ("bmRelease", "P2  RELEASE", 560, 285, 150, 110);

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

        // Future: long LED ladders on top, input left, output right, extras in the centre.
        future.add (&laIn, 40, 0, 828, 16); future.add (&laOut, 40, 22, 828, 16); future.add (&laGr, 40, 50, 828, 22);
        future.knob ("laIn", "INPUT GAIN", 0, 90, 130, 160);   future.knob ("laInTrim", "INPUT TRIM", 130, 120, 100, 130);
        future.knob ("laRel", "RELEASE", 250, 90, 140, 160);
        future.knob ("laOut", "OUTPUT GAIN", 778, 90, 130, 160); future.knob ("laOutTrim", "OUTPUT TRIM", 678, 120, 100, 130);
        future.knob ("laTrans", "DYN TRANSIENT", 510, 90, 140, 160);
        future.knob ("laWidth", "WIDTH AMOUNT", 390, 90, 120, 160);
        future.toggle ("laWidthOn", "WIDTH ON", 390, 270, 120);
        future.sw ("laLook", "LOOKAHEAD", { "0.2 ms", "1 ms", "2 ms", "4 ms", "8 ms" }, 224, 330, 460);
        future.toggle ("laXfmr", "TRANSFORMER", 40, 280, 170);
        future.toggle ("laBypass", "LIM BYPASS", 700, 280, 170);

        extras.title ("CRUSH SAFETY", 0, 34, 150);
        extras.knob ("ceiling", "CEILING", 160, 0, 110, 96);
        extras.add (&peak, 290, 20, 340, 40);
        extras.title ("Clip protection stays on even when the limiter is off.", 290, 66, 340);
        peak.setJustificationType (Justification::centred);
        peak.setFont (FontOptions (24.0f, Font::bold));

        model.onChange = [this] (int m) { full.setVisible (m == 0); slam.setVisible (m == 1); future.setVisible (m == 2); };
        model.attachment.sendInitialUpdate();
    }
    void refresh()
    {
        const float gr = p.limGr.load(), outNow = p.outPeak.exchange (0), inNow = p.inPeak.exchange (0);
        const float out = Decibels::gainToDecibels (outNow, -90.0f), in = Decibels::gainToDecibels (inNow, -90.0f);
        held = jmax (outNow, held * 0.98f);
        peak.setText ("OUT PEAK  " + String (Decibels::gainToDecibels (held, -90.0f), 1) + " dBFS", dontSendNotification);
        if (full.isVisible()) { bmIn.set (in); bmOut.set (out); bmGr.set (gr); }
        if (slam.isVisible())
        {
            const int src = roundToInt (p.state.getRawParameterValue ("slVu")->load());
            const float level = (src == 1 ? in : out) - 6.0f;
            slL.set (gr, level, src); slR.set (gr, level, src);
            slOpto.set (p.optoGr.load()); slFet.set (p.fetGr.load() + jmax (0.0f, gr - p.optoGr.load() - p.fetGr.load()));
        }
        if (future.isVisible()) { laIn.set (in); laOut.set (out); laGr.set (gr); }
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
    LedBar laIn { "IN", -22, 0, 42, false }, laOut { "OUT", -22, 0, 42, false }, laGr { "GR", 0, 12.5f, 42, true };
    Label peak;
    Faceplate full, slam, future, extras;
    float held = 0;
};

// ============================================================== presets
// Starting points, written as "control=value". Anything not listed goes back to its default.
// compModel 0 Manly, 1 Thicc, 2 Girth.  limModel 0 Full, 1 Slam, 2 Future.  satStyle 0 Heat, 1 Analog, 2 Tube.
// bN=freq/gain/q[/type]   type 0 bell, 1 low shelf, 2 high shelf, 3 low cut, 4 high cut.
struct Preset { const char* name; const char* settings; };
static const Preset kPresets[] = {
    { "Default", "" },
    { "Classic Rock", "compModel=0 muThresh=4.5 muAttack=4 muRecovery=2 mix=100 drive=10 b0=28/0/0.7/3 b1=90/1/0.9 b2=350/-1/1 b3=3000/0.8/0.8 b4=12000/1/0.7/2 "
                      "buffsOn=1 satStyle=1 sat=22 satColor=40 satHp=80 warmth=20 air=15 dream=20 smooth=15 limModel=1 slIn=3 slElop=21 slFet=8.5 slRel=6 slDrive=15" },
    { "Modern Rock", "compModel=1 irThresh=16 irAttack=3 irRelease=2 irSc=2 irTone=2 b0=30/0/0.7/3 b1=70/1.2/1 b2=400/-1.5/1.1 b3=2800/1/0.9 b4=10000/1.2/0.7/2 "
                     "buffsOn=1 satStyle=0 sat=22 satColor=55 satHp=100 air=20 dream=30 smooth=20 limModel=0 bmIn=5 bmRelease=80" },
    { "Alt and Indie Rock", "compModel=0 muThresh=5.5 muAttack=3 muRecovery=2 b0=25/0/0.7/3 b1=250/-1/0.9 b2=5000/0.8/0.8 buffsOn=1 satStyle=2 sat=20 satColor=45 satHp=60 warmth=30 air=20 "
                     "smooth=15 limModel=2 laIn=4 laRel=4" },
    { "Punk", "compModel=1 irThresh=18 irAttack=2 irRelease=1 irSc=2 b0=40/0/0.7/3 b1=110/1/1 b2=500/-1/1 b3=2500/1.2/0.9 buffsOn=1 satStyle=0 sat=30 satColor=58 satHp=110 "
              "dream=25 smooth=20 limModel=1 slIn=4 slElop=20 slFet=7 slRel=4 slDrive=25" },
    { "Heavy Metal", "compModel=1 irThresh=17 irAttack=3 irRelease=2 irSc=2 b0=28/0/0.7/3 b1=80/1.5/1 b2=320/-1.5/1.2 b3=1500/0.6/0.9 b4=4200/-0.8/2 b5=11000/1.2/0.7/2 "
                     "buffsOn=1 satStyle=1 sat=20 satColor=50 satHp=120 dream=35 smooth=25 limModel=0 bmIn=6 bmRelease=70" },
    { "Modern Metal and Djent", "compModel=2 alThresh=-16 alRatio=2 alAttack=30 alRelease=120 alAutoR=1 alScFreq=120 b0=32/0/0.8/3 b1=60/1/1.2 b2=250/-2/1.3 b3=800/-0.8/1 b4=2200/1/1 b5=4500/-1/2.5 b6=12000/1.5/0.7/2 "
                     "buffsOn=1 satStyle=0 sat=16 satColor=60 satHp=150 air=15 dream=45 smooth=35 limModel=2 laIn=6 laRel=2 laTrans=25" },
    { "Thrash", "compModel=2 alThresh=-15 alRatio=2.5 alAttack=20 alRelease=90 alScFreq=100 b0=35/0/0.7/3 b1=100/1/1 b2=450/-1/1 b3=3200/1/0.9 b4=6500/-0.8/2 "
                "buffsOn=1 satStyle=0 sat=22 satColor=62 satHp=130 dream=35 smooth=30 limModel=0 bmIn=6 bmRelease=50" },
    { "Death and Black Metal", "compModel=1 irThresh=14 irAttack=4 irRelease=2 irSc=2 b0=30/0/0.7/3 b1=75/1/1 b2=300/-1.5/1.1 b3=3500/-1/1.5 b4=9000/-0.5/1 "
                     "buffsOn=1 satStyle=2 sat=14 satColor=42 satHp=100 warmth=20 dream=45 smooth=45 limModel=2 laIn=4 laRel=3" },
    { "Metalcore", "compModel=2 alThresh=-17 alRatio=2 alAttack=30 alRelease=100 alAutoR=1 alScFreq=110 b0=30/0/0.8/3 b1=55/1.5/1.1 b2=280/-1.8/1.2 b3=2500/0.8/1 b4=10000/1.5/0.7/2 "
                   "buffsOn=1 satStyle=0 sat=20 satColor=58 satHp=130 air=20 dream=40 smooth=30 limModel=2 laIn=8 laRel=2 laTrans=30" },
    { "Hardcore", "compModel=1 irThresh=20 irAttack=2 irRelease=1 irSc=2 irBias=1 b0=35/0/0.7/3 b1=90/1.5/1 b2=400/-1/1 b3=1800/1/1 b4=5000/-0.6/2 "
                  "buffsOn=1 satStyle=1 sat=32 satColor=45 satHp=90 dream=35 smooth=25 limModel=1 slIn=5 slElop=20 slFet=7 slRel=4 slDrive=30" },
    { "Post Hardcore", "compModel=0 muThresh=4 muAttack=4 muRecovery=3 b0=28/0/0.7/3 b1=80/1/1 b2=350/-1.2/1.1 b3=2800/0.6/0.9 b4=11000/1.5/0.7/2 "
                       "buffsOn=1 satStyle=2 sat=18 satColor=55 satHp=100 air=25 dream=30 smooth=25 limModel=0 bmIn=5 bmRelease=90" },
    { "House", "compModel=2 alThresh=-16 alRatio=2 alAttack=40 alRelease=150 alAutoR=1 alScFreq=150 width=112 b0=25/0/0.7/3 b1=50/1.5/1 b2=300/-1/1 b3=12000/1.5/0.7/2 "
               "buffsOn=1 satStyle=1 sat=16 satColor=50 satHp=60 warmth=15 air=30 dream=25 smooth=15 limModel=2 laIn=6 laRel=4 laWidthOn=1 laWidth=2" },
    { "Techno", "compModel=1 irThresh=18 irAttack=4 irRelease=1 irSc=2 b0=25/0/0.7/3 b1=48/1.5/1.2 b2=250/-1.5/1.2 b3=8000/0.8/0.8/2 "
                "buffsOn=1 satStyle=0 sat=28 satColor=45 satHp=90 dream=35 smooth=20 limModel=1 slIn=5 slElop=22 slFet=7.5 slRel=4 slDrive=20" },
    { "Drum and Bass", "compModel=2 alThresh=-15 alRatio=2 alAttack=15 alRelease=70 alScFreq=140 b0=28/0/0.8/3 b1=55/1/1 b2=200/-1.5/1.2 b3=10000/1.2/0.7/2 "
                       "buffsOn=1 satStyle=0 sat=16 satColor=60 satHp=150 air=20 dream=45 smooth=25 limModel=2 laIn=6 laRel=1 laTrans=40" },
    { "Dubstep", "compModel=2 alThresh=-14 alRatio=2 alAttack=25 alRelease=90 alScFreq=180 alClipOn=1 alClip=-2 b0=25/0/0.8/3 b1=42/1/1.2 b2=350/-1.5/1.2 b3=3000/-0.8/1.5 b4=11000/1.5/0.7/2 "
                 "dream=50 smooth=40 buffsOn=1 satStyle=0 sat=18 satColor=55 satHp=180 limModel=0 bmIn=7 bmRelease=40 bmClip=1" },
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
    state.state.setProperty ("preset", index, nullptr);
}

// ============================================================== loudness strip
struct LoudnessMeter : Component
{
    LoudnessMeter (BrotherProcessor& pr) : p (pr) {}
    void refresh()
    {
        const std::array<float, 5> now { p.lufsM.load(), p.lufsS.load(), p.lufsI.load(), p.peakHold.load(), p.rms.load() };
        if (now != values) { values = now; repaint(); }
    }
    void mouseDown (const MouseEvent&) override { p.resetLoudness = true; }
    void paint (Graphics& g) override
    {
        paintPanel (g, *this);
        const auto& t = kHollywood;                           // the same colour ramp in red and dark mode
        auto r = getLocalBounds().reduced (8);
        g.setColour (t.accent); g.setFont (FontOptions (14.0f, Font::bold));
        g.drawText ("LOUDNESS", r.removeFromTop (20), Justification::centred);
        auto bar = r.removeFromTop (250).reduced (30, 8).toFloat();
        g.setColour (Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (bar, 5);
        const float frac = jlimit (0.0f, 1.0f, (values[0] + 36.0f) / 36.0f);
        g.setGradientFill (ColourGradient (t.accent, 0, bar.getBottom(), Colour (0xffff2a2a), 0, bar.getY(), false));
        g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * frac), 5);
        const char* names[] = { "MOMENTARY", "SHORT", "INTEGRATED", "PEAK dBFS", "RMS dB" };
        for (int i = 0; i < 5; ++i)
        {
            g.setColour (Colours::white.withAlpha (0.6f)); g.setFont (FontOptions (10.0f, Font::bold));
            g.drawText (names[i], r.removeFromTop (13), Justification::centred);
            g.setColour (i == 2 ? t.accent : Colours::white); g.setFont (FontOptions (20.0f, Font::bold));
            g.drawText (values[(size_t) i] <= -99 ? String ("--") : String (values[(size_t) i], 1), r.removeFromTop (30), Justification::centred);
        }
        g.setColour (Colours::white.withAlpha (0.45f)); g.setFont (FontOptions (10.0f));
        g.drawText ("LUFS / click to reset", r.removeFromBottom (14), Justification::centred);
    }
    BrotherProcessor& p;
    std::array<float, 5> values { -100, -100, -100, -100, -100 };
};

// ============================================================== main view (fixed 1000x660, scaled by the editor)
class MainView : public Component, private Timer
{
public:
    MainView (BrotherProcessor& pr) : p (pr), comp (pr), eq (pr), lim (pr), loudness (pr)
    {
        addAndMakeVisible (loudness);
        for (int i = 0; i < numElementsInArray (kPresets); ++i) presets.addItem (kPresets[i].name, i + 1);
        presets.setTextWhenNothingSelected ("PRESETS");
        presets.setSelectedId ((int) p.state.state.getProperty ("preset", -1) + 1, dontSendNotification);
        presets.onChange = [this] { applyPreset (p.state, presets.getSelectedId() - 1); };
        addAndMakeVisible (presets);
        dream.setSliderStyle (Slider::LinearHorizontal);
        dream.setTextBoxStyle (Slider::TextBoxRight, false, 60, 22);
        dreamAttach = std::make_unique<APVTS::SliderAttachment> (p.state, "dream", dream);
        dream.setDoubleClickReturnValue (true, 0.0);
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
        theme.setButtonText ("DARK");
        theme.onClick = [this] { p.state.state.setProperty ("dark", theme.getToggleState(), nullptr); applyTheme(); };
        addAndMakeVisible (theme);
        setSize (1100, 884);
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

        // Plasma: three groups breathe at their own pace and flash when they strike. Kept off the panels.
        Graphics::ScopedSaveState state (g);
        g.excludeClipRegion (comp.getBounds());
        g.excludeClipRegion (loudness.getBounds());
        if (g.isClipEmpty()) return;
        const double seconds = Time::getMillisecondCounterHiRes() * 0.001;
        for (int i = 0; i < kGroups; ++i)
        {
            const float breath = 0.5f + 0.5f * (float) std::sin (MathConstants<double>::twoPi * seconds / (2.6 + 0.5 * i) + 2.1 * i);
            g.setOpacity (jmin (1.0f, 0.12f + 0.30f * breath + 0.75f * strike[i]));
            g.drawImage (plasma[i][shape[i]], getLocalBounds().toFloat());
        }
        g.setOpacity (1.0f);
        g.drawImage (logo, { 385, 0, 330, 156 }, RectanglePlacement::centred);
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
        presets.setBounds (16, 36, 210, 32);
        theme.setBounds (getWidth() - 100, 36, 84, 32);
        dream.setBounds (240, 156, 600, 30);
        for (int i = 0; i < 3; ++i) tabs[i].setBounds (230 + i * 214, 192, 206, 36);
        comp.setBounds (14, 234, 948, 642); eq.setBounds (14, 234, 948, 642); lim.setBounds (14, 234, 948, 642);
        loudness.setBounds (970, 234, 116, 642);
    }

    void paintOverChildren (Graphics& g) override
    {
        // Dreamcatcher name and its two live reduction readouts.
        const auto& t = themeOf (*this);
        if (auto* l = dynamic_cast<BrotherLook*> (&getLookAndFeel()))
            drawNeon (g, t, l->lettering, "DREAMCATCHER", { 24, 154, 210, 34 }, 23);
        const float values[] = { dreamLow, dreamHigh };
        const char* names[] = { "LOWS", "HIGHS" };
        for (int i = 0; i < 2; ++i)
        {
            const Rectangle<float> r (854.0f + i * 116, 158, 108, 26);
            g.setColour (t.ink.withAlpha (0.9f)); g.fillRoundedRectangle (r, 8);
            g.setColour (t.glow.withAlpha (jlimit (0.0f, 0.9f, values[i] / 8.0f))); g.fillRoundedRectangle (r, 8);
            g.setColour (Colours::white); g.setFont (FontOptions (12.0f, Font::bold));
            g.drawText (String (names[i]) + "  -" + String (values[i], 1) + " dB", r, Justification::centred);
        }
    }

    // Drawn once per theme into an image, so animation never repaints the artwork.
    void drawBackground()
    {
        const float W = 1100, H = 884;
        const auto& t = themeOf (*this);
        backgroundDark = t.dark;
        background = Image (Image::RGB, 2200, 1768, true);
        Graphics g (background);
        g.addTransform (AffineTransform::scale (2.0f));
        g.setImageResamplingQuality (Graphics::highResamplingQuality);

        const auto art = t.dark ? ImageFileFormat::loadFrom (BinaryData::bg_dark_jpg, BinaryData::bg_dark_jpgSize)
                                : ImageFileFormat::loadFrom (BinaryData::bg_red_jpg, BinaryData::bg_red_jpgSize);
        g.drawImage (art, { 0, 0, W, H }, RectanglePlacement::fillDestination);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (t.dark ? 0.20f : 0.0f), 0, 0,
                                           Colours::black.withAlpha (t.dark ? 0.40f : 0.20f), 0, H, false));
        g.fillAll();

        const Point<float> core (550, 76);
        const Point<float> glass[] = { { 6, 14 }, { 4, 214 }, { 300, 2 }, { 800, 2 }, { 1095, 24 }, { 1097, 209 }, { 3, 474 }, { 1097, 514 } };
        for (int group = 0; group < kGroups; ++group)
            for (int variant = 0; variant < 2; ++variant)             // a strike changes to the other shape
            {
                auto& image = plasma[group][variant];
                image = Image (Image::ARGB, 550, 442, true);
                Graphics f (image);
                f.addTransform (AffineTransform::scale (0.5f));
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

        logo = ImageFileFormat::loadFrom (BinaryData::logo_png, BinaryData::logo_pngSize);
    }

    void timerCallback() override
    {
        if (! isShowing()) return;                              // no drawing work while the window is hidden
        applyTheme();                                           // also picks up a theme restored with a project
        if (++tick % 2 == 0)                                    // 30 redraws a second for the lightning
        {
            const double now = Time::getMillisecondCounterHiRes() * 0.001;
            for (int i = 0; i < kGroups; ++i)
            {
                strike[i] *= 0.84f;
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
            repaint (0, 0, getWidth(), 234);
            repaint (0, 234, 14, getHeight() - 234);
            repaint (getWidth() - 14, 234, 14, getHeight() - 234);
        }
        loudness.refresh();
        const float lo = p.dreamLo.load(), hi = p.dreamHi.load();
        if (std::abs (lo - dreamLow) > 0.05f || std::abs (hi - dreamHigh) > 0.05f)
        { dreamLow = lo; dreamHigh = hi; repaint (850, 154, 240, 34); }
        if (eq.isVisible()) eq.analyzer.update();
        if (comp.isVisible()) comp.refresh();
        if (lim.isVisible()) lim.refresh();
    }

    BrotherProcessor& p;
    static constexpr int kGroups = 3;
    Image background, logo, plasma[kGroups][2];
    float strike[kGroups] {};
    double next[kGroups] {}, again[kGroups] {}, lastStrike = 0;
    int shape[kGroups] {};
    Random rng;
    int tick = 0;
    bool backgroundDark = false;
    TextButton theme;
    TextButton tabs[3];
    CompPage comp; EqPage eq; LimPage lim;
    LoudnessMeter loudness;
    ComboBox presets;
    Slider dream;
    std::unique_ptr<APVTS::SliderAttachment> dreamAttach;
    float dreamLow = 0, dreamHigh = 0;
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
