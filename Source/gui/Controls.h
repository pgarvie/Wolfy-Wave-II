// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  Controls.h : contrôles de l'interface reliés aux paramètres (APVTS)
//    Knob          : potentiomètre + étiquette (ou valeur sous le bouton)
//    RockerSwitch  : interrupteur à bascule (ON, GLIDE, RELEASE)
//    LedToggle     : interrupteur à DEL (paramètre booléen)
//    RadioGrid     : DEL exclusives (paramètre à choix) placées librement (MONO/POLY, MAN/ENV/LFO 1/LFO 2)
//    IconSelector  : case à icône qui fait défiler les choix (forme d'onde, type de filtre, forme du LFO)
//    LcdChoice     : afficheur LCD déroulant
//    ChorusPad     : bouton lumineux I / II (paramètre booléen)
//    NoiseColorStrip : barre blanc ↔ rose
//    Wheel         : molette verticale (PITCH avec rappel au centre, MOD)
//    LevelMeter    : vumètre vertical
//    ChevronButton : boutons < > du sélecteur de préset
// =============================================================================
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PlexisLookAndFeel.h"
#include "../Parameters.h"

using APVTS = juce::AudioProcessorValueTreeState;

// ---------------------------------------------------------------------------
class Knob : public juce::Component
{
public:
    enum class Text { Label, Value, Both, None };   // Both : valeur sous le bouton, puis libellé

    Knob (APVTS& s, const char* paramId, const juce::String& labelText, Text mode = Text::Label,
          float startDeg = 225.0f, float endDeg = 495.0f)
        : label (labelText), textMode (mode)
    {
        setInterceptsMouseClicks (false, true);
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::degreesToRadians (startDeg), juce::degreesToRadians (endDeg), true);
        slider.setPopupDisplayEnabled (true, false, nullptr);
        slider.setVelocityBasedMode (false);
        slider.setMouseDragSensitivity (220);
        slider.onValueChange = [this] { if (textMode == Text::Value || textMode == Text::Both) repaint(); };
        addAndMakeVisible (slider);
        attachment = std::make_unique<APVTS::SliderAttachment> (s, paramId, slider);
        if (auto* p = s.getParameter (paramId)) slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        slider.setTooltip (s.getParameter (paramId)->getName (64));
    }

    // Place le bouton : centre (cx, cy) et diamètre d, en coordonnées logiques
    void place (float cx, float cy, float d, int w = 110)
    {
        diameter = juce::roundToInt (d);
        setBounds (juce::roundToInt (cx - (float) w * 0.5f), juce::roundToInt (cy - d * 0.5f), w, diameter + 34);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        auto area = juce::Rectangle<int> (0, diameter + 4, getWidth(), 30);
        if (textMode == Text::Label)
        {
            g.setColour (text);
            g.setFont (font (11.0f, true, 0.04f));
            g.drawFittedText (label, area.translated (0, 1), juce::Justification::centredTop, 2, 1.0f);
        }
        else if (textMode == Text::Both)
        {
            g.setColour (accentText); g.setFont (font (11.5f));
            g.drawText (slider.getTextFromValue (slider.getValue()), area.withHeight (15), juce::Justification::centredTop);
            g.setColour (text); g.setFont (font (11.0f, true, 0.04f));
            g.drawText (label, area.withTop (area.getY() + 15).withHeight (14), juce::Justification::centredTop);
        }
        else if (textMode == Text::Value)
        {
            g.setColour (accentText);
            g.setFont (font (12.0f));
            g.drawText (slider.getTextFromValue (slider.getValue()), area.withHeight (18), juce::Justification::centredTop);
        }
    }
    void resized() override
    {
        slider.setBounds (juce::Rectangle<int> (diameter, diameter).withCentre ({ getWidth() / 2, diameter / 2 }));
    }

    juce::Slider slider;
private:
    juce::String label;
    Text textMode;
    int diameter = 50;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// ---------------------------------------------------------------------------
