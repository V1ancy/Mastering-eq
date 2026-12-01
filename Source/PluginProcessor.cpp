#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
const char* bandName[deq::numBands] = { "Low", "Bottom", "Middle", "Top", "High" };
const char* chanName[2] = { "L/M", "R/S" };
}

DvianceEqProcessor::DvianceEqProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
            for (auto& id : { ids::gain (c, b), ids::freq (c, b), ids::in (c, b), ids::sw (c, b) })
                apvts.addParameterListener (id, this);
    apvts.addParameterListener ("link", this);
}

DvianceEqProcessor::~DvianceEqProcessor()
{
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
            for (auto& id : { ids::gain (c, b), ids::freq (c, b), ids::in (c, b), ids::sw (c, b) })
                apvts.removeParameterListener (id, this);
    apvts.removeParameterListener ("link", this);
}

juce::AudioProcessorValueTreeState::ParameterLayout DvianceEqProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    StringArray gains;
    for (int i = 0; i < deq::numGain; ++i) gains.add (String::fromUTF8 (deq::gainLabel (deq::gainTable()[i], true).c_str()));

    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
        {
            StringArray freqs;
            for (int i = 0; i < deq::numFreq; ++i) freqs.add (String::fromUTF8 (deq::freqLabelLong (deq::freqTable (b)[i]).c_str()));
            const String n = String (chanName[c]) + " " + bandName[b];
            const String swName = (b == 0 || b == 4) ? " Cut" : " Narrow";
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::gain (c, b), 1 }, n + " Gain", gains, deq::gainZero));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::freq (c, b), 1 }, n + " Freq", freqs, deq::freqDefault[b]));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::in (c, b), 1 }, n + " In", true));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::sw (c, b), 1 }, n + swName, false));
        }

    auto db = AudioParameterFloatAttributes().withLabel ("dB");
    auto pct = AudioParameterFloatAttributes().withLabel ("%");
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Link", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "ms", 1 }, "M/S", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "warm", 1 }, "Warm", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "match", 1 }, "Gain Match", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "solo", 1 }, "Solo", StringArray { "Off", "Low", "Bottom", "Middle", "Top", "High" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "out", 1 }, "Output", NormalisableRange<float> (-12, 12, 0.5f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0, 100, 1), 100.0f, pct));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "tips", 1 }, "Tips", true));
    return layout;
}

// Link: both channels share the same settings. Copy on enable, then mirror every change.
void DvianceEqProcessor::parameterChanged (const juce::String& id, float)
{
    if (syncing) return;
    const bool link = apvts.getRawParameterValue ("link")->load() > 0.5f;
    if (! link) return;

    juce::ScopedValueSetter<bool> guard (syncing, true);
    auto copy = [this] (const juce::String& from, const juce::String& to)
    {
        auto* src = apvts.getParameter (from);
        auto* dst = apvts.getParameter (to);
        if (src && dst && dst->getValue() != src->getValue())
            dst->setValueNotifyingHost (src->getValue());
    };

    if (id == "link")
    {
        for (int b = 0; b < deq::numBands; ++b)
            for (auto f : { &ids::gain, &ids::freq, &ids::in, &ids::sw })
                copy ((*f) (0, b), (*f) (1, b));
        return;
    }
    // id like g03 / f13 / in12 / sw04 : channel digit is the one before the band digit
    const int len = id.length();
    if (len < 3) return;
    const int c = id[len - 2] - '0', b = id[len - 1] - '0';
    const juce::String prefix = id.dropLastCharacters (2);
    copy (prefix + juce::String (c) + juce::String (b), prefix + juce::String (1 - c) + juce::String (b));
}

void DvianceEqProcessor::updateEngineParams()
{
    auto v = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    deq::Params p;
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
        {
            p.ch[c].gain[b] = (int) v (ids::gain (c, b));
            p.ch[c].freq[b] = (int) v (ids::freq (c, b));
            p.ch[c].in[b] = v (ids::in (c, b)) > 0.5f;
            p.ch[c].sw[b] = v (ids::sw (c, b)) > 0.5f;
        }
    p.link = v ("link") > 0.5f;
    p.ms = v ("ms") > 0.5f;
    p.warm = v ("warm") > 0.5f;
    p.gainMatch = v ("match") > 0.5f;
    p.bypass = v ("bypass") > 0.5f;
    p.solo = (int) v ("solo") - 1;
    p.outDb = v ("out");
    p.mix = v ("mix") / 100.0;
    engine.setParams (p);
}

void DvianceEqProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    updateEngineParams();
    setLatencySamples (0);
}

bool DvianceEqProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void DvianceEqProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    updateEngineParams();
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() >= 2) engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
    else if (buffer.getNumChannels() == 1) engine.process (buffer.getWritePointer (0), nullptr, n);
}

void DvianceEqProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("editorScale", uiScale, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void DvianceEqProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            uiScale = juce::jlimit (0.6f, 1.6f, (float) (double) state.getProperty ("editorScale", 1.0));
            juce::ScopedValueSetter<bool> guard (syncing, true);
            apvts.replaceState (state);
        }
}

juce::StringArray DvianceEqProcessor::presetNames()
{
    return { juce::String::fromUTF8 ("Neutre"), juce::String::fromUTF8 ("Air de mastering"), juce::String::fromUTF8 ("Bus doux"),
             juce::String::fromUTF8 ("Voix présente"), juce::String::fromUTF8 ("Grave tenu"), juce::String::fromUTF8 ("Coupe-bas propre"),
             juce::String::fromUTF8 ("Creuser la boue") };
}

void DvianceEqProcessor::applyPreset (int index)
{
    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            prm->endChangeGesture();
        }
    };
    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto id = ranged->getParameterID();
            if (id == "tips" || id == "bypass") continue;
            ranged->beginChangeGesture();
            ranged->setValueNotifyingHost (ranged->getDefaultValue());
            ranged->endChangeGesture();
        }

    // gain index: 11 = 0 dB, 12 = +0.5, 13 = +1, 14 = +1.5, 15 = +2, 16 = +3 ... 10 = -0.5, 9 = -1, 8 = -1.5, 7 = -2, 6 = -3
    auto band = [&] (int b, int gainIdx, int freqIdx, bool sw = false)
    {
        set (ids::gain (0, b), (float) gainIdx); set (ids::freq (0, b), (float) freqIdx);
        if (sw) set (ids::sw (0, b), 1);
    };
    switch (index)
    {
        case 1: band (4, 14, 8); band (0, 12, 2); band (2, 10, 6); break;                 // air +1.5 @20k, +0.5 @30 Hz, -0.5 @1k
        case 2: band (0, 13, 5); band (3, 13, 4); band (2, 10, 3); set ("warm", 1); break; // bus: lows +1 @60, top +1 @3k, -0.5 @400, warm
        case 3: band (1, 9, 6); band (3, 15, 6); band (4, 14, 5); band (0, 11, 3, true); break; // voice: -1 @150, +2 @5k, air, cut 40 Hz
        case 4: band (0, 15, 4); band (1, 9, 7); break;                                    // low shelf +2 @50, -1 @200
        case 5: band (0, 11, 2, true); break;                                              // clean low cut 30 Hz
        case 6: band (1, 7, 8, true); band (2, 9, 3); break;                               // narrow -2 @250, -1 @400
        default: break;
    }
}

void DvianceEqProcessor::selectAB (int slot)
{
    if (slot == currentAB) return;
    abState[currentAB] = apvts.copyState();
    if (abState[slot].isValid())
    {
        const bool tips = apvts.getRawParameterValue ("tips")->load() > 0.5f;
        juce::ScopedValueSetter<bool> guard (syncing, true);
        apvts.replaceState (abState[slot].createCopy());
        if (auto* t = apvts.getParameter ("tips")) t->setValueNotifyingHost (tips ? 1.0f : 0.0f);
    }
    currentAB = slot;
}

void DvianceEqProcessor::copyToOtherSlot() { abState[1 - currentAB] = apvts.copyState(); }

juce::AudioProcessorEditor* DvianceEqProcessor::createEditor() { return new DvianceEqEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DvianceEqProcessor(); }
