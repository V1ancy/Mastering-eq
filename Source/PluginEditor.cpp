#include "PluginEditor.h"

using namespace juce;

namespace
{
// facade layout, in base pixels
constexpr float rowY = 125.0f, rowH = 384.0f, panelX = 20.0f, bandPitch = 128.75f, midX = 794.0f;
const float bandX0[2] = { 98.0f, 975.0f };                       // centre of the first band of each side
const juce::Rectangle<int> tipArea (436, 52, 326, 66), heatArea (733, 455, 122, 8);
const char* bandTitle[deq::numBands] = { "low", "bottom", "middle", "top", "high" };
const int gainLabelSteps[] = { 0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22 };

String utf (const std::string& s) { return String::fromUTF8 (s.c_str()).replaceCharacter ('.', ','); }
}

// ============================================================ StepKnob
StepKnob::StepKnob()
{
    setSliderStyle (RotaryHorizontalVerticalDrag);
    setTextBoxStyle (NoTextBox, true, 0, 0);
    setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    setMouseDragSensitivity (180);
    setVelocityBasedMode (false);
}

void StepKnob::paint (Graphics& g)
{
    const Point<float> c ((float) getWidth() * 0.5f, centreY);
    const float R = radius, pos = (float) valueToProportionOfLength (getValue());
    const float a0 = -0.75f * MathConstants<float>::pi, span = 1.5f * MathConstants<float>::pi;
    const int current = roundToInt (pos * (float) (steps - 1));

    std::vector<bool> labelled ((size_t) steps, false);
    for (auto& l : labels) if (l.first >= 0 && l.first < steps) labelled[(size_t) l.first] = true;
    for (int k = 0; k < steps; ++k)
    {
        const float a = a0 + span * (float) k / (float) (steps - 1);
        const bool lg = labelled[(size_t) k];
        g.setColour (ui::ink.withAlpha (lg ? 1.0f : 0.6f));
        g.drawLine (Line<float> (ui::polar (c, R + 11, a), ui::polar (c, R + (lg ? 15.0f : 13.0f), a)), lg ? 1.6f : 1.0f);
    }
    g.setColour (ui::ink);
    for (auto& l : labels)
    {
        const float a = a0 + span * (float) l.first / (float) (steps - 1);
        const auto p = ui::polar (c, R + 25.0f + std::abs (std::sin (a)) * (l.second.length() > 2 ? 5.0f : 1.0f), a);
        g.setFont (ui::font (11.0f, l.first == current ? 3 : 1));
        g.drawText (l.second, Rectangle<float> (p.x - 18, p.y - 7, 36, 14), Justification::centred, false);
    }

    // value arc: white, coral when the band cuts
    const auto arc = [&] (float from, float to) { Path p; p.addCentredArc (c.x, c.y, R + 6, R + 6, 0, from, to, true); return p; };
    g.setColour (ui::ink.withAlpha (0.18f));
    g.strokePath (arc (a0, a0 + span), PathStrokeType (5.0f));
    const float start = bipolar ? 0.5f : 0.0f;
    if (std::abs (pos - start) > 0.001f)
    {
        const auto v = arc (a0 + span * jmin (start, pos), a0 + span * jmax (start, pos));
        const auto col = cutting && cutting() ? ui::coral : Colours::white;
        g.setColour (col.withAlpha (0.35f)); g.strokePath (v, PathStrokeType (10.0f));
        g.setColour (col);                   g.strokePath (v, PathStrokeType (4.0f));
    }

    ui::drawKnob (g, c, R, a0 + span * pos, isMouseOverOrDragging());

    if (readout)
    {
        const auto [v, u] = readout();
        const String t = u.isEmpty() ? v : v + " " + u;
        const auto f = ui::font (14.0f, 2);
        const float w = jmax (valueW, GlyphArrangement::getStringWidth (f, t) + 12.0f);
        const Rectangle<float> box (c.x - w * 0.5f, valueY, w, 22.0f);
        g.setColour (Colours::white.withAlpha (0.55f));
        g.fillRoundedRectangle (box, 5.0f);
        g.setColour (ui::ink.withAlpha (0.12f));
        g.drawLine (box.getX() + 4, box.getY() + 0.6f, box.getRight() - 4, box.getY() + 0.6f, 1.2f);
        g.setColour (ui::ink);
        g.setFont (f);
        g.drawText (t, box, Justification::centred, false);
    }
}

// ============================================================ StepBar
void StepBar::setup()
{
    setSliderStyle (LinearHorizontal);
    setTextBoxStyle (NoTextBox, true, 0, 0);
    setVelocityBasedMode (false);
    setSliderSnapsToMousePosition (false);
    setMouseDragSensitivity (220);
}

