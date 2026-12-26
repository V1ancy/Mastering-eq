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
    // direct pointers: the audio thread never builds an ID string (no allocation there)
    auto raw = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
            prm.band[c][b] = { raw (ids::gain (c, b)), raw (ids::freq (c, b)), raw (ids::in (c, b)), raw (ids::sw (c, b)), raw (ids::cut (c, b)) };
    prm.link = raw ("link"); prm.ms = raw ("ms"); prm.warm = raw ("warm"); prm.warmCal = raw ("warmcal"); prm.match = raw ("match");
    prm.bypass = raw ("bypass"); prm.solo = raw ("solo"); prm.out = raw ("out"); prm.tilt = raw ("tilt");
    prm.hpf = raw ("hpf"); prm.lpf = raw ("lpf"); prm.subMix = raw ("submix");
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
            const String swName = (b == 0 || b == 4) ? " Bell" : " Narrow";
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::gain (c, b), 1 }, n + " Gain", gains, deq::gainZero));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::freq (c, b), 1 }, n + " Freq", freqs, deq::freqDefault[b]));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::in (c, b), 1 }, n + " In", true));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::sw (c, b), b == 0 || b == 4 ? 2 : 1 }, n + swName, false));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::cut (c, b), 1 }, n + " Cut", false));
        }

    auto db = AudioParameterFloatAttributes().withLabel ("dB");
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Link", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "ms", 1 }, "M/S", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "warm", 1 }, "Warm", false));
    StringArray cals;
    for (int i = 0; i < deq::numWarmCal; ++i) cals.add (String::fromUTF8 (("0 dBu = " + deq::gainLabel (deq::warmCalTable()[i]) + " dBFS").c_str()));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "warmcal", 1 }, "Warm Calibration", cals, deq::warmCalDefault));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "match", 1 }, "Gain Match", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "solo", 1 }, "Solo", StringArray { "Off", "Low", "Bottom", "Middle", "Top", "High" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "out", 1 }, "Output", NormalisableRange<float> (-12, 12, 0.5f), 0.0f, db));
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
    auto v = [] (const std::atomic<float>* x) { return x->load (std::memory_order_relaxed); };
    deq::Params p;
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
        {
            p.ch[c].gain[b] = (int) v (prm.band[c][b].gain);
            p.ch[c].freq[b] = (int) v (prm.band[c][b].freq);
            p.ch[c].in[b] = v (prm.band[c][b].in) > 0.5f;
            p.ch[c].sw[b] = v (prm.band[c][b].sw) > 0.5f;
            p.ch[c].cut[b] = v (prm.band[c][b].cut) > 0.5f;
        }
    p.link = v (prm.link) > 0.5f;
    p.ms = v (prm.ms) > 0.5f;
    p.warm = v (prm.warm) > 0.5f;
    p.warmCal = (int) v (prm.warmCal);
    p.gainMatch = v (prm.match) > 0.5f;
    p.bypass = v (prm.bypass) > 0.5f;
    p.solo = (int) v (prm.solo) - 1;
    p.outDb = v (prm.out);
    p.tilt = (int) v (prm.tilt);
    p.hpf = (int) v (prm.hpf);
    p.lpf = (int) v (prm.lpf);
    engine.setParams (p);
}

void MasteringEqProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    engine.prepare (sampleRate);
    if (isNonRealtime()) engine.waitForTable();   // offline bounce: exact curves for every automated step
    updateEngineParams();
    subPhase.prepare ({ sampleRate, (juce::uint32) juce::jmax (1, samplesPerBlock), 2 });
    const int h = (int) apvts.getRawParameterValue ("hpf")->load();
    { const juce::SpinLock::ScopedLockType lock (irMail.lock); irMail.hpf = -1; }
    installMixedPhaseIR (designMixedPhaseIR (h, sampleRate), h);
    const bool mixed = apvts.getRawParameterValue ("submix")->load() > 0.5f;
    mixedOn.store (mixed); latencyIsMixed.store (mixed);
    setLatencySamples (deq::Engine::latency() + (mixed ? deq::mixedPhaseLength (sampleRate) / 2 : 0));
    wasMixed = mixed;
    dryLen = deq::mixedPhaseLength (sampleRate) / 2;
    dryRing.setSize (2, dryLen); dryRing.clear(); dryPos = 0;
    for (auto* b : { &dryBlock, &firBlock }) { b->setSize (2, juce::jmax (1, samplesPerBlock)); b->clear(); }
    dryBlockD.setSize (2, juce::jmax (1, samplesPerBlock)); dryBlockD.clear();
}

