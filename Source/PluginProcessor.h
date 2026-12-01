#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"

namespace ids
{
inline juce::String gain (int c, int b) { return "g" + juce::String (c) + juce::String (b); }
inline juce::String freq (int c, int b) { return "f" + juce::String (c) + juce::String (b); }
inline juce::String in (int c, int b)   { return "in" + juce::String (c) + juce::String (b); }
inline juce::String sw (int c, int b)   { return "sw" + juce::String (c) + juce::String (b); }
}

class DvianceEqProcessor : public juce::AudioProcessor,
                           private juce::AudioProcessorValueTreeState::Listener
{
public:
    DvianceEqProcessor();
    ~DvianceEqProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "DVIANCE EQ"; }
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
    void parameterChanged (const juce::String& id, float value) override;
    void updateEngineParams();
    bool syncing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DvianceEqProcessor)
};
