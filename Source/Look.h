// Mastering EQ - visual style "ivoire & vert sapin": brushed ivory faceplate, forest-green recessed
// panels, silver knurled knobs with engraved stepped scales, domed LED buttons, Inter typeface.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace ui
{
// faceplate
const juce::Colour faceTop (0xffe7e3d9), faceMid (0xffd9d4c8), faceBot (0xffcdc7ba);
const juce::Colour engrave (0xff2f3135), engraveSoft (0xff5a5650), rimLight (0xffa9a398);
// panels
const juce::Colour panelTop (0xff285a44), panelMid (0xff204a38), panelBot (0xff163829);
const juce::Colour panelInk (0xfff2f5ef), panelTick (0xffd4e5d8), panelSub (0xffa8c6b2), panelLed (0xffcfe1d4);
// capsule
const juce::Colour capTop (0xffe9eaec), capMid (0xffb9bcc1), capBot (0xff8d9096), capInk (0xff2a2c30), capSub (0xff3a3c40);
// leds
const juce::Colour ledWhite (0xffffffff), ledRed (0xffef4a3c), ledAmber (0xfff0a93c), ledBlue (0xff3f8ef0);
const juce::Colour cream (0xffe9e0cc), amberInk (0xff7a4a10);

struct Fonts
{
    juce::Typeface::Ptr light, regular, medium, semibold;
    static Fonts& get() { static Fonts f; return f; }
private:
    Fonts()
    {
        light    = juce::Typeface::createSystemTypefaceFor (BinaryData::InterLight_otf,    BinaryData::InterLight_otfSize);
        regular  = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_otf,  BinaryData::InterRegular_otfSize);
        medium   = juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_otf,   BinaryData::InterMedium_otfSize);
        semibold = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_otf, BinaryData::InterSemiBold_otfSize);
    }
};

// weight: 0 light, 1 regular, 2 medium, 3 semibold
inline juce::Font font (float height, int weight = 1, float kerning = 0.0f)
{
    auto& f = Fonts::get();
    auto t = weight == 0 ? f.light : weight == 1 ? f.regular : weight == 2 ? f.medium : f.semibold;
    return juce::Font (juce::FontOptions (t).withHeight (height).withKerningFactor (kerning));
}

inline juce::Point<float> polar (juce::Point<float> c, float r, float angle)   // angle 0 = 12 o'clock, clockwise
{
    return { c.x + r * std::sin (angle), c.y - r * std::cos (angle) };
}

// engraved text: dark letters with a light lower lip
inline void engraved (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j,
                      juce::Colour ink = engrave, float alphaLip = 0.45f)
{
    g.setColour (juce::Colours::white.withAlpha (alphaLip));
    g.drawText (t, r.translated (0, 1.0f), j, false);
    g.setColour (ink);
    g.drawText (t, r, j, false);
}

// silver knob with knurled skirt, bevel, domed cap, highlight and soft drop shadow
inline void drawSilverKnob (juce::Graphics& g, juce::Point<float> c, float R, float angle, juce::Colour shadowCol)
{
    using namespace juce;
    // soft shadow
    for (int i = 6; i >= 1; --i)
    {
        const float s = (float) i;
        g.setColour (shadowCol.withAlpha (0.10f));
        g.fillEllipse (c.x - R - s * 0.6f + 2, c.y - R - s * 0.4f + 6, 2 * R + s * 1.2f, 2 * R + s * 0.8f);
    }
    // skirt
    ColourGradient skirt (Colour (0xfff7f8f9), c.x - R * 0.35f, c.y - R, Colour (0xff4c4f55), c.x + R * 0.35f, c.y + R, false);
    skirt.addColour (0.45, Colour (0xffb7bbc1));
    skirt.addColour (0.75, Colour (0xff7a7e85));
    g.setGradientFill (skirt);
    g.fillEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
    g.setColour (Colour (0xff33363b));
    g.drawEllipse (c.x - R, c.y - R, 2 * R, 2 * R, 1.0f);
    // knurling
    g.setColour (Colours::black.withAlpha (0.22f));
    for (int d = 0; d < 360; d += 8)
    {
        const float a = degreesToRadians ((float) d);
        g.drawLine (Line<float> (polar (c, R - 0.5f, a), polar (c, R - 4.5f, a)), 1.0f);
    }
    // bevel + cap
    const float rc = R * 0.68f;
    ColourGradient bevel (Colour (0xff5e6168), c.x, c.y - rc - 2, Colour (0xfff2f3f5), c.x, c.y + rc + 2, false);
    g.setGradientFill (bevel);
    g.fillEllipse (c.x - rc - 2, c.y - 1 - rc - 2, 2 * (rc + 2), 2 * (rc + 2));
    ColourGradient cap (Colour (0xffffffff), c.x - rc * 0.16f, c.y - 1.5f - rc * 0.32f, Colour (0xff9ea2a8), c.x + rc * 0.7f, c.y + rc * 0.8f, true);
    cap.addColour (0.55, Colour (0xffd9dce0));
    g.setGradientFill (cap);
    g.fillEllipse (c.x - rc, c.y - 1.5f - rc, 2 * rc, 2 * rc);
    // specular highlight
    g.setColour (Colours::white.withAlpha (0.55f));
    g.fillEllipse (c.x - rc * 0.25f - rc * 0.5f, c.y - rc * 0.45f - rc * 0.28f - 1.5f, rc, rc * 0.56f);
    // pointer
    g.setColour (Colour (0xff1c1e22));
    const Point<float> cc (c.x, c.y - 1.5f);
    g.drawLine (Line<float> (polar (cc, R * 0.22f, angle), polar (cc, R - 2.0f, angle)), 2.6f);
}

// domed LED push button (ring lights up when on)
inline void drawLedButton (juce::Graphics& g, juce::Point<float> c, float r, bool on, juce::Colour led, bool hover)
{
    using namespace juce;
    // drop shadow
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillEllipse (c.x - r, c.y - r + 3, 2 * r, 2 * r);
    if (on)
    {
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (led.withAlpha (0.12f));
            const float e = r + 2.0f * i;
            g.fillEllipse (c.x - e, c.y - e, 2 * e, 2 * e);
        }
    }
    // ring
    g.setColour (on ? led : Colour (0xff2b2d31));
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    // dome
    const float d = r - 2.0f;
    ColourGradient dome (Colour (hover ? 0xff8a8d93 : 0xff7a7d83), c.x - d * 0.25f, c.y - d * 0.45f,
                         Colour (0xff111214), c.x + d * 0.6f, c.y + d * 0.9f, true);
    dome.addColour (0.35, Colour (0xff3a3c40));
    g.setGradientFill (dome);
    g.fillEllipse (c.x - d, c.y - d, 2 * d, 2 * d);
    g.setColour (Colours::white.withAlpha (0.18f));
    g.fillEllipse (c.x - d * 0.55f, c.y - d * 0.75f, d * 0.9f, d * 0.5f);
}
} // namespace ui