juce::AudioBuffer<float> MasteringEqProcessor::designMixedPhaseIR (int hpfIndex, double sampleRate)
{
    const auto ir = deq::mixedPhaseIR (deq::hpfTable()[juce::jlimit (0, deq::numHpf - 1, hpfIndex)], sampleRate);
    juce::AudioBuffer<float> b (1, (int) ir.size());
    b.copyFrom (0, 0, ir.data(), (int) ir.size());
    return b;
}

// audio thread, or prepareToPlay (the host never runs both at once)
void MasteringEqProcessor::installMixedPhaseIR (juce::AudioBuffer<float>&& ir, int hpfIndex)
{
    subPhase.loadImpulseResponse (std::move (ir), sr, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    loadedHpf.store (hpfIndex);
}

void MasteringEqProcessor::collectMixedPhaseIR()
{
    const juce::SpinLock::ScopedTryLockType lock (irMail.lock);   // busy: next block
    if (! lock.isLocked() || irMail.hpf < 0) return;
    if (juce::exactlyEqual (irMail.rate, sr.load())) installMixedPhaseIR (std::move (irMail.ir), irMail.hpf);
    irMail.hpf = -1;
}

void MasteringEqProcessor::handleAsyncUpdate()
{
    const int h = wantedHpf.load();
    const double rate = sr.load();
    bool waiting = false;
    {
        const juce::SpinLock::ScopedLockType lock (irMail.lock);
        waiting = irMail.hpf == h && juce::exactlyEqual (irMail.rate, rate);
    }
    if (h != loadedHpf.load() && ! waiting)
    {
        auto ir = designMixedPhaseIR (h, rate);
        const juce::SpinLock::ScopedLockType lock (irMail.lock);
        std::swap (irMail.ir, ir);
        irMail.hpf = h; irMail.rate = rate;
    }
    const bool mixed = mixedOn.load();
    if (mixed != latencyIsMixed.load())
    {
        latencyIsMixed.store (mixed);
        setLatencySamples (deq::Engine::latency() + (mixed ? deq::mixedPhaseLength (sr) / 2 : 0));
    }
}

bool MasteringEqProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void MasteringEqProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { processAny (buffer, dryBlock); }
void MasteringEqProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&) { processAny (buffer, dryBlockD); }