// The parameter keeps its order (0 = off, then low to high frequencies), so sessions and automation do not change: only the bar
// is laid out as on a spectrum, lowest frequency on the left, off at the right end.
void StepBar::startFromRight()
{
    fromRight = true;
    const double last = getMaximum();
    auto toValue = [last] (double, double, double p) { const double v = p * last; return v > last - 0.5 ? 0.0 : std::floor (v + 0.5) + 1.0; };
    auto toPos = [last] (double, double, double v) { return v < 0.5 ? 1.0 : (v - 1.0) / last; };
    auto snap = [last] (double, double, double v) { return jlimit (0.0, last, std::round (v)); };
    const double now = getValue();
    setNormalisableRange (NormalisableRange<double> (0.0, last, toValue, toPos, snap));
    setValue (now, dontSendNotification);
}

void StepBar::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (! fromRight) { Slider::mouseWheelMove (e, w); return; }
    const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? -w.deltaX : w.deltaY;
    if (std::abs (d) < 1.0e-4f || e.mods.isAnyMouseButtonDown()) return;
    const double step = (d > 0) != w.isReversed ? 1.0 : -1.0;
    const ScopedDragNotification gesture (*this);
    setValue (proportionOfLengthToValue (jlimit (0.0, 1.0, valueToProportionOfLength (getValue()) + step / getMaximum())), sendNotificationSync);
}

void StepBar::paint (Graphics& g)
{
    const float W = (float) getWidth(), x0 = 14.0f, x1 = W - 14.0f;
    const int steps = (int) std::round (getMaximum() - getMinimum()) + 1;
    const float pos = (float) valueToProportionOfLength (getValue());

    g.setColour (ui::ink);
    g.setFont (ui::font (14.0f, 2));
    g.drawText (name, Rectangle<float> (0, 0, W * 0.5f, 20), Justification::centredLeft, false);
    g.setFont (ui::font (14.0f, 1));
    g.drawText (readout ? readout() : String(), Rectangle<float> (W * 0.4f, 0, W * 0.6f, 20), Justification::centredRight, false);

    for (int k = 0; k < steps; ++k)
    {
        const float x = x0 + (x1 - x0) * (float) k / (float) (steps - 1);
        g.fillRect (x - 0.5f, 45.0f, 1.0f, centreTick && k % 4 != 0 ? 4.0f : 6.0f);
    }

    const Rectangle<float> slot (0, 24.0f, W, 18.0f);
    g.setColour (Colours::white.withAlpha (0.7f)); g.fillRoundedRectangle (slot.translated (0, 1.0f), 9.0f);
    ColourGradient sg (Colour (0xffb4c4a4), 0, slot.getY(), Colour (0xffc8d6b6), 0, slot.getBottom(), false);
    g.setGradientFill (sg); g.fillRoundedRectangle (slot, 9.0f);
    g.setColour (ui::ink.withAlpha (0.18f));
    g.drawRoundedRectangle (slot.reduced (0.5f), 8.5f, 1.0f);

    const float tx = x0 + (x1 - x0) * pos, from = centreTick ? (x0 + x1) * 0.5f : fromRight ? x1 + 5.0f : x0 - 5.0f;
    if (std::abs (tx - from) > 6.0f)
    {
        g.setColour (Colours::white);
        g.fillRoundedRectangle (jmin (from, tx), 30.0f, std::abs (tx - from), 6.0f, 3.0f);
    }
    const Rectangle<float> th (tx - 13.0f, 25.0f, 26.0f, 16.0f);
    g.setColour (ui::ink.withAlpha (0.14f)); g.fillRoundedRectangle (th.translated (0, 2.5f).expanded (0.6f), 5.0f);
    g.setColour (ui::ink.withAlpha (0.20f)); g.fillRoundedRectangle (th.translated (0, 1.2f), 5.0f);
    ColourGradient tg (Colour (0xffb9c0be), th.getX(), 0, Colour (0xffb9c0be), th.getRight(), 0, false);
    tg.addColour (0.45, Colour (0xfff6f8f7));
    g.setGradientFill (tg); g.fillRoundedRectangle (th, 5.0f);
    g.setColour (Colours::white.withAlpha (0.7f)); g.drawLine (th.getX() + 4, th.getY() + 0.7f, th.getRight() - 4, th.getY() + 0.7f, 1.0f);
}

// ============================================================ FaceButton
FaceButton::FaceButton (Kind k, Path sym, Colour c, const String& text) : ToggleButton (text), kind (k), symbol (std::move (sym)), led (c)
{
    setClickingTogglesState (true);
}

