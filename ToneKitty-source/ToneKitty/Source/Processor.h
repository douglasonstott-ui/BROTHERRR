#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Amp.h"
#include "Pedals.h"
#include "Cab.h"
#include "CapAmp.h"
#include "Cleaner.h"
#include "NamBox.h"
#include "CapSet.h"
#include "Pitch.h"
namespace tk { constexpr int kFront = 6, kBack = 3, kSlots = kFront + kBack; }
class KittyProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    void setPedCaptures (int type, const juce::StringArray& files); juce::StringArray pedCaptures (int type) const { return pedFiles[type]; } juce::String takePedError() { const juce::ScopedLock l (pedLock); return std::exchange (pedError, juce::String()); }
    // The gate setting belongs to your guitar and your room, not to the tone, so by default presets leave it alone
    bool keepGate() const { return settings->getBoolValue ("keepgate", true); } void setKeepGate (bool b) { settings->setValue ("keepgate", b); settings->saveIfNeeded(); }
    KittyProcessor(); ~KittyProcessor() override;
    void prepareToPlay (double, int) override; void releaseResources() override {} void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override; using AudioProcessor::processBlock;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override; bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "ToneKitty"; } bool acceptsMidi() const override { return true; } bool producesMidi() const override { return false; } double getTailLengthSeconds() const override { return 6.0; }
    int getNumPrograms() override; int getCurrentProgram() override { return program; } void setCurrentProgram (int) override; const juce::String getProgramName (int) override; void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState state;
    // --- things the interface calls (message thread)
    void selectAmp (int newIndex); void applyPreset (int); void setParam (const juce::String& id, float realValue);
    void setCapture (int amp, const juce::File&); void clearCapture (int amp); juce::File captureFor (int amp) const { return captures[(size_t) amp]; } bool hasOwn (int amp) const { return captures[(size_t) amp] != juce::File() || ! sets[(size_t) amp].empty(); }
    const capset::Set& setFor (int amp) const { return sets[(size_t) amp]; } void setPack (int amp, capset::Set s); void setChannels (int amp, const juce::String& a, const juce::String& b); bool capHasCab (int amp) const { return capCab[(size_t) amp]; } void setCapHasCab (int amp, bool); juce::File captureDir (const juce::String& id) const { return settings->getFile().getParentDirectory().getChildFile ("Captures").getChildFile (id); }
    // Copies files / unpacks zips in the background, then loads them. ped >= 0: into that drive pedal instead. add: join what a running download session already brought in
    void importCaptures (int amp, int ped, juce::StringArray files, bool add); juce::String takeNews() { return std::exchange (news, juce::String()); } void setGateFromNoise() { gateNoise = 0; gateLeft = (int) (fs * 3.5); } juce::String captureError; juce::String captureName() const { const auto a = (size_t) (int) state.getRawParameterValue ("amp")->load(); return ownRig[a] ? sets[a].chA + (sets[a].chB.isNotEmpty() ? "  /  " + sets[a].chB : juce::String()) : loadedName; } bool captureLive() const { return loadedAmp >= 0 || ownRig[(size_t) (int) state.getRawParameterValue ("amp")->load()]; }
    void setUserIR (int mic, const juce::File&); juce::File userIR (int mic) const { return irs[(size_t) mic]; }
    int program = 0; juce::String presetName { "Default" }; bool presetEdited = false;
    // --- MIDI learn, input listener, A/B, metronome
    std::atomic<int> learn { -1 }; std::array<std::atomic<int>, 128> cc; int paramIndex (const juce::String& id) const; int ccFor (int param) const; void forget (int param);
    std::atomic<int> listenLeft { 0 }; std::atomic<float> listenPk { 0 }; void startListening() { listenPk = 0; listenLeft = (int) (fs * 8); } std::atomic<float> listenResult { -1 };
    int crowd() const { return settings->getIntValue ("crowd", 1); } void setCrowd (int n) { settings->setValue ("crowd", n); settings->saveIfNeeded(); }
    void flipAB(); bool onB = false; juce::MemoryBlock other;
    // --- meters
    std::atomic<float> inPeak { 0 }, outPeakL { 0 }, outPeakR { 0 }, playEnv { 0 }, heat { 0 }, gateOpen { 1 }; std::atomic<bool> clipped { false }; std::atomic<double> bpm { 0 };
    void copyTunerAudio (std::vector<float>&, double& rate);
    bool ampIsCapture (int a) const { return tk::hasCaps (a); }
