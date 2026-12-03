#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr float panY0 = 64.0f, panY1 = 446.0f, panYm = (panY0 + panY1) * 0.5f;
constexpr float colW = 126.4f, gainY = 186.0f, btnY = 254.0f, freqY = 342.0f;
const float colX0[2] = { 58.0f, 910.0f };
const char* bandTitle[deq::numBands] = { "LOW", "BOTTOM", "MIDDLE", "TOP", "HIGH" };
const int gainLabelSteps[] = { 0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22 };

String utf (const std::string& s) { return String::fromUTF8 (s.c_str()); }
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
    const auto c = getLocalBounds().toFloat().getCentre().withY ((float) getHeight() * 0.5f);
    const float R = radius;
    const float pos = (float) valueToProportionOfLength (getValue());
    const float a0 = -0.75f * MathConstants<float>::pi, span = 1.5f * MathConstants<float>::pi;

    const Colour tick = onPanel ? ui::panelTick : Colour (0xff55585e);
    const Colour ink = onPanel ? ui::panelInk : ui::capSub;

    // ticks
    std::vector<bool> labelled ((size_t) steps, false);
    for (auto& l : labels) if (l.first >= 0 && l.first < steps) labelled[(size_t) l.first] = true;
    for (int k = 0; k < steps; ++k)
    {
        const float a = a0 + span * (float) k / (float) (steps - 1);
        const bool lg = labelled[(size_t) k];
        g.setColour (tick.withAlpha (lg ? 1.0f : 0.8f));
        g.drawLine (Line<float> (ui::polar (c, R + 5, a), ui::polar (c, R + (lg ? 10.0f : 7.5f), a)), lg ? 1.5f : 1.0f);
    }
    // scale text
    g.setFont (ui::font (onPanel ? 8.5f : 8.0f, 2));
    g.setColour (ink);
    for (auto& l : labels)
    {
        const float a = a0 + span * (float) l.first / (float) (steps - 1);
        const auto p = ui::polar (c, R + 20.0f, a);
        g.drawText (l.second, Rectangle<float> (p.x - 18, p.y - 6, 36, 12), Justification::centred, false);
    }

    ui::drawSilverKnob (g, c, R, a0 + span * pos, onPanel ? Colour (0xff04140d) : Colour (0xff000000));

    // readout in the gap at the bottom of the scale
    if (readout)
    {
        const auto [v, u] = readout();
        const float y = c.y + R + 1.0f;
        auto fv = ui::font (onPanel ? 11.0f : 10.0f, onPanel ? 3 : 2), fu = ui::font (9.0f, 1);
        const float wv = GlyphArrangement::getStringWidth (fv, v), wu = u.isEmpty() ? 0.0f : GlyphArrangement::getStringWidth (fu, u) + 3.0f;
        const float x = c.x - (wv + wu) * 0.5f;
        g.setFont (fv); g.setColour (onPanel ? Colours::white : ui::capInk);
        g.drawText (v, Rectangle<float> (x, y, wv + 2, 14), Justification::centredLeft, false);
        if (u.isNotEmpty())
        {
            g.setFont (fu); g.setColour (onPanel ? ui::panelSub : ui::capSub);
            g.drawText (u, Rectangle<float> (x + wv + 3, y + 1, wu + 2, 13), Justification::centredLeft, false);
        }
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

void StepBar::paint (Graphics& g)
{
    const float h = (float) getHeight(), cy = h * 0.5f;
    const float x0 = textW + 10.0f, x1 = (float) getWidth() - 10.0f;
    const int steps = (int) std::round (getMaximum() - getMinimum()) + 1;

    // name + value, engraved
    g.setFont (ui::font (9.0f, 3, 0.25f));
    const float nameW = GlyphArrangement::getStringWidth (ui::font (9.0f, 3, 0.25f), name) + 8.0f;
    ui::engraved (g, name, { 0, cy - 7, nameW, 14 }, Justification::centredLeft, ui::engrave, 0.45f);
    g.setFont (ui::font (10.5f, 2));
    ui::engraved (g, readout ? readout() : String(), { nameW, cy - 7, textW - nameW + 6, 14 }, Justification::centredLeft, ui::engrave, 0.45f);

    // ticks above and below the slot, centre (0 dB) longer
    for (int k = 0; k < steps; ++k)
    {
        const float x = x0 + (x1 - x0) * (float) k / (float) (steps - 1);
        const bool centre = centreTick ? k == steps / 2 : k == 0, major = centreTick ? (k % 4) == 0 : true;
        const float len = centre ? 7.0f : (major ? 5.0f : 3.0f);
        g.setColour (ui::engraveSoft.withAlpha (centre ? 0.95f : 0.7f));
        g.drawLine (x, cy - 5 - len, x, cy - 5, centre ? 1.4f : 1.0f);
        g.drawLine (x, cy + 5, x, cy + 5 + len, centre ? 1.4f : 1.0f);
    }
    // recessed slot
    const Rectangle<float> slot (x0 - 4, cy - 2.5f, x1 - x0 + 8, 5.0f);
    g.setColour (Colours::white.withAlpha (0.55f)); g.fillRoundedRectangle (slot.translated (0, 1.0f), 2.5f);
    g.setColour (Colour (0xff2a2b2e)); g.fillRoundedRectangle (slot, 2.5f);

    // silver thumb
    const float pos = (float) valueToProportionOfLength (getValue());
    const float tx = x0 + (x1 - x0) * pos;
    const Rectangle<float> th (tx - 6.0f, cy - 9.0f, 12.0f, 18.0f);
    DropShadow (Colours::black.withAlpha (0.4f), 4, { 0, 2 }).drawForRectangle (g, th.toNearestInt());
    ColourGradient sg (ui::capTop, th.getX(), th.getY(), ui::capBot, th.getX(), th.getBottom(), false);
    sg.addColour (0.5, ui::capMid);
    g.setGradientFill (sg); g.fillRoundedRectangle (th, 2.5f);
    g.setColour (Colour (0xff5c5f65)); g.drawRoundedRectangle (th, 2.5f, 1.0f);
    g.setColour (Colour (0xff2a2c30)); g.drawLine (tx, th.getY() + 4, tx, th.getBottom() - 4, 1.2f);
}

// ============================================================ LedButton
LedButton::LedButton (const String& label, Colour l, bool panel) : ToggleButton (label), led (l), onPanel (panel)
{
    setClickingTogglesState (true);
}

void LedButton::paintButton (Graphics& g, bool highlighted, bool)
{
    const float r = radius;
    const Point<float> c ((float) getWidth() * 0.5f, r + 2.0f);
    ui::drawLedButton (g, c, r, getToggleState(), led, highlighted);
    g.setFont (ui::font (onPanel ? 8.0f : 8.5f, 3, 0.1f));
    g.setColour (onPanel ? ui::panelLed : ui::engrave);
    g.drawText (getButtonText(), Rectangle<float> (0, c.y + r + 4, (float) getWidth(), 11), Justification::centred, false);
}

// ============================================================ PillLook
PillLook::PillLook()
{
    setColour (PopupMenu::backgroundColourId, Colour (0xfff4f1ea));
    setColour (PopupMenu::textColourId, ui::engrave);
    setColour (PopupMenu::highlightedBackgroundColourId, ui::panelMid);
    setColour (PopupMenu::highlightedTextColourId, ui::panelInk);
    setColour (ComboBox::textColourId, Colour (0xffd8dadd));
    setColour (TextButton::textColourOffId, Colour (0xffd8dadd));
    setColour (TextButton::textColourOnId, Colour (0xff1e1f22));
    setColour (TooltipWindow::backgroundColourId, Colour (0xfffbfaf6));
}

static void pill (Graphics& g, Rectangle<float> r, bool on, bool hover)
{
    const float h = r.getHeight();
    g.setColour (Colours::white.withAlpha (0.35f));
    g.drawRoundedRectangle (r.translated (0, 1.0f), h * 0.5f, 1.0f);
    if (on)
    {
        g.setColour (ui::cream);
        g.fillRoundedRectangle (r, h * 0.5f);
        g.setColour (Colour (0xffc9c0ac));
        g.drawRoundedRectangle (r.reduced (0.5f), h * 0.5f, 1.0f);
        return;
    }
    ColourGradient gr (Colour (hover ? 0xff4a4c51 : 0xff3e4045), r.getX(), r.getY(), Colour (0xff2f3135), r.getX(), r.getBottom(), false);
    g.setGradientFill (gr);
    g.fillRoundedRectangle (r, h * 0.5f);
    g.setColour (Colour (0xff2b2d31));
    g.drawRoundedRectangle (r.reduced (0.5f), h * 0.5f, 1.0f);
}

void PillLook::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool hover, bool)
{
    pill (g, b.getLocalBounds().toFloat().reduced (1.0f, 2.0f), b.getToggleState(), hover);
}