// Chemin « M x y L x y Q cx cy x y » dans une boîte de 24 × 14 (viewBox de la maquette) mise à l'échelle de r
inline juce::Path makeSvgPath (const char* d, juce::Rectangle<float> r)
{
    juce::Path p;
    juce::StringArray tok = juce::StringArray::fromTokens (juce::String (d), " ", "");
    const float sx = r.getWidth() / 24.0f, sy = r.getHeight() / 14.0f;
    auto pt = [&] (int i) { return juce::Point<float> (r.getX() + tok[i].getFloatValue() * sx, r.getY() + tok[i + 1].getFloatValue() * sy); };
    for (int i = 0; i < tok.size();)
    {
        const auto c = tok[i];
        if (c == "M") { p.startNewSubPath (pt (i + 1)); i += 3; }
        else if (c == "L") { p.lineTo (pt (i + 1)); i += 3; }
        else if (c == "Q") { p.quadraticTo (pt (i + 1), pt (i + 3)); i += 5; }
        else ++i;
    }
    return p;
}

// Formes de la maquette (6 formes d'oscillateur + 4 bruits)
inline const char* waveSvg (int idx)
{
    static const char* w[] = {
        "M 1 12 L 12 2 L 23 12",                                   // triangle
        "M 1 12 L 16 2 L 20 12 L 23 8",                            // tri-scie
        "M 1 12 L 11 2 L 11 12 L 21 2 L 21 12",                    // scie
        "M 1 12 L 1 3 L 8 3 L 8 12 L 15 12 L 15 3 L 22 3 L 22 12",  // carré
        "M 1 12 L 1 3 L 12 3 L 12 12 L 18 12 L 18 3 L 23 3",        // impulsion large
        "M 1 12 L 1 3 L 5 3 L 5 12 L 12 12 L 12 3 L 16 3 L 16 12 L 23 12",  // impulsion étroite
        "M 1 7 L 2 2 L 3 11 L 4 4 L 5 12 L 6 3 L 7 9 L 8 1 L 9 10 L 10 5 L 11 12 L 12 2 L 13 8 L 14 3 L 15 11 L 16 1 L 17 9 L 18 4 L 19 12 L 20 3 L 21 8 L 22 2 L 23 7",   // bruit blanc
        "M 1 7 L 3 3 L 4 9 L 6 2 L 8 8 L 9 11 L 11 4 L 13 7 L 14 12 L 16 5 L 18 2 L 19 8 L 21 10 L 23 5",                                                              // bruit rose
        "M 1 8 Q 4 1 7 6 Q 10 12 13 7 Q 16 2 19 8 Q 21 11 23 6",                                                                                                    // bruit rouge
        "M 1 7 L 2 3 L 3 11 L 4 6 L 5 8 L 6 2 L 7 12 L 8 7 L 9 5 L 10 10 L 11 3 L 12 11 L 13 7 L 14 4 L 15 12 L 16 2 L 17 9 L 18 6 L 19 11 L 20 3 L 21 10 L 22 5 L 23 8" }; // bruit violet
    return w[juce::jlimit (0, 9, idx)];
}

// ---------------------------------------------------------------------------
class RockerSwitch : public juce::ToggleButton
{
public:
    RockerSwitch (APVTS& s, const char* paramId, const juce::String& captionText = {}) : caption (captionText)
    {
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, paramId, *this);
        setTooltip (s.getParameter (paramId)->getName (64));
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    static constexpr int kW = 40, kH = 18;

    void paintButton (juce::Graphics& g, bool hover, bool) override
    {
        using namespace PlexisTheme;
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) kW, (float) kH);
        g.setColour (rockerBg); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        const bool on = getToggleState();
        auto thumb = juce::Rectangle<float> (on ? 19.0f : 2.0f, 2.0f, 19.0f, 14.0f);
        juce::ColourGradient grad (on ? juce::Colour (0xffd2f8ff) : juce::Colour (0xff7a82a8), thumb.getX(), thumb.getY(),
                                   on ? accent : juce::Colour (0xff3b4166), thumb.getX(), thumb.getBottom(), false);
        g.setGradientFill (grad); g.fillRoundedRectangle (thumb, 3.0f);
        if (hover) { g.setColour (juce::Colours::white.withAlpha (0.1f)); g.fillRoundedRectangle (thumb, 3.0f); }
        if (caption.isNotEmpty())
        {
            g.setColour (textDim); g.setFont (font (10.0f));
            g.drawText (caption, juce::Rectangle<int> (0, kH + 3, kW, 13), juce::Justification::centred);
        }
    }