void FaceButton::paintButton (Graphics& g, bool hover, bool)
{
    const bool isOn = getToggleState();
    const auto b = getLocalBounds().toFloat();

    if (kind == ring)
    {
        const Point<float> c (18.0f, b.getCentreY());
        if (isOn) ui::glow (g, c, 11.0f, 18.0f, led.withAlpha (led == Colours::white ? 0.85f : 0.55f));
        g.setColour (Colours::white.withAlpha (0.45f)); g.fillEllipse (ui::disc ({ c.x, c.y + 1.0f }, 12.0f));
        g.setColour (isOn ? led : Colour (0xff6f8f62));   g.fillEllipse (ui::disc (c, 12.0f));
        ColourGradient dome (Colour (hover ? 0xff86a28d : 0xff6f8a76), c.x - 1.5f, c.y - 4.0f, Colour (0xff2f4a39), c.x + 5.0f, c.y + 5.0f, true);
        g.setGradientFill (dome); g.fillEllipse (ui::disc (c, 9.0f));
        const auto& s = isOn && ! symbolOn.isEmpty() ? symbolOn : symbol;
        if (! s.isEmpty()) ui::drawSymbol (g, s, { 46.0f, c.y }, 26.0f, ui::ink, 1.6f);
        return;
    }
    if (kind == icon)
    {
        const auto c = b.getCentre();
        if (isOn) { ui::glow (g, c, 12.0f, 17.0f, led.withAlpha (0.4f)); g.setColour (led); g.fillEllipse (ui::disc (c, 13.0f)); }
        else if (hover) { g.setColour (Colours::white.withAlpha (0.35f)); g.fillEllipse (ui::disc (c, 13.0f)); }
        ui::drawSymbol (g, symbol, { c.x, c.y - 0.5f }, 23.0f, isOn ? Colours::white : ui::ink, 1.7f);
        return;
    }

    if (kind == warm) ui::drawPill (g, b, isOn, hover, ui::warmHi, ui::warmLo);
    else              ui::drawPill (g, b, isOn, hover);
    const auto col = isOn ? Colours::white : ui::ink;
    if (! symbol.isEmpty())
    {
        const float shift = extra.isEmpty() ? 0.0f : -24.0f;
        ui::drawSymbol (g, symbol, { b.getCentreX() + shift, b.getCentreY() - 1.0f }, 22.0f, col, 1.7f);
        if (extra.isNotEmpty())
        {
            g.setColour (col); g.setFont (ui::font (13.0f, 2));
            g.drawText (extra, b.withTrimmedLeft (b.getWidth() * 0.5f - 8.0f).translated (0, -1.0f), Justification::centredLeft, false);
        }
        return;
    }
    g.setColour (col);
    g.setFont (ui::font (kind == warm ? 17.0f : 13.0f, kind == warm ? 2 : 1));
    g.drawText (getButtonText(), b.translated (0, -1.0f), Justification::centred, false);
}

// ============================================================ PillLook
PillLook::PillLook()
{
    setColour (PopupMenu::backgroundColourId, Colour (0xfff8fbee));
    setColour (PopupMenu::textColourId, ui::ink);
    setColour (PopupMenu::highlightedBackgroundColourId, ui::on);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (ComboBox::textColourId, ui::ink);
}

void PillLook::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool hover, bool)
{
    ui::drawPill (g, b.getLocalBounds().toFloat(), b.getToggleState(), hover);
}

void PillLook::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.getToggleState() ? Colours::white : ui::ink);
    g.drawText (b.getButtonText(), b.getLocalBounds().toFloat().translated (0, -1.0f), Justification::centred, false);
}

void PillLook::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    if (! box.getProperties().contains ("flat")) ui::drawPill (g, { 0, 0, (float) w, (float) h }, false, box.isMouseOver (true));
    Path arrow;
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f - 0.5f;
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f); arrow.lineTo (ax, ay + 2.0f); arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (ui::ink);
    g.strokePath (arrow, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
}

void PillLook::positionComboBoxText (ComboBox& box, Label& label)
{
    const bool flat = box.getProperties().contains ("flat");
    label.setBounds (flat ? 0 : 8, 0, box.getWidth() - (flat ? 27 : 36), box.getHeight() - 1);
    label.setBorderSize ({ 0, 5, 0, 0 });
    label.setFont (getComboBoxFont (box));
}

void PillLook::drawComboBoxTextWhenNothingSelected (Graphics& g, ComboBox& box, Label& label)
{
    g.setColour (ui::ink);
    g.setFont (getComboBoxFont (box));
    g.drawText (box.getTextWhenNothingSelected(), label.getBounds().withTrimmedLeft (5), Justification::centredLeft, false);
}