void PillLook::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    const bool on = b.getToggleState();
    auto r = b.getLocalBounds().toFloat();
    if (b.getProperties()["led"])
    {
        const auto col = b.getProperties()["ledOn"] ? Colour (0xffe3a748) : Colour (0xff6b6863);
        const float d = 7.0f, x = r.getX() + 11.0f;
        g.setColour (col);
        g.fillEllipse (x, r.getCentreY() - d * 0.5f, d, d);
        r.removeFromLeft (14.0f);
    }
    g.setColour (on ? Colour (0xff1e1f22) : Colour (0xffd8dadd));
    g.drawText (b.getButtonText(), r, Justification::centred, false);
}

void PillLook::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    pill (g, Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f, 2.0f), false, box.isMouseOver (true));
    Path arrow;
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 3.5f, ay - 1.5f, ax + 3.5f, ay - 1.5f, ax, ay + 2.5f);
    g.setColour (Colour (0xffa8abb0));
    g.fillPath (arrow);
}

void PillLook::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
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
                const bool filter = (b == 0 || b == 4) && param (ids::sw (src, b)) > 0.5f;
                const bool cut = param (ids::cut (src, b)) > 0.5f;
                if (filter) return std::make_pair (g == 0 ? String::fromUTF8 ("Réso") : utf (deq::gainLabel (g)), String (g == 0 ? "0" : "dB réso"));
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

            inBtn[c][b] = std::make_unique<LedButton> ("IN", ui::ledWhite);
            cutBtn[c][b] = std::make_unique<LedButton> ("CUT", ui::ledRed);
            swBtn[c][b] = std::make_unique<LedButton> ((b == 0 || b == 4) ? "FILTER" : "NARROW", ui::ledRed);
            soloBtn[c][b] = std::make_unique<LedButton> ("S", ui::ledAmber);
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
            setTip (gk, outer ? String::fromUTF8 ("Gain du shelf de 0 à 15 dB : pas de 0,5 dB jusqu'à 7 dB, puis de 1 dB. En mode Filter, ce potard règle la résonance du filtre.")
                              : String::fromUTF8 ("Gain de la cloche de 0 à 15 dB : pas de 0,5 dB jusqu'à 7 dB, puis de 1 dB. La cloche se resserre quand le gain monte."));
            setTip (fk, String::fromUTF8 ("Fréquence de la bande ") + bn + String::fromUTF8 (" : 11 positions choisies parmi les valeurs les plus utilisées."));
            setTip (*inBtn[c][b], String::fromUTF8 ("Active ou bypasse la bande ") + bn + ".");
            setTip (*cutBtn[c][b], String::fromUTF8 ("Cut : la bande atténue au lieu d'amplifier, en miroir exact. Les boosts s'additionnent en parallèle, les cuts passent en série."));
            setTip (*swBtn[c][b], outer ? String::fromUTF8 ("Filter : transforme le shelf en filtre coupe-") + (b == 0 ? "bas" : "haut") + String::fromUTF8 (" résonant.")
                                        : String::fromUTF8 ("Narrow : cloche plus serrée pour une correction ciblée."));
            setTip (*soloBtn[c][b], String::fromUTF8 ("Écoute seule la zone de fréquences de la bande ") + bn + ".");
        }

    auto setupCenterKnob = [this] (StepKnob& k, const String& id, std::vector<std::pair<int, String>> labels, std::function<std::pair<String, String>()> ro, double dflt)
    {
        k.steps = 23; k.radius = 21.0f; k.onPanel = false; k.labels = std::move (labels); k.readout = std::move (ro);
        addAndMakeVisible (k);
        k.setDoubleClickReturnValue (true, dflt);
        (void) id;
    };
    setupCenterKnob (outKnob, "out", { { 0, String::fromUTF8 ("−12") }, { 11, "0" }, { 22, "+12" } },
                     [this] { const float v = param ("out"); return std::make_pair (utf (deq::gainLabel (v)), String ("dB")); }, 0.0);
    setupCenterKnob (mixKnob, "mix", { { 0, "0" }, { 22, "100" } },
                     [this] { return std::make_pair (String ((int) param ("mix")), String ("%")); }, 100.0);
    outAtt = std::make_unique<SliderAtt> (proc.apvts, "out", outKnob);
    mixAtt = std::make_unique<SliderAtt> (proc.apvts, "mix", mixKnob);
    outKnob.setDoubleClickReturnValue (true, 0.0);
    mixKnob.setDoubleClickReturnValue (true, 100.0);
    setTip (outKnob, String::fromUTF8 ("Niveau de sortie, par pas de 0,5 dB."));
    setTip (mixKnob, String::fromUTF8 ("Dosage entre le signal d'origine et le signal égalisé."));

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
    auto freqText = [] (double f) { return f == 0 ? String ("Off") : utf (deq::freqLabelLong (f)); };
    hpfBar.textW = 88.0f; lpfBar.textW = 108.0f;
    hpfBar.readout = [this, freqText] { return freqText (deq::hpfTable()[jlimit (0, deq::numHpf - 1, (int) param ("hpf"))]); };
    lpfBar.readout = [this, freqText] { return freqText (deq::lpfTable()[jlimit (0, deq::numLpf - 1, (int) param ("lpf"))]); };
    for (auto* b : { &hpfBar, &lpfBar }) { addAndMakeVisible (*b); b->onValueChange = [b] { b->repaint(); }; }
    hpfAtt = std::make_unique<SliderAtt> (proc.apvts, "hpf", hpfBar);
    lpfAtt = std::make_unique<SliderAtt> (proc.apvts, "lpf", lpfBar);
    hpfBar.setDoubleClickReturnValue (true, 0);
    subMixBtn.setLookAndFeel (&pillLook);
    subMixBtn.setClickingTogglesState (true);
    addAndMakeVisible (subMixBtn);
    subMixAtt = std::make_unique<ButtonAtt> (proc.apvts, "submix", subMixBtn);
    setTip (subMixBtn, String::fromUTF8 ("Phase mixte pour le SUB : annule la rotation de phase du coupe-bas au-dessus de 50 Hz (le grave de la 808 reste calé sur ses harmoniques). Ajoute environ 85 ms de latence, compensée par le DAW."));
    lpfBar.setDoubleClickReturnValue (true, 0);
    setTip (hpfBar, String::fromUTF8 ("Coupe-bas infrasonique, en tout début de chaîne : Off ou de 8 à 30 Hz (point à −3 dB), pente fixe de 24 dB/octave, sans latence. Retire l'inaudible qui mange la marge du limiteur."));
    setTip (lpfBar, String::fromUTF8 ("Coupe-haut ultrasonique, en fin d'EQ avant le Warm : Off ou de 16 à 30 kHz (point à −3 dB), 24 dB/octave. Les réglages au-delà de ce que permet la fréquence d'échantillonnage restent inactifs."));
    setTip (tiltBar, String::fromUTF8 ("Tilt à pente linéaire : à droite plus clair, à gauche plus chaud, par pas de 0,5 dB (+6 = environ 1 dB/octave). Pas de pivot à choisir, la courbe revient à plat sous 40 Hz et au-dessus de 16 kHz. Passe par le Warm."));

    for (auto* b : { &warmBtn, &msBtn, &linkBtn, &matchBtn }) addAndMakeVisible (*b);
    warmAtt = std::make_unique<ButtonAtt> (proc.apvts, "warm", warmBtn);
    msAtt = std::make_unique<ButtonAtt> (proc.apvts, "ms", msBtn);
    linkAtt = std::make_unique<ButtonAtt> (proc.apvts, "link", linkBtn);
    matchAtt = std::make_unique<ButtonAtt> (proc.apvts, "match", matchBtn);
    setTip (warmBtn, String::fromUTF8 ("Warm : étage de sortie coloré (limitation de slew et harmoniques classe A, suréchantillonné). La LED de chauffe : vert = zone idéale, jaune = ça travaille, rouge = trop. Éteint, le trajet reste neutre."));
    calBox.setLookAndFeel (&pillLook);
    for (int i = 0; i < deq::numWarmCal; ++i) calBox.addItem (String ("CAL ") + utf (deq::gainLabel (deq::warmCalTable()[i])), i + 1);
    calBox.setJustificationType (Justification::centred);
    addAndMakeVisible (calBox);
    calAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "warmcal", calBox);
    setTip (calBox, String::fromUTF8 ("Calibration du Warm : niveau numérique qui vaut 0 dBu analogique. Plus il est bas (−21, −24), plus l'étage chauffe à niveau égal ; le volume ne change pas. Se règle une fois selon le niveau de tes mixs."));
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
        abBtn[i].setButtonText (i == 0 ? "A" : "B");
        abBtn[i].setLookAndFeel (&pillLook);
        abBtn[i].setClickingTogglesState (false);
        abBtn[i].onClick = [this, i] { proc.selectAB (i); };
        addAndMakeVisible (abBtn[i]);
    }
    copyBtn.setButtonText (String::fromUTF8 ("A → B"));
    copyBtn.setLookAndFeel (&pillLook);
    copyBtn.onClick = [this] { proc.copyToOtherSlot(); };
    addAndMakeVisible (copyBtn);
    for (auto* b : { &bypassBtn, &tipsBtn })
    {
        b->setLookAndFeel (&pillLook);
        b->setClickingTogglesState (true);
        addAndMakeVisible (*b);
    }
    tipsBtn.getProperties().set ("led", true);
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);
    tipsAtt = std::make_unique<ButtonAtt> (proc.apvts, "tips", tipsBtn);
    setTip (presetBox, String::fromUTF8 ("Points de départ."));
    setTip (abBtn[0], String::fromUTF8 ("Deux mémoires pour comparer des réglages."));
    setTip (abBtn[1], String::fromUTF8 ("Deux mémoires pour comparer des réglages."));
    setTip (copyBtn, String::fromUTF8 ("Copie la mémoire active dans l'autre."));
    setTip (bypassBtn, String::fromUTF8 ("Contourne tout le plugin (fondu court, sans clic)."));
    setTip (tipsBtn, String::fromUTF8 ("Affiche l'aide en bas de la façade."));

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
    setSize (baseW, baseH);
    startTimerHz (20);
}

