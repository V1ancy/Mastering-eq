#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
const char* bandName[deq::numBands] = { "Low", "Bottom", "Middle", "Top", "High" };
const char* chanName[2] = { "L/M", "R/S" };
}

MasteringEqProcessor::MasteringEqProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

MasteringEqProcessor::~MasteringEqProcessor() { cancelPendingUpdate(); }

juce::AudioProcessorValueTreeState::ParameterLayout MasteringEqProcessor::createLayout()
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
            const String swName = (b == 0 || b == 4) ? " Filter" : " Narrow";
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::gain (c, b), 1 }, n + " Gain", gains, deq::gainZero));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::freq (c, b), 1 }, n + " Freq", freqs, deq::freqDefault[b]));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::in (c, b), 1 }, n + " In", true));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::sw (c, b), 1 }, n + swName, false));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::cut (c, b), 1 }, n + " Cut", false));
        }

    auto db = AudioParameterFloatAttributes().withLabel ("dB");
    auto pct = AudioParameterFloatAttributes().withLabel ("%");
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Link", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "ms", 1 }, "M/S", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "warm", 1 }, "Warm", false));
    StringArray cals;
    for (int i = 0; i < deq::numWarmCal; ++i) cals.add (String::fromUTF8 (("0 dBu = " + deq::gainLabel (deq::warmCalTable()[i]) + " dBFS").c_str()));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "warmcal", 1 }, "Warm Calibration", cals, deq::warmCalDefault));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "match", 1 }, "Gain Match", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "solo", 1 }, "Solo", StringArray { "Off", "Low", "Bottom", "Middle", "Top", "High" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "out", 1 }, "Output", NormalisableRange<float> (-12, 12, 0.5f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0, 100, 1), 100.0f, pct));
    StringArray tilts;
    for (int i = 0; i < deq::numTilt; ++i) tilts.add (String::fromUTF8 (deq::gainLabel (deq::tiltDb (i), true).c_str()));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "tilt", 1 }, "Tilt", tilts, deq::tiltZero));
    StringArray hpfs, lpfs;
    for (int i = 0; i < deq::numHpf; ++i) hpfs.add (i == 0 ? String ("Off") : String::fromUTF8 (deq::freqLabelLong (deq::hpfTable()[i]).c_str()));
    for (int i = 0; i < deq::numLpf; ++i) lpfs.add (i == 0 ? String ("Off") : String::fromUTF8 (deq::freqLabelLong (deq::lpfTable()[i]).c_str()));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "hpf", 1 }, "Sub Filter", hpfs, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lpf", 1 }, "Ultra Filter", lpfs, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "submix", 1 }, "Sub Mixed Phase", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "tips", 1 }, "Tips", true));
    return layout;
}

void MasteringEqProcessor::updateEngineParams()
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
            p.ch[c].cut[b] = v (ids::cut (c, b)) > 0.5f;
        }
    p.link = v ("link") > 0.5f;
    p.ms = v ("ms") > 0.5f;
    p.warm = v ("warm") > 0.5f;
    p.warmCal = (int) v ("warmcal");
    p.gainMatch = v ("match") > 0.5f;
    p.bypass = v ("bypass") > 0.5f;
    p.solo = (int) v ("solo") - 1;
    p.outDb = v ("out");
    p.mix = v ("mix") / 100.0;
    p.tilt = (int) v ("tilt");
    p.hpf = (int) v ("hpf");
    p.lpf = (int) v ("lpf");
    engine.setParams (p);
}

void MasteringEqProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    engine.prepare (sampleRate);
    updateEngineParams();
    subPhase.prepare ({ sampleRate, (juce::uint32) juce::jmax (1, samplesPerBlock), 2 });
    const int h = (int) apvts.getRawParameterValue ("hpf")->load();
    loadMixedPhaseIR (h);
    const bool mixed = apvts.getRawParameterValue ("submix")->load() > 0.5f;
    mixedOn.store (mixed); latencyIsMixed.store (mixed);
    setLatencySamples (mixed ? deq::mixedPhaseLength (sampleRate) / 2 : 0);
    wasMixed = mixed;
    dryLen = deq::mixedPhaseLength (sampleRate) / 2;
    dryRing.setSize (2, dryLen); dryRing.clear(); dryPos = 0;
    dryBlock.setSize (2, juce::jmax (1, samplesPerBlock)); dryBlock.clear();
}