// ============================================================ View
MasteringEqView::MasteringEqView (MasteringEqProcessor& p) : proc (p)
{
    defaultTip = String::fromUTF8 ("Survole un réglage pour son aide. Double-clic sur un potard : retour à sa valeur de départ.");

    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
        {
            auto& gk = gainKnob[c][b];
            gk.steps = deq::numGain;
            for (int s : gainLabelSteps) gk.labels.push_back ({ s, String ((int) deq::gainTable()[s]) });
            gk.readout = [this, c, b]
            {
                const int src = srcChannel (c);
                const int gi = (int) param (ids::gain (src, b));
                const double g = deq::gainTable()[jlimit (0, deq::numGain - 1, gi)];
                const bool cut = param (ids::cut (src, b)) > 0.5f;
                return std::make_pair (utf (deq::gainLabel (cut ? -g : g)), String ("dB"));
            };
            addAndMakeVisible (gk);
            gk.setDoubleClickReturnValue (true, deq::gainZero);
            gk.onValueChange = [&gk] { gk.repaint(); };

            auto& fk = freqKnob[c][b];
            fk.steps = deq::numFreq;
            for (int s = 0; s < deq::numFreq; ++s) fk.labels.push_back ({ s, utf (deq::freqLabel (deq::freqTable (b)[s])) });
            fk.readout = [this, c, b]
            {
                const int fi = jlimit (0, deq::numFreq - 1, (int) param (ids::freq (srcChannel (c), b)));
                const double f = deq::freqTable (b)[fi];
                return f < 1000 ? std::make_pair (utf (deq::freqLabel (f)), String ("Hz"))
                                : std::make_pair (utf (deq::freqLabel (f)), String ("Hz"));
            };
            addAndMakeVisible (fk);
            fk.setDoubleClickReturnValue (true, deq::freqDefault[b]);

            fk.radius = 24.0f; fk.centreY = 58.0f; fk.valueY = 106.0f; fk.valueW = 72.0f;
            gk.cutting = [this, c, b] { return param (ids::cut (srcChannel (c), b)) > 0.5f; };

            inBtn[c][b] = std::make_unique<FaceButton> (FaceButton::ring);
            cutBtn[c][b] = std::make_unique<FaceButton> (FaceButton::ring, ui::symCut(), ui::coral);
            swBtn[c][b] = std::make_unique<FaceButton> (FaceButton::ring, b == 0 ? ui::symLowShelf() : b == 4 ? ui::symHighShelf() : ui::symNarrow(), ui::coral);
            if (b == 0 || b == 4) swBtn[c][b]->symbolOn = ui::symBell();
            soloBtn[c][b] = std::make_unique<FaceButton> (FaceButton::icon, ui::symSolo(), ui::solo);
            for (auto* bt : { inBtn[c][b].get(), cutBtn[c][b].get(), swBtn[c][b].get(), soloBtn[c][b].get() }) addAndMakeVisible (*bt);
            swBtn[c][b]->onStateChange = [&gk] { gk.repaint(); };
            cutBtn[c][b]->onStateChange = [&gk] { gk.repaint(); };
            soloBtn[c][b]->setClickingTogglesState (false);
            soloBtn[c][b]->onClick = [this, b]
            {
                const int cur = (int) param ("solo");
                setParam ("solo", cur == b + 1 ? 0.0f : (float) (b + 1));
            };

            const String bn = String::fromUTF8 (bandTitle[b]);
            const bool outer = (b == 0 || b == 4);
            setTip (gk, outer ? String::fromUTF8 ("Gain de la bande de 0 à 15 dB : pas de 0,5 dB jusqu'à 7 dB, puis de 1 dB.")
                              : String::fromUTF8 ("Gain de la cloche de 0 à 15 dB : pas de 0,5 dB jusqu'à 7 dB, puis de 1 dB. Largeur fixe en boost ; en Cut, la cloche se resserre quand le gain monte."));
            setTip (fk, String::fromUTF8 ("Fréquence de la bande ") + bn + String::fromUTF8 (" : 11 positions choisies parmi les valeurs les plus utilisées."));
            setTip (*inBtn[c][b], String::fromUTF8 ("Active ou bypasse la bande ") + bn + ".");
            setTip (*cutBtn[c][b], String::fromUTF8 ("Cut : la bande atténue au lieu d'amplifier. Les boosts s'additionnent en parallèle, les cuts passent en série."));
            setTip (*swBtn[c][b], outer ? String::fromUTF8 ("Shelf ou cloche : le dessin montre la forme en cours. Shelf : tout ce qui est ") + String::fromUTF8 (b == 0 ? "sous" : "au-dessus de") + String::fromUTF8 (" la fréquence. Cloche : large, autour de la fréquence.")
                                        : String::fromUTF8 ("Narrow : cloche plus serrée pour une correction ciblée."));
            setTip (*soloBtn[c][b], String::fromUTF8 ("Écoute seule la zone de fréquences de la bande ") + bn + ".");
        }

    auto setupCenterKnob = [this] (StepKnob& k, const String& id, std::vector<std::pair<int, String>> labels, std::function<std::pair<String, String>()> ro, double dflt)
    {
        k.steps = 49; k.radius = 36.0f; k.centreY = 72.0f; k.valueY = 123.0f; k.valueW = 64.0f; k.bipolar = true; k.labels = std::move (labels); k.readout = std::move (ro);
        addAndMakeVisible (k);
        k.setDoubleClickReturnValue (true, dflt);
        (void) id;
    };
    setupCenterKnob (outKnob, "out", { { 0, String::fromUTF8 ("−12") }, { 12, String::fromUTF8 ("−6") }, { 24, "0" }, { 36, "+6" }, { 48, "+12" } },
                     [this] { const float v = param ("out"); return std::make_pair (utf (deq::gainLabel (v)), String ("dB")); }, 0.0);
    outAtt = std::make_unique<SliderAtt> (proc.apvts, "out", outKnob);
    outKnob.setDoubleClickReturnValue (true, 0.0);
    setTip (outKnob, String::fromUTF8 ("Niveau de sortie, par pas de 0,5 dB."));

    // tilt bar (header)
    tiltBar.readout = [this]
    {
        const double t = deq::tiltDb ((int) param ("tilt"));
        return utf (deq::gainLabel (t)) + (t == 0 ? String() : String (" dB"));
    };
    addAndMakeVisible (tiltBar);
    tiltAtt = std::make_unique<SliderAtt> (proc.apvts, "tilt", tiltBar);
    tiltBar.setDoubleClickReturnValue (true, deq::tiltZero);
    tiltBar.onValueChange = [this] { tiltBar.repaint(); };
    auto freqText = [] (double f) { return f == 0 ? String ("off") : utf (deq::freqLabelLong (f)); };
    hpfBar.readout = [this, freqText] { return freqText (deq::hpfTable()[jlimit (0, deq::numHpf - 1, (int) param ("hpf"))]); };
    lpfBar.readout = [this, freqText] { return freqText (deq::lpfTable()[jlimit (0, deq::numLpf - 1, (int) param ("lpf"))]); };
    for (auto* b : { &hpfBar, &lpfBar }) { addAndMakeVisible (*b); b->onValueChange = [b] { b->repaint(); }; }
    hpfAtt = std::make_unique<SliderAtt> (proc.apvts, "hpf", hpfBar);
    lpfAtt = std::make_unique<SliderAtt> (proc.apvts, "lpf", lpfBar);
    lpfBar.startFromRight();
    hpfBar.setDoubleClickReturnValue (true, 0);
    addAndMakeVisible (subMixBtn);
    subMixAtt = std::make_unique<ButtonAtt> (proc.apvts, "submix", subMixBtn);
    setTip (subMixBtn, String::fromUTF8 ("Phase mixte pour le SUB : annule la rotation de phase du coupe-bas au-dessus de 50 Hz (le grave de la 808 reste calé sur ses harmoniques). Ajoute environ 85 ms de latence, compensée par le DAW."));
    lpfBar.setDoubleClickReturnValue (true, 0);
    setTip (hpfBar, String::fromUTF8 ("Coupe-bas infrasonique, en tout début de chaîne : Off ou de 8 à 30 Hz (point à −3 dB), pente fixe de 24 dB/octave, sans latence. Retire l'inaudible qui mange la marge du limiteur."));
    setTip (lpfBar, String::fromUTF8 ("Coupe-haut ultrasonique, en fin d'EQ avant le Warm : off à droite, puis de 30 à 16 kHz vers la gauche (point à −3 dB), 24 dB/octave. Les réglages au-delà de ce que permet la fréquence d'échantillonnage restent inactifs."));
    setTip (tiltBar, String::fromUTF8 ("Tilt à pente linéaire : à droite plus clair, à gauche plus chaud, par pas de 0,5 dB (+6 = environ 1 dB/octave). Pas de pivot à choisir, la courbe revient à plat sous 40 Hz et au-dessus de 16 kHz. Passe par le Warm."));

    for (auto* b : { &warmBtn, &msBtn, &linkBtn, &matchBtn }) addAndMakeVisible (*b);
    warmAtt = std::make_unique<ButtonAtt> (proc.apvts, "warm", warmBtn);
    msAtt = std::make_unique<ButtonAtt> (proc.apvts, "ms", msBtn);
    linkAtt = std::make_unique<ButtonAtt> (proc.apvts, "link", linkBtn);
    matchAtt = std::make_unique<ButtonAtt> (proc.apvts, "match", matchBtn);
    setTip (warmBtn, String::fromUTF8 ("Warm : caractère d'EQ passif façon Massive Passive. Étage transformateur et lampe puis limitation de slew en sortie (suréchantillonné, phase linéaire), saturation d'inductance sur les boosts Low et Bottom, légère bosse au coude des shelves, infimes écarts gauche/droite sur Middle, Top et High. La barre de chauffe : pleine = haut de la zone idéale, rouge = trop. Éteint, le trajet reste neutre."));
    calBox.setLookAndFeel (&pillLook);
    calBox.getProperties().set ("flat", true);
    for (int i = 0; i < deq::numWarmCal; ++i) calBox.addItem (String ("cal ") + utf (deq::gainLabel (deq::warmCalTable()[i])) + " dBFS", i + 1);
    calBox.setJustificationType (Justification::centredRight);
    addAndMakeVisible (calBox);
    calAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "warmcal", calBox);
    setTip (calBox, String::fromUTF8 ("Calibration du Warm : niveau numérique qui vaut 0 dBu analogique. −12 : presque transparent. −18 : couleur façon Massive Passive, aigu intact. −21 : mélange des deux. −24 : aigu arrondi comme le Warm du museq, avec une touche de couleur. Le volume ne change pas."));
    setTip (msBtn, String::fromUTF8 ("M/S : le canal gauche traite le Mid, le droit le Side."));
    setTip (linkBtn, String::fromUTF8 ("Link : les deux canaux partagent les mêmes réglages."));
    setTip (matchBtn, String::fromUTF8 ("Gain match : compense lentement la différence de niveau pour comparer à volume égal."));

    // header
    presetBox.setLookAndFeel (&pillLook);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.addItemList (MasteringEqProcessor::presetNames(), 1);
    presetBox.onChange = [this] { if (presetBox.getSelectedItemIndex() >= 0) proc.applyPreset (presetBox.getSelectedItemIndex()); };
    addAndMakeVisible (presetBox);
    for (int i = 0; i < 2; ++i)
    {
        abBtn[i].setButtonText (i == 0 ? "a" : "b");
        abBtn[i].setLookAndFeel (&pillLook);
        abBtn[i].setClickingTogglesState (false);
        abBtn[i].onClick = [this, i] { proc.selectAB (i); };
        addAndMakeVisible (abBtn[i]);
    }
    copyBtn.setButtonText (String::fromUTF8 ("a → b"));
    copyBtn.setLookAndFeel (&pillLook);
    copyBtn.onClick = [this] { proc.copyToOtherSlot(); };
    addAndMakeVisible (copyBtn);
    for (auto* b : { &bypassBtn, &tipsBtn })
    {
        b->setLookAndFeel (&pillLook);
        b->setClickingTogglesState (true);
        addAndMakeVisible (*b);
    }
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);
    tipsAtt = std::make_unique<ButtonAtt> (proc.apvts, "tips", tipsBtn);
    setTip (presetBox, String::fromUTF8 ("Points de départ."));
    setTip (abBtn[0], String::fromUTF8 ("Deux mémoires pour comparer des réglages."));
    setTip (abBtn[1], String::fromUTF8 ("Deux mémoires pour comparer des réglages."));
    setTip (copyBtn, String::fromUTF8 ("Copie la mémoire active dans l'autre."));
    setTip (bypassBtn, String::fromUTF8 ("Contourne tout le plugin (fondu court, sans clic)."));
    setTip (tipsBtn, String::fromUTF8 ("Affiche l'aide en haut de la façade."));

    linkBtn.onClick = [this]
    {
        // unlinking: the right channel starts from the shared settings
        if (param ("link") < 0.5f)
            for (int b = 0; b < deq::numBands; ++b)
                for (auto f : { &ids::gain, &ids::freq, &ids::in, &ids::sw, &ids::cut })
                    setParam ((*f) (1, b), proc.apvts.getParameter ((*f) (0, b))->convertFrom0to1 (proc.apvts.getParameter ((*f) (0, b))->getValue()));
    };
    lastLink = param ("link") > 0.5f;
    attachChannels();
    addMouseListener (this, true);
    setOpaque (true);
    setSize (baseW, baseH);
    startTimerHz (20);
}