MasteringEqView::~MasteringEqView()
{
    presetBox.setLookAndFeel (nullptr);
    calBox.setLookAndFeel (nullptr);
    for (auto& b : abBtn) b.setLookAndFeel (nullptr);
    subMixBtn.setLookAndFeel (nullptr);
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
        if (c->getProperties().contains ("tip")) { tipText = c->getProperties()["tip"].toString(); repaint (0, 456, baseW, 44); return; }
}

void MasteringEqView::mouseExit (const MouseEvent&) { tipText.clear(); repaint (0, 456, baseW, 44); }

float MasteringEqView::bandX (int side, int band) const { return colX0[side] + colW * ((float) band + 0.5f); }

void MasteringEqView::resized()
{
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
        {
            const float cx = bandX (c, b);
            gainKnob[c][b].setBounds (Rectangle<int> (124, 124).withCentre ({ (int) cx, (int) gainY }));
            freqKnob[c][b].setBounds (Rectangle<int> (124, 124).withCentre ({ (int) cx, (int) freqY }));
            const int bh = 42, top = (int) btnY - 14;
            inBtn[c][b]->setBounds ((int) (cx - 46) - 15, top, 30, bh);
            cutBtn[c][b]->setBounds ((int) (cx - 16) - 15, top, 30, bh);
            swBtn[c][b]->setBounds ((int) (cx + 14) - 20, top, 40, bh);
            soloBtn[c][b]->setBounds ((int) (cx + 46) - 12, top, 24, bh);
        }

    outKnob.setBounds (Rectangle<int> (92, 92).withCentre ({ 760, 216 }));
    mixKnob.setBounds (Rectangle<int> (92, 92).withCentre ({ 840, 216 }));
    const int bw = 56, bh = 44;
    warmBtn.setBounds (760 - bw / 2, 272, bw, bh);
    msBtn.setBounds (840 - bw / 2, 272, bw, bh);
    linkBtn.setBounds (760 - bw / 2, 322, bw, bh);
    matchBtn.setBounds (840 - bw / 2, 322, bw, bh);
    calBox.setBounds (746, 392, 108, 22);

    // tilt bar centred over the capsule, sub / ultra filters in the bottom corners
    tiltBar.setBounds (560, 14, 480, 34);
    hpfBar.setBounds (40, 456, 320, 34);
    subMixBtn.setBounds (364, 460, 64, 26);
    lpfBar.setBounds (baseW - 40 - 380, 456, 380, 34);

    presetBox.setBounds (40, 18, 170, 26);
    abBtn[0].setBounds (216, 18, 34, 26);
    abBtn[1].setBounds (252, 18, 34, 26);
    copyBtn.setBounds (288, 18, 58, 26);
    tipsBtn.setBounds (baseW - 40 - 70, 18, 70, 26);
    bypassBtn.setBounds (baseW - 40 - 70 - 6 - 70, 18, 70, 26);
}