private:
    juce::String caption;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// ---------------------------------------------------------------------------
class LedToggle : public juce::Component
{
public:
    LedToggle (APVTS& s, const char* paramId, const juce::String& text)
    {
        button.setButtonText (text);
        addAndMakeVisible (button);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, paramId, button);
        button.setTooltip (s.getParameter (paramId)->getName (64));
        button.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void resized() override { button.setBounds (getLocalBounds()); }
    void setActive (bool a) { button.setEnabled (a); button.repaint(); }
private:
    juce::ToggleButton button;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// ---------------------------------------------------------------------------
// DEL exclusives disposées librement : positions (x, y) de chaque DEL dans le composant
class RadioGrid : public juce::Component, public juce::SettableTooltipClient
{
public:
    RadioGrid (APVTS& s, const char* paramId, const juce::StringArray& labels, std::vector<juce::Point<int>> positions, int cellW = 60)
        : names (labels), pos (std::move (positions)), cw (cellW)
    {
        auto* p = s.getParameter (paramId);
        attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { selected = juce::roundToInt (v); repaint(); }, nullptr);
        attachment->sendInitialUpdate();
        setTooltip (p->getName (64));
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < names.size(); ++i)
        {
            const auto c = pos[(size_t) i];
            PlexisLookAndFeel::drawLed (g, { (float) c.x, (float) c.y + 1.0f, 22.0f, 12.0f }, i == selected, i == hoverIdx);
            g.setColour (PlexisTheme::text); g.setFont (PlexisTheme::font (11.0f));
            g.drawText (names[i], juce::Rectangle<int> (c.x + 29, c.y, cw - 29, 14), juce::Justification::topLeft);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { const int i = indexAt (e.getPosition()); if (i >= 0) attachment->setValueAsCompleteGesture ((float) i); }
    void mouseMove (const juce::MouseEvent& e) override { const int i = indexAt (e.getPosition()); if (i != hoverIdx) { hoverIdx = i; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hoverIdx = -1; repaint(); }
private:
    int indexAt (juce::Point<int> p) const
    {
        for (int i = 0; i < names.size(); ++i)
            if (juce::Rectangle<int> (pos[(size_t) i].x, pos[(size_t) i].y - 2, cw, 18).contains (p)) return i;
        return -1;
    }
    juce::StringArray names; std::vector<juce::Point<int>> pos; int cw;
    int selected = 0, hoverIdx = -1;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// ---------------------------------------------------------------------------
class IconSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Kind { FilterType, LfoWave, Wave };

    IconSelector (APVTS& s, const char* paramId, Kind k) : kind (k)
    {
        param = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (paramId));
        jassert (param != nullptr);
        attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v) { index = juce::roundToInt (v); repaint(); }, nullptr);
        attachment->sendInitialUpdate();
        setTooltip (param->getName (64) + " (clic : suivant, clic droit : liste)");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    int getIndex() const { return index; }

    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        auto r = getLocalBounds().toFloat();
        g.setColour (lcdBg); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (hover ? accent : panelEdge); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);

        float ix = 8.0f, iy = 8.0f;
        if (kind == Kind::LfoWave) { ix = 13.0f; iy = 9.0f; }
        if (kind == Kind::Wave)    { ix = 11.0f; iy = 8.0f; }
        auto icon = r.reduced (ix, iy);
        g.setColour (accentText);
        g.strokePath (makeIcon (icon), juce::PathStrokeType (kind == Kind::FilterType ? 1.6f : 1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (kind == Kind::FilterType)
        {
            g.setFont (font (9.5f)); g.setColour (textDim);
            const char* tag[] = { "24", "12", "BP" };
            g.drawText (tag[juce::jlimit (0, 2, index)], r.reduced (5.0f, 2.0f).removeFromTop (11), juce::Justification::centredRight);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int n = param->choices.size();
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            for (int i = 0; i < n; ++i) m.addItem (i + 1, param->choices[i], true, i == index);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r) { if (r > 0) attachment->setValueAsCompleteGesture ((float) (r - 1)); });
            return;
        }
        attachment->setValueAsCompleteGesture ((float) ((index + 1) % n));
    }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }

private:
    juce::Path makeIcon (juce::Rectangle<float> r) const
    {
        juce::Path p;
        const float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom(), ym = r.getCentreY(), w = r.getWidth();
        if (kind == Kind::Wave) return makeSvgPath (waveSvg (index), r);
        if (kind == Kind::FilterType)
        {
            if (index == 2) // passe-bande
            {
                p.startNewSubPath (x0, y1); p.cubicTo (x0 + w * 0.3f, y1, x0 + w * 0.35f, y0, x0 + w * 0.5f, y0);
                p.cubicTo (x0 + w * 0.65f, y0, x0 + w * 0.7f, y1, x1, y1);
                return p;
            }
            // passe-bas : « M1 4 L10 4 Q15 4 17 12 L23 12 » (maquette) ; Ladder 12 : coude plus tôt
            return makeSvgPath (index == 0 ? "M 1 4 L 10 4 Q 15 4 17 12 L 23 12" : "M 1 4 L 8 4 Q 13 4 16 9 L 23 12", r);
        }
        // LFO
        auto sine = [&]
        {
            for (int i = 0; i <= 40; ++i)
            {
                const float t = (float) i / 40.0f;
                const float y = ym - (y1 - y0) * 0.5f * std::sin (juce::MathConstants<float>::twoPi * t);
                if (i == 0) p.startNewSubPath (x0 + t * w, y); else p.lineTo (x0 + t * w, y);
            }
        };
        switch (index)
        {
            case 0: sine(); break;
            case 1: p.startNewSubPath (x0, y1 - (y1 - y0) * 0.5f); p.lineTo (x0 + w * 0.22f, y0); p.lineTo (x0 + w * 0.5f, y1);
                    p.lineTo (x0 + w * 0.75f, y0); p.lineTo (x1, ym); break;
            case 2: p.startNewSubPath (x0, y1); p.lineTo (x0 + w * 0.5f, y0); p.lineTo (x0 + w * 0.5f, y1); p.lineTo (x1, y0); break;
            case 3: p.startNewSubPath (x0, y0); p.lineTo (x0 + w * 0.5f, y1); p.lineTo (x0 + w * 0.5f, y0); p.lineTo (x1, y1); break;
            case 4: p.startNewSubPath (x0, y1); p.lineTo (x0, y0); p.lineTo (x0 + w * 0.5f, y0); p.lineTo (x0 + w * 0.5f, y1); p.lineTo (x1, y1); p.lineTo (x1, y0); break;
            case 5:
            {
                const float lv[] = { 0.3f, 0.9f, 0.1f, 0.6f, 0.75f };
                p.startNewSubPath (x0, y0 + (y1 - y0) * lv[0]);
                for (int i = 0; i < 5; ++i)
                {
                    const float xa = x0 + w * (float) i / 5.0f, xb = x0 + w * (float) (i + 1) / 5.0f, yy = y0 + (y1 - y0) * lv[i];
                    p.lineTo (xa, yy); p.lineTo (xb, yy);
                }
                break;
            }
            default:
                p.startNewSubPath (x0, ym);
                p.cubicTo (x0 + w * 0.2f, y0, x0 + w * 0.35f, y0 + 4.0f, x0 + w * 0.5f, ym + 3.0f);
                p.cubicTo (x0 + w * 0.65f, y1, x0 + w * 0.8f, y1 - 2.0f, x1, y0 + 6.0f);
                break;
        }
        return p;
    }

    Kind kind;
    juce::AudioParameterChoice* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int index = 0;
    bool hover = false;
};