MasteringEqView::~MasteringEqView()
{
    presetBox.setLookAndFeel (nullptr);
    calBox.setLookAndFeel (nullptr);
    for (auto& b : abBtn) b.setLookAndFeel (nullptr);
    for (auto* b : { &copyBtn, &bypassBtn, &tipsBtn }) b->setLookAndFeel (nullptr);
}

int MasteringEqView::srcChannel (int c) const { return (c == 1 && param ("link") > 0.5f) ? 0 : c; }

// Linked: the right column drives and shows the left channel's parameters.
void MasteringEqView::attachChannels()
{
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
        {
            const int src = srcChannel (c);
            gainAtt[c][b].reset(); freqAtt[c][b].reset(); inAtt[c][b].reset(); swAtt[c][b].reset(); cutAtt[c][b].reset();
            cutAtt[c][b] = std::make_unique<ButtonAtt> (proc.apvts, ids::cut (src, b), *cutBtn[c][b]);
            gainAtt[c][b] = std::make_unique<SliderAtt> (proc.apvts, ids::gain (src, b), gainKnob[c][b]);
            freqAtt[c][b] = std::make_unique<SliderAtt> (proc.apvts, ids::freq (src, b), freqKnob[c][b]);
            inAtt[c][b] = std::make_unique<ButtonAtt> (proc.apvts, ids::in (src, b), *inBtn[c][b]);
            swAtt[c][b] = std::make_unique<ButtonAtt> (proc.apvts, ids::sw (src, b), *swBtn[c][b]);
            gainKnob[c][b].repaint(); freqKnob[c][b].repaint();
        }
}

