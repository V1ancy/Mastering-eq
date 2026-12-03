#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Look.h"

// Stepped rotary knob with its engraved scale and value readout drawn around it.
class StepKnob : public juce::Slider
{
public:
    StepKnob();
    void paint (juce::Graphics&) override;

    int steps = 23;
    std::vector<std::pair<int, juce::String>> labels;   // step index -> scale text
    std::function<std::pair<juce::String, juce::String>()> readout;   // value, unit
    float radius = 30.0f;
    bool onPanel = true;   // panel colours (green) or capsule colours (silver)
};

// Small stepped horizontal bar engraved in the faceplate (tilt, sub and ultra filters): name +
// value on the left, a recessed slot with one tick per step and a silver thumb.
class StepBar : public juce::Slider
{
public:
    explicit StepBar (const juce::String& n, bool centred) : name (n), centreTick (centred) { setup(); }
    void paint (juce::Graphics&) override;
    std::function<juce::String()> readout;
    juce::String name;
    bool centreTick;
    float textW = 74.0f;
private:
    void setup();
};

class LedButton : public juce::ToggleButton
{
public:
    LedButton (const juce::String& label, juce::Colour led, bool onPanel = true);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    juce::Colour led;
    bool onPanel;
    float radius = 12.0f;
};

class PillLook : public juce::LookAndFeel_V4
{
public:
    PillLook();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return ui::font (10.5f, 2); }
    juce::Font getPopupMenuFont() override { return ui::font (13.0f, 1); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return ui::font (10.5f, 2); }
};

class MasteringEqView : public juce::Component, private juce::Timer
{
public:
    explicit MasteringEqView (MasteringEqProcessor&);
    ~MasteringEqView() override;
    static constexpr int baseW = 1600, baseH = 500;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    float param (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float value);
    juce::Path panelPath (bool left) const;
    juce::Path capsulePath() const;
    void setTip (juce::Component&, const juce::String&);
    float bandX (int side, int band) const;
    int srcChannel (int c) const;
    void attachChannels();

    MasteringEqProcessor& proc;
    PillLook pillLook;

    StepKnob gainKnob[2][deq::numBands], freqKnob[2][deq::numBands];
    std::unique_ptr<SliderAtt> gainAtt[2][deq::numBands], freqAtt[2][deq::numBands];
    std::unique_ptr<LedButton> inBtn[2][deq::numBands], cutBtn[2][deq::numBands], swBtn[2][deq::numBands], soloBtn[2][deq::numBands];
    std::unique_ptr<ButtonAtt> inAtt[2][deq::numBands], cutAtt[2][deq::numBands], swAtt[2][deq::numBands];

    StepBar tiltBar { "TILT", true }, hpfBar { "SUB", false }, lpfBar { "ULTRA", false };
    std::unique_ptr<SliderAtt> tiltAtt, hpfAtt, lpfAtt;
    juce::TextButton subMixBtn { juce::String::fromUTF8 ("MIXTE") };
    std::unique_ptr<ButtonAtt> subMixAtt;

    StepKnob outKnob, mixKnob;
    std::unique_ptr<SliderAtt> outAtt, mixAtt;
    LedButton warmBtn { "WARM", ui::ledBlue, false }, msBtn { "M/S", ui::ledBlue, false },
              linkBtn { "LINK", ui::ledWhite, false }, matchBtn { "MATCH", ui::ledAmber, false };
    std::unique_ptr<ButtonAtt> warmAtt, msAtt, linkAtt, matchAtt;
    juce::ComboBox calBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> calAtt;
    float heatShown = 0;

    juce::ComboBox presetBox;
    juce::TextButton abBtn[2], copyBtn, bypassBtn { "Bypass" }, tipsBtn { "Tips" };
    std::unique_ptr<ButtonAtt> bypassAtt, tipsAtt;

    juce::String tipText, defaultTip;
    float gmShown = 0;
    bool lastMs = false, lastLink = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasteringEqView)
};

class MasteringEqEditor : public juce::AudioProcessorEditor
{
public:
    explicit MasteringEqEditor (MasteringEqProcessor& p) : AudioProcessorEditor (&p), proc (p), view (p)
    {
        const float scale = juce::jlimit (0.6f, 1.6f, proc.uiScale);
        addAndMakeVisible (view);
        setResizable (true, true);
        setResizeLimits ((int) (MasteringEqView::baseW * 0.6f), (int) (MasteringEqView::baseH * 0.6f),
                         (int) (MasteringEqView::baseW * 1.6f), (int) (MasteringEqView::baseH * 1.6f));
        if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) MasteringEqView::baseW / MasteringEqView::baseH);
        setSize ((int) std::round (MasteringEqView::baseW * scale), (int) std::round (MasteringEqView::baseH * scale));
        ready = true;
    }
    void resized() override
    {
        const float s = (float) getWidth() / (float) MasteringEqView::baseW;
        view.setTransform (juce::AffineTransform::scale (s));
        if (ready) proc.uiScale = s;
    }
    bool ready = false;
    MasteringEqProcessor& proc;
    MasteringEqView view;
};