private:
    std::array<capset::Set, (size_t) tk::kAmps> sets; std::array<std::atomic<bool>, (size_t) tk::kAmps> ownRig {}, capCab {}; juce::String news; bool rigMode = false, liteWas = false; std::atomic<int> gateLeft { 0 }; std::atomic<float> gateNoise { 0 }, gateResult { -1 }; bool usesRig (int a) const { return tk::hasCaps (a) || ownRig[(size_t) a]; } void storePack (int amp);
    juce::StringArray pedFiles[tk::kNumPedals]; juce::String pedError; juce::CriticalSection pedLock;
    // pedals, amp and captures always run at 48 kHz, the rate the networks learned at. At other rates the signal is converted once on the way in and once on the way out.
    static constexpr double coreFs = 48000; bool conv48 = false; SincStream up, dn; std::vector<float> cIn, cFifo; unsigned cR = 0, cW = 0; int coreLat = 0; void core (float* x, int n, const tk::AmpKnobs& k, int ai, bool aon); void core48 (float* x, int n, const tk::AmpKnobs& k, int ai, bool aon);
    std::unique_ptr<tk::CapRig> rig; std::atomic<tk::CapRig*> rigNew { nullptr }, rigOld { nullptr }; int rigAsked = -1, ampNow = -1, pedAsked[tk::kSlots] {}; tk::Smooth ampFade; void fetchCaptures (bool now); std::vector<float> dry48, key48, keyH;
    void timerCallback() override; void refreshCab (bool sync); float P (const char* id) const { return state.getRawParameterValue (id)->load(); }
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void namEq (float*, int, const tk::AmpKnobs&); tk::Biquad nEq[4]; float nq[4] { 1e9f, 0, 0, 0 };
    double fs = 48000; int block = 512; juce::AudioBuffer<float> tmp; std::vector<float> clean, gPre, gPost, ma, mbuf;
    tk::Amp amp; tk::Pedal pedals[tk::kSlots], room, jazz; tk::Shifter tune, dbl; tk::Line dblLine; tk::Smooth tuneMix, dblAmt; tk::Biquad air, eqB[2][9]; float eqV[9] {}, airV = 99, dblPh = 0, dblT = 0, dblTo = 0; double clickPh = 0; float clickEnv = 0; int beatN = 0; tk::Pedal late[tk::kFront]; bool lateFx (int s) const { const int t = (int) slotP[s].v[0]->load() - 1; return s < tk::kFront && (t == tk::pCopy || t == tk::pTime || t == tk::pVerb); } tk::Gate gate, djGate; NamBox namBox; juce::dsp::Convolution conv[2]; tk::Biquad inHp, loC[2], hiC[2]; tk::Smooth inG, outG, gl[2], gr[2], cabMix;
    struct RP { std::atomic<float>* v[10]; } slotP[tk::kSlots]; std::atomic<float>* ap[9]; std::atomic<float>* eqP[9]; std::array<int, 128> ccSaved {}; std::atomic<float>* micP[2][8];
    std::array<juce::File, (size_t) tk::kAmps> captures; std::array<juce::File, 2> irs; std::array<std::array<float, 9>, (size_t) tk::kAmps> ampMem; juce::String loadedName, wantKey, loadedKey; int loadedAmp = -1; juce::ThreadPool pool { 1 }; juce::String cabKey[2]; int latencyNow = 0, asleep = 0; bool convIdle[2] { false, false }; float env = 0, heatEnv = 0, loCv = -1, hiCv = -1;
    std::array<float, 8192> tun {}; std::atomic<int> tunW { 0 }; std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true); int osNow = -1; std::unique_ptr<juce::PropertiesFile> settings;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KittyProcessor)
};