// ---------------------------------------------------------------------------
class LcdChoice : public juce::Component
{
public:
    LcdChoice (APVTS& s, const char* paramId, bool bigFont = false)
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (paramId)))
            box.addItemList (p->choices, 1);
        box.getProperties().set ("bigFont", bigFont);
        addAndMakeVisible (box);
        attachment = std::make_unique<APVTS::ComboBoxAttachment> (s, paramId, box);
        box.setTooltip (s.getParameter (paramId)->getName (64));
    }
    void resized() override { box.setBounds (getLocalBounds()); }
    juce::ComboBox box;
private:
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

// ---------------------------------------------------------------------------
// Bouton lumineux CHORUS I / II (paramètre booléen)
class ChorusPad : public juce::ToggleButton
{
public:
    ChorusPad (APVTS& s, const char* paramId, const juce::String& t) : label (t)
    {
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, paramId, *this);
        setTooltip (s.getParameter (paramId)->getName (64));
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void paintButton (juce::Graphics& g, bool hover, bool) override
    {
        using namespace PlexisTheme;
        auto r = getLocalBounds().toFloat();
        const bool on = getToggleState();
        if (on)
        {
            g.setColour (accent.withAlpha (0.35f)); g.fillRoundedRectangle (r.expanded (3.0f), 6.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd2f8ff), 0, r.getY(), accent, 0, r.getBottom(), false));
        }
        else g.setColour (headerStrip.brighter (hover ? 0.15f : 0.0f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        g.setColour (on ? juce::Colour (0xff050912) : textDim); g.setFont (font (15.0f));
        g.drawText (label, getLocalBounds(), juce::Justification::centred);
    }
private:
    juce::String label;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// ---------------------------------------------------------------------------
// Barre blanc ↔ rose (couleur du bruit) : dégradé, curseur, glisser horizontal
class NoiseColorStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    NoiseColorStrip (APVTS& s, const char* paramId)
    {
        param = s.getParameter (paramId);
        attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v) { value = v; repaint(); }, nullptr);
        attachment->sendInitialUpdate();
        setTooltip ("Noise color: white <-> pink (glisser)");
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    }
    static constexpr int kBarW = 126, kThumbW = 5;
    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        auto bar = juce::Rectangle<float> (0.0f, 3.0f, (float) kBarW, 17.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe6e8f4), bar.getX(), 0, juce::Colour (0xffe898b0), bar.getRight(), 0, false));
        g.fillRoundedRectangle (bar, 4.0f);
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (bar.reduced (0.5f), 4.0f, 1.0f);
        auto th = juce::Rectangle<float> (value * (float) (kBarW - kThumbW), 0.0f, (float) kThumbW, 23.0f);
        g.setColour (accent); g.fillRoundedRectangle (th, 2.0f);
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (th.reduced (0.5f), 2.0f, 1.0f);
        g.setColour (textDim); g.setFont (font (9.5f));
        g.drawText (u8 ("WHITE \xe2\x97\x82  \xe2\x96\xb8 PINK"), juce::Rectangle<int> (0, 25, kBarW, 13), juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent& e) override { attachment->beginGesture(); set (e.x); }
    void mouseDrag (const juce::MouseEvent& e) override { set (e.x); }
    void mouseUp (const juce::MouseEvent&) override { attachment->endGesture(); }
private:
    void set (int x) { attachment->setValueAsPartOfGesture (juce::jlimit (0.0f, 1.0f, ((float) x - kThumbW * 0.5f) / (float) (kBarW - kThumbW))); }
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    float value = 0.0f;
};

// ---------------------------------------------------------------------------
// Molette verticale. Valeur 0..1 (bas -> haut). PITCH : rappel au centre au relâchement.
class Wheel : public juce::Component, public juce::SettableTooltipClient
{
public:
    Wheel (bool springBack, std::function<void (float)> onChange, float initial)
        : spring (springBack), callback (std::move (onChange)), value (initial), resetValue (initial) {}