void MasteringEqView::setTip (Component& c, const String& t) { c.getProperties().set ("tip", t); }

void MasteringEqView::setParam (const String& id, float value)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

void MasteringEqView::mouseEnter (const MouseEvent& e)
{
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
        if (c->getProperties().contains ("tip")) { tipText = c->getProperties()["tip"].toString(); repaint (tipArea); return; }
}

void MasteringEqView::mouseExit (const MouseEvent&) { tipText.clear(); repaint (tipArea); }

float MasteringEqView::bandX (int side, int band) const { return bandX0[side] + bandPitch * (float) band; }

void MasteringEqView::resized()
{
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
        {
            const int cx = roundToInt (bandX (c, b));
            inBtn[c][b]->setBounds (cx - 62, 156, 36, 36);
            soloBtn[c][b]->setBounds (cx + 26, 157, 34, 34);
            gainKnob[c][b].setBounds (cx - 64, 187, 128, 124);
            swBtn[c][b]->setBounds (cx - 65, 312, 62, 36);
            cutBtn[c][b]->setBounds (cx - 1, 312, 62, 36);
            freqKnob[c][b].setBounds (cx - 64, 347, 128, 130);
        }

    outKnob.setBounds (719, 161, 150, 146);
    msBtn.setBounds (733, 325, 58, 30);
    linkBtn.setBounds (797, 325, 58, 30);
    matchBtn.setBounds (733, 359, 122, 30);
    warmBtn.setBounds (733, 405, 122, 42);
    calBox.setBounds (720, 468, 136, 26);

    hpfBar.setBounds (782, 58, 190, 52);
    subMixBtn.setBounds (984, 76, 34, 30);
    tiltBar.setBounds (1046, 58, 300, 52);
    lpfBar.setBounds (1374, 58, 190, 52);

    auto bar = Rectangle<int> (20, 14, baseW - 40, 32);
    auto left  = [&] (Component& c, int w) { c.setBounds (bar.removeFromLeft (w)); bar.removeFromLeft (6); };
    auto right = [&] (Component& c, int w) { c.setBounds (bar.removeFromRight (w)); bar.removeFromRight (6); };
    left (abBtn[0], 34); left (abBtn[1], 34); left (copyBtn, 62);
    right (bypassBtn, 70); right (tipsBtn, 50);
    presetBox.setBounds (bar);
}