template <typename Sample>
void MasteringEqProcessor::processAny (juce::AudioBuffer<Sample>& buffer, juce::AudioBuffer<Sample>& dry)
{
    juce::ScopedNoDenormals noDenormals;
    updateEngineParams();
    const int n = buffer.getNumSamples();

    // SUB mixed phase: correction FIR before the EQ. The FIR and the SUB high-pass are both linear
    // and come first, so the Warm inductor (Low/Bottom boosts) already sees the corrected lows.
    const bool mixed = prm.subMix->load() > 0.5f;
    const int h = (int) prm.hpf->load();
    wantedHpf.store (h);
    if (mixed != mixedOn.load() || (mixed && h != loadedHpf.load())) { mixedOn.store (mixed); triggerAsyncUpdate(); }
    const int nch = juce::jmin (2, buffer.getNumChannels());
    if (nch == 0 || n == 0) return;

    // the dry copy always runs (cheap), so it is already filled when the FIR is switched on
    if (dry.getNumSamples() < n) dry.setSize (2, n, false, false, true);   // host exceeded its announced block size
    for (int c = 0; c < nch; ++c)
    {
        const Sample* in = buffer.getReadPointer (c);
        double* ring = dryRing.getWritePointer (c);
        Sample* out = dry.getWritePointer (c);
        int pos = dryPos;
        for (int i = 0; i < n; ++i) { out[i] = (Sample) ring[pos]; ring[pos] = in[i]; if (++pos >= dryLen) pos = 0; }
    }
    dryPos = (dryPos + n) % dryLen;

    if (mixed)
    {
        collectMixedPhaseIR();
        if (! wasMixed) subPhase.reset();   // no stale history from the last time it ran
        // the correction FIR runs in 32-bit float; everything else follows the host precision
        if constexpr (std::is_same_v<Sample, float>)
        {
            juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
            subPhase.process (juce::dsp::ProcessContextReplacing<float> (block));
        }
        else
        {
            if (firBlock.getNumSamples() < n) firBlock.setSize (2, n, false, false, true);
            for (int c = 0; c < nch; ++c) for (int i = 0; i < n; ++i) firBlock.setSample (c, i, (float) buffer.getSample (c, i));
            juce::dsp::AudioBlock<float> block (firBlock.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
            subPhase.process (juce::dsp::ProcessContextReplacing<float> (block));
            for (int c = 0; c < nch; ++c) for (int i = 0; i < n; ++i) buffer.setSample (c, i, (double) firBlock.getSample (c, i));
        }
    }
    if (mixed != wasMixed)
        buffer.applyGainRamp (0, juce::jmin (n, 256), (Sample) 0, (Sample) 1);   // the timing jumps when the FIR is toggled: soften it
    wasMixed = mixed;

    const Sample* dL = mixed ? dry.getReadPointer (0) : nullptr;
    const Sample* dR = mixed && nch > 1 ? dry.getReadPointer (1) : nullptr;
    if (nch >= 2) engine.process<Sample> (buffer.getWritePointer (0), buffer.getWritePointer (1), n, dL, dR);
    else engine.process<Sample> (buffer.getWritePointer (0), nullptr, n, dL, nullptr);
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
            convertOldFilters (state);
            apvts.replaceState (state);
        }
}

// Up to 0.4.2, Low and High could turn into resonant cuts. A session that used one opens with that band switched off (its gain was
// a resonance, it must not come back as a boost); when Sub or Ultra has the same frequency, it takes over.
void MasteringEqProcessor::convertOldFilters (juce::ValueTree& state)
{
    auto find = [&] (const juce::String& id) { return state.getChildWithProperty ("id", id); };
    auto get = [&] (const juce::String& id, double fallback) { auto t = find (id); return t.isValid() ? (double) t.getProperty ("value", fallback) : fallback; };
    auto put = [&] (const juce::String& id, double v)
    {
        auto t = find (id);
        if (! t.isValid()) { t = juce::ValueTree ("PARAM"); t.setProperty ("id", id, nullptr); state.appendChild (t, nullptr); }
        t.setProperty ("value", v, nullptr);
    };
    if (find (ids::sw (0, 0)).isValid()) return;
    const int channels = get ("link", 1) > 0.5 ? 1 : 2;
    for (int c = 0; c < 2; ++c)
        for (int b : { 0, 4 })
        {
            if (get ("sw" + juce::String (c) + juce::String (b), 0) < 0.5) continue;
            const bool heard = c < channels && get (ids::in (c, b), 1) > 0.5;
            put (ids::in (c, b), 0);
            if (! heard) continue;
            const double f = deq::freqTable (b)[juce::jlimit (0, deq::numFreq - 1, (int) get (ids::freq (c, b), deq::freqDefault[b]))];
            const juce::String bar = b == 0 ? "hpf" : "lpf";
            const double* t = b == 0 ? deq::hpfTable() : deq::lpfTable();
            for (int i = 1; i < (b == 0 ? deq::numHpf : deq::numLpf); ++i)
                if (juce::exactlyEqual (t[i], f) && get (bar, 0) < 0.5) put (bar, i);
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
        if (auto* target = apvts.getParameter (id))
        {
            target->beginChangeGesture();
            target->setValueNotifyingHost (target->convertTo0to1 (value));
            target->endChangeGesture();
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
        case 3: band (1, 2, 6, true); band (3, 4, 6); band (4, 3, 5); set ("hpf", 8); break;               // voice: -1 @150, +2 @5k, +1.5 @12k, sub 30 Hz
        case 4: band (0, 4, 4); band (1, 2, 7, true); break;                                    // +2 @50, -1 @200
        case 5: set ("hpf", 8); break;                                                          // clean low cut 30 Hz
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