    void setValueFromHost (float v)
    {
        if (dragging) return;
        v = juce::jlimit (0.0f, 1.0f, v);
        if (std::abs (v - value) > 0.002f) { value = v; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        auto r = getLocalBounds().toFloat();
        // nervures : bandes 4 px sombres / 2 px claires
        g.setColour (juce::Colour (0xff0a1424)); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colour (0xff1b3052));
        for (float y = r.getY() + 4.0f; y < r.getBottom() - 1.0f; y += 6.0f) g.fillRect (r.getX() + 1.0f, y, r.getWidth() - 2.0f, 2.0f);
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        // repère bleu
        const float top = 8.0f, bottom = r.getBottom() - 8.0f;
        const float y = bottom - value * (bottom - top);
        g.setColour (accent.withAlpha (0.35f)); g.fillRoundedRectangle (r.getX() - 2.0f, y - 4.0f, r.getWidth() + 4.0f, 8.0f, 3.0f);
        g.setColour (accent); g.fillRoundedRectangle (r.getX() - 4.0f, y - 2.5f, r.getWidth() + 8.0f, 5.0f, 2.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override { dragging = true; setFromY (e.position.y); }
    void mouseDrag (const juce::MouseEvent& e) override { if (dragging) setFromY (e.position.y); }
    void mouseUp (const juce::MouseEvent&) override
    {
        dragging = false;
        if (spring) { value = resetValue; callback (value); repaint(); }
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { value = resetValue; callback (value); repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        value = juce::jlimit (0.0f, 1.0f, value + w.deltaY * 0.25f); callback (value); repaint();
    }

private:
    void setFromY (float y)
    {
        const float top = 8.0f, bottom = (float) getHeight() - 8.0f;
        value = juce::jlimit (0.0f, 1.0f, (bottom - y) / (bottom - top));
        if (spring && std::abs (value - resetValue) < 0.012f) value = resetValue;   // cran central
        callback (value); repaint();
    }
    bool spring; std::function<void (float)> callback;
    float value, resetValue; bool dragging = false;
};

// ---------------------------------------------------------------------------
class LevelMeter : public juce::Component
{
public:
    void setLevel (float l)
    {
        l = juce::jlimit (0.0f, 1.0f, l);
        if (std::abs (l - level) > 0.004f) { level = l; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        auto r = getLocalBounds().toFloat();
        g.setColour (rockerBg); g.fillRoundedRectangle (r, 3.0f);
        auto inner = r.reduced (1.0f);
        auto fill = inner.withTop (inner.getBottom() - inner.getHeight() * level);
        juce::ColourGradient gr (juce::Colour (0xffd2f8ff), 0, inner.getY(), juce::Colour (0xff0b5f78), 0, inner.getBottom(), false);
        gr.addColour (0.3, accent);
        g.saveState(); g.reduceClipRegion (fill.toNearestInt()); g.setGradientFill (gr); g.fillRect (inner); g.restoreState();
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    }
private:
    float level = 0.0f;
};

// ---------------------------------------------------------------------------
class ChevronButton : public juce::Button
{
public:
    explicit ChevronButton (bool pointsLeft) : juce::Button (pointsLeft ? "prev" : "next"), left (pointsLeft) {}
    void paintButton (juce::Graphics& g, bool hover, bool down) override
    {
        using namespace PlexisTheme;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (down ? headerStrip : lcdBg); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (hover ? accent : panelEdge); g.drawRoundedRectangle (r, 4.0f, 1.0f);
        const auto c = r.getCentre(); const float d = left ? -1.0f : 1.0f;
        juce::Path p; p.startNewSubPath (c.x - d * 3.5f, c.y - 7.0f); p.lineTo (c.x + d * 3.5f, c.y); p.lineTo (c.x - d * 3.5f, c.y + 7.0f);
        g.setColour (accentText); g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
private:
    bool left;
};