// side panels: rounded, with the inner edge curved around the capsule and the outer edge slightly bowed
Path MasteringEqView::panelPath (bool left) const
{
    Path p = Drawable::parseSVGPath ("M50 0L646 0Q696 0 690 46Q655 204 690 362Q696 408 646 408L50 408Q0 408 2 360Q14 204 2 48Q0 0 50 0Z");
    auto t = AffineTransform::scale (1.0f, rowH / 408.0f).translated (panelX, rowY);
    if (! left) t = t.followedBy (AffineTransform::scale (-1.0f, 1.0f).translated ((float) baseW, 0));
    p.applyTransform (t);
    return p;
}

Path MasteringEqView::capsulePath() const
{
    Path p = Drawable::parseSVGPath ("M742 2Q774 -7 806 2Q838 9 846 48Q876 204 846 360Q838 399 806 406Q774 415 742 406Q710 399 702 360Q672 204 702 48Q710 9 742 2Z");
    p.applyTransform (AffineTransform::scale (1.0f, rowH / 408.0f).translated (panelX, rowY));
    return p;
}

void MasteringEqView::drawBackground (Graphics& g) const
{
    ColourGradient face (ui::faceA, 700, 0, ui::faceC, 890, (float) baseH, false);
    face.addColour (0.5, ui::faceB);
    g.setGradientFill (face);
    g.fillRect (0, 0, baseW, baseH);

    for (bool left : { true, false })
    {
        const Path p = panelPath (left);
        g.setColour (Colours::white.withAlpha (0.9f));
        g.fillPath (p, AffineTransform::translation (0, 2.0f));
        const ColourGradient pg (ui::panA, 0, rowY, ui::panB, 0, rowY + rowH, false);
        g.setGradientFill (pg);
        g.fillPath (p);
        {
            Graphics::ScopedSaveState ss (g);                                     // soft inner shadow
            g.reduceClipRegion (p);
            for (int i = 0; i < 12; ++i)
            {
                g.setColour (ui::shade.withAlpha (0.044f));
                g.strokePath (p, PathStrokeType (2.0f + 2.6f * (float) i), AffineTransform::translation (0, 2.5f));
            }
        }
        g.setColour (ui::shade.withAlpha (0.22f));
        g.strokePath (p, PathStrokeType (1.0f));
    }

    const Path cap = capsulePath();
    DropShadow (ui::shade.withAlpha (0.34f), 16, { 0, 6 }).drawForPath (g, cap);
    ColourGradient lens (ui::lensA, 700, rowY, ui::lensC, 890, rowY + rowH, false);
    lens.addColour (0.5, ui::lensB);
    g.setGradientFill (lens);
    g.fillPath (cap);
    g.setColour (ui::shade.withAlpha (0.18f));
    g.strokePath (cap, PathStrokeType (1.0f));

    g.setColour (ui::name);
    g.setFont (ui::font (46.0f, 3, -0.02f));
    g.drawText ("mastering eq", 30, 52, 300, 62, Justification::centredLeft, false);
    const float w = GlyphArrangement::getStringWidth (ui::font (46.0f, 3, -0.02f), "mastering eq");
    g.setColour (ui::ink);
    g.setFont (ui::font (13.0f, 1));
    g.drawText ("dietcoke audio", Rectangle<float> (30.0f + w + 14.0f, 86, 110, 18), Justification::centredLeft, false);

    g.setColour (ui::bandName);
    g.setFont (ui::font (16.0f, 3));
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
            g.drawText (bandTitle[b], Rectangle<float> (bandX (c, b) - 40, 163, 80, 22), Justification::centred, false);
    g.setColour (ui::ink);
    g.setFont (ui::font (16.0f, 2));
    g.drawText ("out", Rectangle<float> (midX - 40, 137, 80, 24), Justification::centred, false);
}

