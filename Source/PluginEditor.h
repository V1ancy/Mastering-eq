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
    float radius = 28.0f, centreY = 62.0f, valueY = 100.0f, valueW = 56.0f;
    bool bipolar = false;                 // the value arc starts from the middle
    std::function<bool()> cutting;        // the arc turns coral when the band cuts
};

// Stepped horizontal bar (sub, tilt and ultra): name and value above, one tick per step below.
class StepBar : public juce::Slider
{
public:
    explicit StepBar (const juce::String& n, bool centred) : name (n), centreTick (centred) { setup(); }
    void paint (juce::Graphics&) override;
    std::function<juce::String()> readout;
    juce::String name;
    bool centreTick, fromRight = false;   // fromRight: 0 sits at the right end and the bar fills towards the left
    void startFromRight();                // call once the attachment has set the range
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    void setup();
};

// All the switches of the facade: light rings (with a symbol beside them) and pills.
class FaceButton : public juce::ToggleButton
{
public:
    enum Kind { ring, icon, pill, warm };
    explicit FaceButton (Kind k, juce::Path sym = {}, juce::Colour c = juce::Colours::white, const juce::String& text = {});
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    Kind kind;
    juce::Path symbol, symbolOn;          // symbolOn: drawn instead when the button is on (shape of Low and High)
    juce::Colour led;
    juce::String extra;                   // small text after the symbol (gain match value)
};

class PillLook : public juce::LookAndFeel_V4
{
public:
    PillLook();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return ui::font (14.0f, 1); }
    juce::Font getPopupMenuFont() override { return ui::font (14.0f, 1); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return ui::font (14.0f, 1); }
    void drawComboBoxTextWhenNothingSelected (juce::Graphics&, juce::ComboBox&, juce::Label&) override;
};

class MasteringEqView : public juce::Component, private juce::Timer
{
public:
    explicit MasteringEqView (MasteringEqProcessor&);
    ~MasteringEqView() override;
    static constexpr int baseW = 1588, baseH = 528;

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
    void drawBackground (juce::Graphics&) const;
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
    std::unique_ptr<FaceButton> inBtn[2][deq::numBands], cutBtn[2][deq::numBands], swBtn[2][deq::numBands], soloBtn[2][deq::numBands];
    std::unique_ptr<ButtonAtt> inAtt[2][deq::numBands], cutAtt[2][deq::numBands], swAtt[2][deq::numBands];

    StepBar tiltBar { "tilt", true }, hpfBar { "sub", false }, lpfBar { "ultra", false };
    std::unique_ptr<SliderAtt> tiltAtt, hpfAtt, lpfAtt;
    FaceButton subMixBtn { FaceButton::pill, ui::symPhase() };
    std::unique_ptr<ButtonAtt> subMixAtt;

    StepKnob outKnob;
    std::unique_ptr<SliderAtt> outAtt;
    FaceButton warmBtn { FaceButton::warm, {}, ui::warmLo, "warm" }, msBtn { FaceButton::pill, {}, ui::on, "M/S" },
               linkBtn { FaceButton::pill, ui::symLink() }, matchBtn { FaceButton::pill, ui::symMatch() };
    std::unique_ptr<ButtonAtt> warmAtt, msAtt, linkAtt, matchAtt;
    juce::ComboBox calBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> calAtt;
    float heatShown = 0;

    juce::ComboBox presetBox;
    juce::TextButton abBtn[2], copyBtn, bypassBtn { "bypass" }, tipsBtn { "tips" };
    std::unique_ptr<ButtonAtt> bypassAtt, tipsAtt;

    juce::Image background;               // static part of the facade, kept at the screen resolution
    float backgroundScale = 0;
    juce::String tipText, defaultTip;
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
