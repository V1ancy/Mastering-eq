// Mastering EQ - pale green faceplate, darker green curved panels, smooth satin grey knobs seen
// slightly from the side, light rings and engraved symbols after the elysia museq. Outfit typeface (SIL OFL 1.1).
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace ui
{
const juce::Colour faceA (0xfff4f9e3), faceB (0xffe6f2ca), faceC (0xffd2e8c0);        // faceplate
const juce::Colour panA (0xffa6cd7d), panB (0xff74b07c);                             // panels
const juce::Colour lensA (0xfffbfdf2), lensB (0xffebf4d8), lensC (0xffcfe3b8);         // middle capsule
const juce::Colour ink (0xff122d1a), name (0xff14603a), bandName (0xff0e4527), shade (0xff1f5230);
const juce::Colour on (0xff2a5a3f), coral (0xffe0562c), solo (0xffc75000), warmHi (0xffcf6a24), warmLo (0xffb4500f), hot (0xffc22f2f);

struct Fonts
{
    juce::Typeface::Ptr regular, medium, semibold;
    static Fonts& get() { static Fonts f; return f; }
private:
    Fonts()
    {
        regular  = juce::Typeface::createSystemTypefaceFor (BinaryData::OutfitRegular_ttf,  BinaryData::OutfitRegular_ttfSize);
        medium   = juce::Typeface::createSystemTypefaceFor (BinaryData::OutfitMedium_ttf,   BinaryData::OutfitMedium_ttfSize);
        semibold = juce::Typeface::createSystemTypefaceFor (BinaryData::OutfitSemiBold_ttf, BinaryData::OutfitSemiBold_ttfSize);
    }
};

// size: em size in pixels. weight: 1 regular, 2 medium, 3 semibold
inline juce::Font font (float size, int weight = 1, float kerning = 0.0f)
{
    auto& f = Fonts::get();
    auto t = weight <= 1 ? f.regular : weight == 2 ? f.medium : f.semibold;
    return juce::Font (juce::FontOptions (t).withPointHeight (size).withKerningFactor (kerning));
}

inline juce::Point<float> polar (juce::Point<float> c, float r, float angle)   // angle 0 = 12 o'clock, clockwise
{
    return { c.x + r * std::sin (angle), c.y - r * std::cos (angle) };
}

inline juce::Rectangle<float> disc (juce::Point<float> c, float r) { return { c.x - r, c.y - r, 2 * r, 2 * r }; }

inline void glow (juce::Graphics& g, juce::Point<float> c, float r0, float r1, juce::Colour col)
{
    juce::ColourGradient gr (col, c.x, c.y, col.withAlpha (0.0f), c.x, c.y + r1, true);
    gr.addColour (r0 / r1, col);
    g.setGradientFill (gr);
    g.fillEllipse (disc (c, r1));
}

// Smooth cylinder seen slightly from the side: the base sits at c, the dished front face a little lower left.
inline void drawKnob (juce::Graphics& g, juce::Point<float> c, float R, float angle, bool hover)
{
    using namespace juce;
    const float d = R * 0.17f, F = R * 0.93f;
    const Point<float> f (c.x - d * 0.45f, c.y + d * 0.62f);

    glow (g, { c.x + R * 0.16f, c.y + R * 0.34f }, R * 0.62f, R * 1.24f, Colour (0xff1e4628).withAlpha (0.36f));   // shadow

    const int n = jmax (8, roundToInt (d * 2.4f));                                                                 // side
    for (int k = n; k >= 1; --k)
    {
        const float t = (float) k / (float) n;
        g.setColour (Colour (0xffa9b0ae).interpolatedWith (Colour (0xff8a9391), t));
        g.fillEllipse (disc ({ f.x + d * 0.9f * t, f.y - d * 1.2f * t }, F));
    }

    ColourGradient rim (Colour (0xfff6f7f6), f.x - F * 0.64f, f.y - F * 0.77f, Colour (0xffbcc3c1), f.x + F * 0.64f, f.y + F * 0.77f, false);
    rim.addColour (0.6, Colour (0xffd3d8d6));
    g.setGradientFill (rim);
    g.fillEllipse (disc (f, F));
    g.setColour (Colours::white.withAlpha (0.75f));
    g.drawEllipse (disc (f, F).reduced (0.4f), 0.8f);

    const float D = F * 0.76f;                                                                                     // dish
    g.setColour (Colours::white.withAlpha (0.75f));
    g.fillEllipse (disc ({ f.x, f.y + 1.0f }, D));
    ColourGradient dish (Colour (hover ? 0xffe2e6e4 : 0xffd9dddb), f.x - D * 0.5f, f.y - D * 0.87f, Colour (0xfff2f4f3), f.x + D * 0.4f, f.y + D * 0.6f, false);
    g.setGradientFill (dish);
    g.fillEllipse (disc (f, D));
    {
        g.setGradientFill (ColourGradient (Colour (0xff3c5046).withAlpha (0.38f), 0, f.y - D, Colour (0xff3c5046).withAlpha (0.0f), 0, f.y + D * 0.35f, false));
        g.drawEllipse (disc (f, D).reduced (0.6f), 1.3f);
    }
    Path notch;                                                                                                    // notch
    notch.addRoundedRectangle (f.x - 1.6f, f.y - F + 1.0f, 3.2f, F * 0.36f, 1.6f);
    g.setColour (Colour (0xff23382d));
    g.fillPath (notch, AffineTransform::rotation (angle, f.x, f.y));
}

// raised light pill, or pressed coloured one
inline void drawPill (juce::Graphics& g, juce::Rectangle<float> r, bool isOn, bool hover, juce::Colour top = on, juce::Colour bottom = on)
{
    using namespace juce;
    r = r.reduced (1.0f, 1.0f).withTrimmedBottom (1.5f);
    const float k = r.getHeight() * 0.5f;
    if (! isOn || top != bottom)
    {
        g.setColour (ink.withAlpha (0.10f)); g.fillRoundedRectangle (r.translated (0, 2.0f), k);
        g.setColour (ink.withAlpha (0.18f)); g.fillRoundedRectangle (r.translated (0, 1.0f), k);
    }
    if (isOn)
    {
        g.setGradientFill (ColourGradient (hover ? top.brighter (0.12f) : top, 0, r.getY(), bottom, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, k);
        return;
    }
    g.setGradientFill (ColourGradient (Colours::white, 0, r.getY(), Colour (hover ? 0xfff6faec : 0xffe7f1d3), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, k);
}

// ---- symbols, drawn on a 24 x 24 grid
inline juce::Path svg (const char* d) { return juce::Drawable::parseSVGPath (d); }

inline juce::Path knobSymbol (const char* inside)   // museq idea: a small knob with its scale, and what the button does inside
{
    juce::Path p = svg (inside);
    p.addEllipse (5.6f, 5.6f, 12.8f, 12.8f);
    for (int a = -135; a <= 135; a += 45)
    {
        const float r = juce::degreesToRadians ((float) a);
        p.startNewSubPath (polar ({ 12, 12 }, 9.0f, r));
        p.lineTo (polar ({ 12, 12 }, 10.8f, r));
    }
    return p;
}
inline juce::Path symCut()    { return knobSymbol ("M9.2 12L14.8 12"); }
inline juce::Path symNarrow() { return knobSymbol ("M8.6 14.4C11.2 14.4 10.9 8.9 12 8.9C13.1 8.9 12.8 14.4 15.4 14.4"); }
inline juce::Path symHighShelf() { return knobSymbol ("M7.9 14.2L9.6 14.2C12.2 14.2 11.8 9.8 14.4 9.8L16.1 9.8"); }
inline juce::Path symLowShelf()  { return knobSymbol ("M7.9 9.8L9.6 9.8C12.2 9.8 11.8 14.2 14.4 14.2L16.1 14.2"); }
inline juce::Path symBell()   { return knobSymbol ("M7.6 13.8C8.8 13 9.8 9.9 12 9.9C14.2 9.9 15.2 13 16.4 13.8"); }
inline juce::Path symSolo()   { return svg ("M5 15L5 13A7 6.8 0 0 1 19 13L19 15M5 14L7.6 14L7.6 18.4L5 18.4ZM16.4 14L19 14L19 18.4L16.4 18.4Z"); }
inline juce::Path symLink()   { return svg ("M10.5 8.5L8 8.5A3.5 3.5 0 0 0 8 15.5L10.5 15.5M13.5 8.5L16 8.5A3.5 3.5 0 0 1 16 15.5L13.5 15.5M9 12L15 12"); }
inline juce::Path symMatch()  { return svg ("M5 18L5 7M19 18L19 7M9.5 10.5L14.5 10.5M9.5 14.5L14.5 14.5"); }
inline juce::Path symPhase()  { auto p = svg ("M12 4.5L12 19.5"); p.addEllipse (7.0f, 7.6f, 10.0f, 8.8f); return p; }

inline void drawSymbol (juce::Graphics& g, const juce::Path& p, juce::Point<float> c, float size, juce::Colour col, float thickness = 1.5f)
{
    const float k = size / 24.0f;
    g.setColour (col);
    g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                  juce::AffineTransform::scale (k).translated (c.x - 12 * k, c.y - 12 * k));
}
} // namespace ui