Path MasteringEqView::panelPath (bool left) const
{
    Path p;
    auto X = [left] (float x) { return left ? x : (float) baseW - x; };
    p.startNewSubPath (X (64), panY0);
    p.lineTo (X (725), panY0);
    p.quadraticTo (X (665), panYm, X (725), panY1);
    p.lineTo (X (64), panY1);
    p.quadraticTo (X (36), panY1, X (38), panY1 - 26);
    p.quadraticTo (X (62), panYm, X (38), panY0 + 26);
    p.quadraticTo (X (36), panY0, X (64), panY0);
    p.closeSubPath();
    return p;
}

Path MasteringEqView::capsulePath() const
{
    Path p;
    p.startNewSubPath (745, panY0 + 14);
    p.quadraticTo (800, panY0 - 16, 855, panY0 + 14);
    p.quadraticTo (910, panYm, 855, panY1 - 14);
    p.quadraticTo (800, panY1 + 16, 745, panY1 - 14);
    p.quadraticTo (690, panYm, 745, panY0 + 14);
    p.closeSubPath();
    return p;
}

void MasteringEqView::paint (Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    // brushed ivory faceplate
    ColourGradient face (ui::faceTop, 0, 0, ui::faceBot, 0, (float) baseH, false);
    face.addColour (0.5, ui::faceMid);
    g.setGradientFill (face);
    g.fillRect (bounds);
    for (int x = 0; x < baseW; x += 3)
    {
        g.setColour (Colours::white.withAlpha (0.10f)); g.fillRect ((float) x, 0.0f, 1.0f, (float) baseH);
        g.setColour (Colours::black.withAlpha (0.025f)); g.fillRect ((float) x + 1, 0.0f, 2.0f, (float) baseH);
    }
    g.setColour (Colours::white.withAlpha (0.5f)); g.drawLine (0, 0.5f, (float) baseW, 0.5f);
    g.setColour (Colours::black.withAlpha (0.18f)); g.drawLine (0, (float) baseH - 1, (float) baseW, (float) baseH - 1, 2.0f);

    // screws
    for (auto pt : { Point<float> (16, 22), Point<float> (16, baseH - 22), Point<float> (baseW - 16, 22), Point<float> (baseW - 16, baseH - 22) })
    {
        ColourGradient sg (Colour (0xffd9dbde), pt.x - 3, pt.y - 3, Colour (0xff6c6f74), pt.x + 5, pt.y + 6, true);
        g.setGradientFill (sg);
        g.fillEllipse (pt.x - 7, pt.y - 7, 14, 14);
        g.setColour (Colour (0xff6b675f)); g.drawEllipse (pt.x - 7, pt.y - 7, 14, 14, 1.0f);
        g.setColour (Colour (0xff3a3c40)); g.drawLine (pt.x - 4, pt.y - 2, pt.x + 4, pt.y + 2, 1.6f);
    }

    // recessed green panels
    for (bool left : { true, false })
    {
        const Path p = panelPath (left);
        // lower rim highlight / upper rim shade
        ColourGradient rim (Colour (0xff2a2c30), 0, panY0, ui::rimLight, 0, panY1, false);
        g.setGradientFill (rim);
        g.fillPath (p, AffineTransform::translation (0, 1.5f));
        ColourGradient pg (ui::panelTop, 0, panY0, ui::panelBot, 0, panY1, false);
        pg.addColour (0.5, ui::panelMid);
        g.setGradientFill (pg);
        g.fillPath (p);
        // inner shadow
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (p);
        for (int i = 0; i < 6; ++i)
        {
            g.setColour (Colours::black.withAlpha (0.10f));
            g.strokePath (p, PathStrokeType (2.0f + 2.5f * (float) i), AffineTransform::translation (0, 3.0f));
        }
    }

    // channel labels
    const bool ms = param ("ms") > 0.5f;
    g.setFont (ui::font (10.0f, 2, 0.3f));
    ui::engraved (g, ms ? "MID" : "LEFT", { 330, 22, 100, 18 }, Justification::centred, ui::engrave, 0.5f);
    ui::engraved (g, ms ? "SIDE" : "RIGHT", { (float) baseW - 430, 22, 100, 18 }, Justification::centred, ui::engrave, 0.5f);
    if (param ("link") > 0.5f)
    {
        g.setFont (ui::font (8.5f, 1, 0.2f));
        ui::engraved (g, String::fromUTF8 ("liés"), { (float) baseW - 430, 36, 100, 12 }, Justification::centred, ui::engraveSoft, 0.4f);
    }

    // band titles
    g.setFont (ui::font (11.0f, 2, 0.22f));
    g.setColour (ui::panelInk);
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < deq::numBands; ++b)
            g.drawText (bandTitle[b], Rectangle<float> (bandX (c, b) - 60, 108, 120, 14), Justification::centred, false);

    // silver lens capsule
    const Path cap = capsulePath();
    DropShadow (Colours::black.withAlpha (0.45f), 14, { 0, 5 }).drawForPath (g, cap);
    ColourGradient cg (ui::capTop, 720, panY0, ui::capBot, 880, panY1, false);
    cg.addColour (0.5, ui::capMid);
    g.setGradientFill (cg);
    g.fillPath (cap);
    for (int x = 690; x < 910; x += 3)
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (cap);
        g.setColour (Colours::white.withAlpha (0.08f)); g.fillRect ((float) x, panY0 - 20, 1.0f, panY1 - panY0 + 40);
    }
    g.setColour (Colour (0xff5c5f65)); g.strokePath (cap, PathStrokeType (1.0f));
    g.setColour (Colours::white.withAlpha (0.55f)); g.strokePath (cap, PathStrokeType (1.0f), AffineTransform::translation (0, 1.0f));

    // smoked glass window with the name
    const Rectangle<float> glass (800 - 58, panY0 + 62 - 30, 116, 60);
    ColourGradient gl (Colour (0xff3a3d42), 800, glass.getY(), Colour (0xff121315), 800, glass.getBottom() + 20, true);
    g.setGradientFill (gl);
    g.fillEllipse (glass);
    g.setColour (Colour (0xff55585e)); g.drawEllipse (glass, 2.0f);
    g.setColour (Colours::white.withAlpha (0.06f)); g.fillEllipse (800 - 44, panY0 + 52 - 10, 88, 20);
    g.setFont (ui::font (13.0f, 3, 0.32f));
    g.setColour (Colour (0xfff1ede4));
    g.drawText ("DVIANCE", Rectangle<float> (742, panY0 + 44, 120, 18), Justification::centred, false);
    g.setFont (ui::font (7.0f, 1, 0.45f));
    g.setColour (Colour (0xff8f9298));
    g.drawText ("MUSICAL EQ", Rectangle<float> (742, panY0 + 64, 120, 10), Justification::centred, false);

    // center captions and gain match value
    g.setFont (ui::font (8.0f, 3, 0.2f));
    g.setColour (ui::capSub);
    g.drawText ("OUTPUT", Rectangle<float> (720, 158, 80, 10), Justification::centred, false);
    g.drawText ("MIX", Rectangle<float> (800, 158, 80, 10), Justification::centred, false);
    if (param ("match") > 0.5f)
    {
        g.setFont (ui::font (10.0f, 2));
        g.setColour (ui::amberInk);
        g.drawText (utf (deq::gainLabel (std::round (gmShown * 10.0f) / 10.0f, true)), Rectangle<float> (740, 372, 120, 14), Justification::centred, false);
    }

    // Warm heat LED, between WARM and M/S
    {
        const Point<float> c (800, 286);
        const bool on = param ("warm") > 0.5f;
        Colour col (0xff6b6863);
        if (on)
        {
            const float h = heatShown;   // 0.5 = -18 cal at the reference, 1.0 = top of the sweet spot
            col = h < 0.7f ? Colour (0xff4fc06a).withMultipliedBrightness (0.55f + 0.45f * jlimit (0.0f, 1.0f, h / 0.7f))
                : h < 1.0f ? Colour (0xff4fc06a).interpolatedWith (Colour (0xffe8c33a), (h - 0.7f) / 0.3f)
                           : Colour (0xffe8c33a).interpolatedWith (ui::ledRed, jlimit (0.0f, 1.0f, (h - 1.0f) / 0.4f));
            g.setColour (col.withAlpha (0.35f)); g.fillEllipse (c.x - 7, c.y - 7, 14, 14);
        }
        g.setColour (col); g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7, 7);
        g.setColour (Colours::black.withAlpha (0.35f)); g.drawEllipse (c.x - 3.5f, c.y - 3.5f, 7, 7, 0.8f);
        g.setFont (ui::font (6.5f, 2, 0.2f)); g.setColour (ui::capSub);
        g.drawText ("HEAT", Rectangle<float> (780, 294, 40, 9), Justification::centred, false);
    }

    // tips line
    const bool tips = param ("tips") > 0.5f;
    g.setFont (ui::font (10.0f, 1, 0.04f));
    const String t = tips ? (tipText.isNotEmpty() ? tipText : defaultTip) : String ("Mastering EQ");
    {
        const Rectangle<float> r (440, (float) baseH - 44, (float) baseW - 880, 40);
        g.setColour (Colours::white.withAlpha (0.4f));
        g.drawFittedText (t, r.translated (0, 1.0f).toNearestInt(), Justification::centred, 3, 1.0f);
        g.setColour (Colour (0xff26282b));
        g.drawFittedText (t, r.toNearestInt(), Justification::centred, 3, 1.0f);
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
    const bool tipsOn = param ("tips") > 0.5f;
    if ((bool) tipsBtn.getProperties()["ledOn"] != tipsOn) { tipsBtn.getProperties().set ("ledOn", tipsOn); tipsBtn.repaint(); }

    const bool ms = param ("ms") > 0.5f, link = param ("link") > 0.5f;
    if (link != lastLink) attachChannels();
    if (ms != lastMs || link != lastLink) { lastMs = ms; lastLink = link; repaint (0, 0, baseW, 60); }

    const float heat = proc.engine.warmHeat();
    if (std::abs (heat - heatShown) > 0.02f) { heatShown = heat; repaint (780, 276, 40, 30); }

    const float gm = proc.engine.gainMatchDb();
    if (param ("match") > 0.5f && std::abs (gm - gmShown) > 0.05f) { gmShown = gm; repaint (720, 368, 160, 20); }
}
