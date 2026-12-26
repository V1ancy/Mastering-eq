#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Engine.h"

namespace ids
{
inline juce::String gain (int c, int b) { return "g" + juce::String (c) + juce::String (b); }
inline juce::String freq (int c, int b) { return "f" + juce::String (c) + juce::String (b); }
inline juce::String in (int c, int b)   { return "in" + juce::String (c) + juce::String (b); }
// Low and High: bell instead of shelf (a new ID: up to 0.4.2 "sw00" and "sw04" were resonant cuts). Others: narrow
inline juce::String sw (int c, int b)   { return (b == 0 || b == 4 ? "bell" : "sw") + juce::String (c) + juce::String (b); }
inline juce::String cut (int c, int b)  { return "cut" + juce::String (c) + juce::String (b); }
}

class MasteringEqProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    MasteringEqProcessor();
    ~MasteringEqProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Mastering EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    static juce::StringArray presetNames();
    void applyPreset (int index);

    void selectAB (int slot);
    void copyToOtherSlot();
    int currentAB = 0;
    juce::ValueTree abState[2];

    float uiScale = 1.0f;

    juce::AudioProcessorValueTreeState apvts;
    deq::Engine engine;

private:
    void updateEngineParams();
    template <typename Sample> void processAny (juce::AudioBuffer<Sample>&, juce::AudioBuffer<Sample>& dry);

    struct Raw
    {
        using P = std::atomic<float>*;
        struct B { P gain, freq, in, sw, cut; } band[2][deq::numBands] {};
        P link {}, ms {}, warm {}, warmCal {}, match {}, bypass {}, solo {}, out {}, tilt {}, hpf {}, lpf {}, subMix {};
    } prm;
    void handleAsyncUpdate() override;   // SUB mixed phase: IR design + latency, on the message thread
    static void convertOldFilters (juce::ValueTree&);
    static juce::AudioBuffer<float> designMixedPhaseIR (int hpfIndex, double sampleRate);
    void installMixedPhaseIR (juce::AudioBuffer<float>&&, int hpfIndex);
    void collectMixedPhaseIR();

    // JUCE's Convolution must only be driven by one thread at a time, loading included: the
    // message thread designs the response and leaves it here, the audio thread picks it up.
    struct IrMail { juce::SpinLock lock; juce::AudioBuffer<float> ir; int hpf = -1; double rate = 0; } irMail;

    // SUB mixed phase: phase-correction FIR, zero-latency partitioned convolution (the latency
    // is the pure delay inside the IR, reported to the host)
    juce::dsp::Convolution subPhase { juce::dsp::Convolution::NonUniform { 512 } };
    std::atomic<double> sr { 48000 };
    // latency-aligned copy of the input for a clean Bypass while the FIR runs
    juce::AudioBuffer<double> dryRing, dryBlockD;
    juce::AudioBuffer<float> dryBlock, firBlock;
    int dryPos = 0, dryLen = 1;
    bool wasMixed = false;
    std::atomic<int> loadedHpf { -1 }, wantedHpf { 0 };
    std::atomic<bool> mixedOn { false }, latencyIsMixed { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasteringEqProcessor)
};
