// Renders the editor to PNG at 2x and runs audio through the full processor (no window needed)
#include "../Source/PluginProcessor.h"
#define private public
#include "../Source/PluginEditor.h"
#undef private
#include <juce_gui_basics/juce_gui_basics.h>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (2, 2, 48000, 512);
    p->prepareToPlay (48000, 512);
    auto* dp = static_cast<MasteringEqProcessor*> (p.get());
    dp->applyPreset (argc > 2 ? juce::String (argv[2]).getIntValue() : 3);
    for (int i = 3; i < argc; ++i)   // id=value: set one parameter
        if (juce::String kv (argv[i]); kv.contains ("="))
            if (auto* q = dp->apvts.getParameter (kv.upToFirstOccurrenceOf ("=", false, false)))
                q->setValueNotifyingHost (q->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    if (argc > 3 && ! juce::String (argv[3]).contains ("=")) { dp->apvts.getParameter ("warm")->setValueNotifyingHost (1.0f); dp->apvts.getParameter ("match")->setValueNotifyingHost (1.0f); dp->apvts.getParameter ("solo")->setValueNotifyingHost (dp->apvts.getParameter ("solo")->convertTo0to1 (3)); }
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; juce::Random rnd (3);
    for (int blk = 0; blk < 300; ++blk) {
        for (int i = 0; i < 512; ++i) { float a = rnd.nextFloat() - 0.5f; buf.setSample (0, i, a * 0.5f); buf.setSample (1, i, a * 0.4f); }
        p->processBlock (buf, midi);
    }
    float peak = buf.getMagnitude (0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto& v = static_cast<MasteringEqEditor*> (ed.get())->view;
    v.timerCallback();
    std::printf ("editor %dx%d  out peak %.3f\n", ed->getWidth(), ed->getHeight(), peak);
    const float sc = 2.0f;
    juce::Image img (juce::Image::ARGB, (int) (v.getWidth() * sc), (int) (v.getHeight() * sc), true);
    { juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (sc)); v.paintEntireComponent (g, true); }
    juce::File out (argc > 1 ? argv[1] : "/tmp/ui.png"); out.deleteFile();
    juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
    ed.reset(); p.reset();
    return 0;
}