void MasteringEqView::paint (Graphics& g)
{
    // the facade itself is drawn once per window size
    const float scale = jlimit (0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (background.isNull() || std::abs (scale - backgroundScale) > 0.001f)
    {
        backgroundScale = scale;
        background = Image (Image::RGB, roundToInt ((float) baseW * scale), roundToInt ((float) baseH * scale), true);
        Graphics bg (background);
        bg.addTransform (AffineTransform::scale (scale));
        drawBackground (bg);
    }
    g.drawImage (background, getLocalBounds().toFloat());

    // channel letters, with the link symbol on the right side
    const bool ms = param ("ms") > 0.5f, link = param ("link") > 0.5f;
    g.setColour (ui::ink);
    g.setFont (ui::font (20.0f, 3));
    const float cl = bandX (0, 2), cr = bandX (1, 2);
    g.drawText (ms ? "M" : "L", Rectangle<float> (cl - 20, 134, 40, 26), Justification::centred, false);
    g.drawText (ms ? "S" : "R", Rectangle<float> (cr - (link ? 34.0f : 20.0f), 134, 40, 26), Justification::centred, false);
    if (link) ui::drawSymbol (g, ui::symLink(), { cr + 13, 147.5f }, 22.0f, ui::ink, 1.7f);

    // Warm heat: full = top of the sweet spot, red beyond
    {
        const auto r = heatArea.toFloat();
        g.setColour (ui::ink.withAlpha (0.2f));
        g.fillRoundedRectangle (r, 4.0f);
        const float h = param ("warm") > 0.5f ? jlimit (0.0f, 1.0f, heatShown) : 0.0f;
        if (h > 0.02f)
        {
            g.setColour (heatShown > 1.0f ? ui::hot : Colour (0xffd2691e));
            g.fillRoundedRectangle (r.withWidth (jmax (8.0f, r.getWidth() * h)), 4.0f);
        }
    }

    if (param ("tips") > 0.5f)
    {
        g.setColour (ui::ink);
        g.setFont (ui::font (12.0f, 1));
        g.drawFittedText (tipText.isNotEmpty() ? tipText : defaultTip, tipArea, Justification::centredLeft, 5, 1.0f);
    }
}

void MasteringEqView::timerCallback()
{
    const int solo = (int) param ("solo");
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
            soloBtn[c][b]->setToggleState (solo == b + 1, dontSendNotification);
    abBtn[0].setToggleState (proc.currentAB == 0, dontSendNotification);
    abBtn[1].setToggleState (proc.currentAB == 1, dontSendNotification);
    const bool ms = param ("ms") > 0.5f, link = param ("link") > 0.5f;
    if (link != lastLink) attachChannels();
    if (ms != lastMs || link != lastLink) { lastMs = ms; lastLink = link; repaint (0, 130, baseW, 32); }

    const float heat = proc.engine.warmHeat();
    if (std::abs (heat - heatShown) > 0.02f) { heatShown = heat; repaint (heatArea); }

    // gain match value, written inside its button
    const float gm = std::round (proc.engine.gainMatchDb() * 10.0f) / 10.0f;
    const String t = param ("match") > 0.5f ? utf (deq::gainLabel (gm, true)) : String();
    if (t != matchBtn.extra) { matchBtn.extra = t; matchBtn.repaint(); }
}