void MasteringEqProcessor::loadMixedPhaseIR (int hpfIndex)
{
    const double fc = deq::hpfTable()[juce::jlimit (0, deq::numHpf - 1, hpfIndex)];
    const auto ir = deq::mixedPhaseIR (fc, sr);
    juce::AudioBuffer<float> b (1, (int) ir.size());
    b.copyFrom (0, 0, ir.data(), (int) ir.size());
    subPhase.loadImpulseResponse (std::move (b), sr, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    loadedHpf.store (hpfIndex);
}

void MasteringEqProcessor::handleAsyncUpdate()
{
    const int h = wantedHpf.load();
    if (h != loadedHpf.load()) loadMixedPhaseIR (h);
    const bool mixed = mixedOn.load();
    if (mixed != latencyIsMixed.load())
    {
        latencyIsMixed.store (mixed);
        setLatencySamples (mixed ? deq::mixedPhaseLength (sr) / 2 : 0);
    }
}

bool MasteringEqProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void MasteringEqProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    updateEngineParams();
    const int n = buffer.getNumSamples();

    // SUB mixed phase: correction FIR before the EQ (everything up to the Warm stage is linear,
    // so the order does not change the result)
    const bool mixed = apvts.getRawParameterValue ("submix")->load() > 0.5f;
    const int h = (int) apvts.getRawParameterValue ("hpf")->load();
    wantedHpf.store (h);
    if (mixed != mixedOn.load() || (mixed && h != loadedHpf.load())) { mixedOn.store (mixed); triggerAsyncUpdate(); }
    const int nch = juce::jmin (2, buffer.getNumChannels());
    if (nch == 0 || n == 0) return;

    // the dry copy always runs (cheap), so it is already filled when the FIR is switched on
    if (dryBlock.getNumSamples() < n) dryBlock.setSize (2, n, false, false, true);   // host exceeded its announced block size
    for (int c = 0; c < nch; ++c)
    {
        const float* in = buffer.getReadPointer (c);
        float* ring = dryRing.getWritePointer (c);
        float* out = dryBlock.getWritePointer (c);
        int pos = dryPos;
        for (int i = 0; i < n; ++i) { out[i] = ring[pos]; ring[pos] = in[i]; if (++pos >= dryLen) pos = 0; }
    }
    dryPos = (dryPos + n) % dryLen;

    if (mixed)
    {
        if (! wasMixed) subPhase.reset();   // no stale history from the last time it ran
        juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
        subPhase.process (juce::dsp::ProcessContextReplacing<float> (block));
    }
    if (mixed != wasMixed)
        buffer.applyGainRamp (0, juce::jmin (n, 256), 0.0f, 1.0f);   // the timing jumps when the FIR is toggled: soften it
    wasMixed = mixed;

    const float* dL = mixed ? dryBlock.getReadPointer (0) : nullptr;
    const float* dR = mixed && nch > 1 ? dryBlock.getReadPointer (1) : nullptr;
    if (nch >= 2) engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, dL, dR);
    else engine.process (buffer.getWritePointer (0), nullptr, n, dL, nullptr);
}

void MasteringEqProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("editorScale", uiScale, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void MasteringEqProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            uiScale = juce::jlimit (0.6f, 1.6f, (float) (double) state.getProperty ("editorScale", 1.0));
            apvts.replaceState (state);
        }
}

juce::StringArray MasteringEqProcessor::presetNames()
{
    return { juce::String::fromUTF8 ("Neutre"), juce::String::fromUTF8 ("Air de mastering"), juce::String::fromUTF8 ("Bus doux"),
             juce::String::fromUTF8 ("Voix présente"), juce::String::fromUTF8 ("Grave tenu"), juce::String::fromUTF8 ("Coupe-bas propre"),
             juce::String::fromUTF8 ("Creuser la boue") };
}

void MasteringEqProcessor::applyPreset (int index)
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
            if (id == "tips" || id == "bypass" || id == "warmcal" || id == "submix") continue;   // calibration is a studio setting, not part of a preset
            ranged->beginChangeGesture();
            ranged->setValueNotifyingHost (ranged->getDefaultValue());
            ranged->endChangeGesture();
        }

    // gain index: 0 = 0 dB, 1 = 0.5, 2 = 1, 3 = 1.5, 4 = 2, 6 = 3 ... 14 = 7, 15 = 8 ... 22 = 15
    auto band = [&] (int b, int gainIdx, int freqIdx, bool cut = false, bool sw = false)
    {
        set (ids::gain (0, b), (float) gainIdx); set (ids::freq (0, b), (float) freqIdx);
        if (cut) set (ids::cut (0, b), 1);
        if (sw) set (ids::sw (0, b), 1);
    };
    switch (index)
    {
        case 1: band (4, 3, 8); band (0, 1, 2); band (2, 1, 6, true); break;                    // air +1.5 @20k, +0.5 @30 Hz, -0.5 @1k
        case 2: band (0, 2, 5); band (3, 2, 4); band (2, 1, 3, true); set ("warm", 1); break;   // bus: +1 @60, +1 @3k, -0.5 @400, warm
        case 3: band (1, 2, 6, true); band (3, 4, 6); band (4, 3, 5); band (0, 0, 3, false, true); break; // voice: -1 @150, +2 @5k, +1.5 @12k, low cut 40 Hz
        case 4: band (0, 4, 4); band (1, 2, 7, true); break;                                    // +2 @50, -1 @200
        case 5: band (0, 0, 2, false, true); break;                                             // clean low cut 30 Hz
        case 6: band (1, 4, 8, true, true); band (2, 2, 3, true); break;                        // narrow -2 @250, -1 @400
        default: break;
    }
}

void MasteringEqProcessor::selectAB (int slot)
{
    if (slot == currentAB) return;
    abState[currentAB] = apvts.copyState();
    if (abState[slot].isValid())
    {
        const bool tips = apvts.getRawParameterValue ("tips")->load() > 0.5f;
        apvts.replaceState (abState[slot].createCopy());
        if (auto* t = apvts.getParameter ("tips")) t->setValueNotifyingHost (tips ? 1.0f : 0.0f);
    }
    currentAB = slot;
}

void MasteringEqProcessor::copyToOtherSlot() { abState[1 - currentAB] = apvts.copyState(); }

juce::AudioProcessorEditor* MasteringEqProcessor::createEditor() { return new MasteringEqEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MasteringEqProcessor(); }
