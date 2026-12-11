// =============================================================================
//  PLEXIS Labs — LookAndFeel Wolfy Wave (hérité de Monty, palette cyan prévue en M6)
//  Toutes les couleurs sont regroupées dans PlexisTheme.
//  Identité cyan : panneau nuit #101c33, accent #19d9ff, boutons crème, voyants rouges.
// =============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace PlexisTheme
{
    using juce::Colour;
    inline const Colour bgTop        { 0xff0a1426 };
    inline const Colour bgBottom     { 0xff04070f };
    inline const Colour panel        { 0xff101c33 };
    inline const Colour panelEdge    { 0xff25406b };
    inline const Colour panelShadow  { 0xff000000 };
    inline const Colour headerStrip  { 0xff091224 };
    inline const Colour topBar       { 0xff050912 };
    inline const Colour accent       { 0xff19d9ff };   // cyan Wolfy Wave
    inline const Colour accentText   { 0xff7fe8ff };   // titres, valeurs
    inline const Colour accentDim    { 0xff0b5f78 };
    inline const Colour text         { 0xffeaf6ff };
    inline const Colour textDim      { 0xff8fa6c4 };
    inline const Colour textGrey     { 0xff5f7596 };   // libellé grisé (LEGATO en POLY)
    inline const Colour track        { 0xff0a1526 };
    inline const Colour ledOff       { 0xff2a1b2e };
    inline const Colour ledOn        { 0xffff3d2e };
    inline const Colour ledOnLight   { 0xffff8a74 };
    inline const Colour lcdBg        { 0xff040810 };
    inline const Colour lcdText      { 0xffa8eeff };
    inline const Colour pointer      { 0xff0e1a30 };
    inline const Colour rockerBg     { 0xff070e1e };
    inline const Colour woodLight    { 0xff6b4428 };
    inline const Colour woodMid      { 0xff4a2c18 };
    inline const Colour woodDark     { 0xff3a2112 };

    inline juce::Font font (float size, bool bold = true, float tracking = 0.0f)
    {
        return juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular").withKerningFactor (tracking));
    }
}

class PlexisLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PlexisLookAndFeel()
    {
        using namespace PlexisTheme;
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::ComboBox::backgroundColourId, lcdBg);
        setColour (juce::ComboBox::textColourId, lcdText);
        setColour (juce::ComboBox::outlineColourId, panelEdge);
        setColour (juce::ComboBox::arrowColourId, accentText);
        setColour (juce::PopupMenu::backgroundColourId, headerStrip);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accentDim);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::Label::textColourId, text);
        setColour (juce::BubbleComponent::backgroundColourId, lcdBg);
        setColour (juce::BubbleComponent::outlineColourId, accent);
        setColour (juce::TooltipWindow::backgroundColourId, lcdBg);
        setColour (juce::TooltipWindow::textColourId, lcdText);
    }

    // Les potentiomètres tournent de 225° à 495° (7h30 -> 4h30)
    static constexpr float kArcStart = juce::degreesToRadians (225.0f);
    static constexpr float kArcEnd   = juce::degreesToRadians (495.0f);

    // ---- Potentiomètre : anneau (5 px) bleu, corps crème, index sombre jusqu'au centre ----
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAng, float endAng, juce::Slider& s) override
    {
        using namespace PlexisTheme;
        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto c = bounds.getCentre();
        const float ang = startAng + pos * (endAng - startAng);

        const float arcW = 5.0f, arcR = radius - arcW * 0.5f;
        juce::Path trackPath; trackPath.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, kArcStart, kArcEnd, true);
        g.setColour (track);
        g.strokePath (trackPath, juce::PathStrokeType (arcW, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        if (ang > kArcStart + 0.01f)
        {
            juce::Path arc; arc.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, kArcStart, ang, true);
            g.setColour (s.isEnabled() ? accent : accentDim);
            g.strokePath (arc, juce::PathStrokeType (arcW, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        }

        // corps crème (inset 7 px), ombre portée
        const float bodyR = radius - 7.0f;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (c.x - bodyR, c.y - bodyR + 2.0f, bodyR * 2, bodyR * 2);
        juce::ColourGradient grad (Colour (0xfffbf6e3), c.x - bodyR * 0.30f, c.y - bodyR * 0.44f, Colour (0xffa89f80), c.x + bodyR * 0.7f, c.y + bodyR * 0.9f, true);
        grad.addColour (0.6, Colour (0xffd8cfae));
        g.setGradientFill (grad);
        g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawEllipse (c.x - bodyR + 1.0f, c.y - bodyR + 1.0f, bodyR * 2 - 2.0f, bodyR * 2 - 2.0f, 1.0f);

        // index : du centre vers le bord du corps
        juce::Path ptr; ptr.addRoundedRectangle (-1.25f, -(radius - 9.0f), 2.5f, radius - 9.0f, 1.0f);
        g.setColour (pointer);
        g.fillPath (ptr, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }

    // ---- Interrupteur à DEL ------------------------------------------------------
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hover, bool) override
    {
        using namespace PlexisTheme;
        auto r = b.getLocalBounds().toFloat();
        const bool enabled = b.isEnabled();
        auto led = juce::Rectangle<float> (0.0f, 1.0f, 22.0f, 12.0f);
        drawLed (g, led, b.getToggleState() && enabled, hover && enabled);
        g.setColour (enabled ? text : textGrey);
        g.setFont (font (11.0f, true, 0.0f));
        g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (29.0f).toNearestInt().withTop (0), juce::Justification::topLeft, 2, 1.0f);
    }

    static void drawLed (juce::Graphics& g, juce::Rectangle<float> led, bool on, bool hover)
    {
        using namespace PlexisTheme;
        if (on)
        {
            g.setColour (juce::Colour (0xffff5a46).withAlpha (0.28f));
            g.fillRoundedRectangle (led.expanded (3.0f), 4.5f);
            juce::ColourGradient lg (ledOnLight, led.getCentreX(), led.getY(), ledOn, led.getCentreX(), led.getBottom(), false);
            g.setGradientFill (lg);
        }
        else g.setColour (hover ? ledOff.brighter (0.25f) : ledOff);
        g.fillRoundedRectangle (led, 2.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (led.reduced (0.5f), 2.0f, 1.0f);
    }

    // ---- Afficheur LCD (listes déroulantes) ----------------------------------------
    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        using namespace PlexisTheme;
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (lcdBg); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (panelEdge); g.drawRoundedRectangle (r, 4.0f, 1.0f);
        juce::Path tri; const float ax = (float) w - 10.0f, ay = (float) h * 0.5f;
        tri.addTriangle (ax - 3.5f, ay - 2.0f, ax + 3.5f, ay - 2.0f, ax, ay + 2.5f);
        g.setColour (accentText.withAlpha (0.8f)); g.fillPath (tri);
    }
    juce::Font getComboBoxFont (juce::ComboBox& box) override
    {
        return PlexisTheme::font (box.getProperties().getWithDefault ("bigFont", false) ? 15.0f : 13.0f);
    }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (2, 1, box.getWidth() - 18, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setJustificationType (juce::Justification::centred);
    }
    juce::Font getPopupMenuFont() override { return PlexisTheme::font (14.0f, false); }

    // ---- Bulle de valeur pendant la manipulation -------------------------------------
    juce::Font getSliderPopupFont (juce::Slider&) override { return PlexisTheme::font (13.0f); }
    void drawBubble (juce::Graphics& g, juce::BubbleComponent&, const juce::Point<float>&, const juce::Rectangle<float>& body) override
    {
        using namespace PlexisTheme;
        g.setColour (lcdBg.withAlpha (0.95f)); g.fillRoundedRectangle (body, 3.0f);
        g.setColour (accent); g.drawRoundedRectangle (body.reduced (0.5f), 3.0f, 1.0f);
    }
};
