// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  ModPanel.h : composants de la matrice de modulation et des onglets
//    TabBar        : onglets texte (FILTRE F1|F2, ENVELOPES, LFO, EFFECTS)
//    ModDestButton : destination d'un emplacement (menu des destinations valides)
//    AmountBar     : quantité bipolaire -100 % .. +100 % (glisser, double-clic = 0)
//    ModSlotsView  : les 8 emplacements d'une source, 4 visibles à la fois (pages 1-4 / 5-8)
// =============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include "PlexisLookAndFeel.h"
#include "../Parameters.h"
#include "../dsp/ModMatrix.h"

// ---------------------------------------------------------------------------
class TabBar : public juce::Component
{
public:
    std::function<void (int)> onSelect;
    explicit TabBar (juce::StringArray names) : labels (std::move (names)) {}
    void setSelected (int s) { if (s != sel) { sel = s; repaint(); } }
    int getSelected() const { return sel; }
    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        const int n = labels.size();
        const float gap = 6.0f, w = ((float) getWidth() - gap * (float) (n - 1)) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            auto r = juce::Rectangle<float> ((w + gap) * (float) i, 0.0f, w, (float) getHeight());
            const bool on = i == sel;
            g.setColour (on ? accentDim : lcdBg); g.fillRoundedRectangle (r, 4.0f);
            g.setColour (on ? accent : (i == hover ? accentDim : panelEdge)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, on ? 1.6f : 1.0f);
            g.setColour (on ? juce::Colours::white : textDim); g.setFont (font (13.0f, true, 0.04f));
            g.drawText (labels[i], r, juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { const int i = indexAt (e.x); if (i >= 0 && onSelect) onSelect (i); }
    void mouseMove (const juce::MouseEvent& e) override { const int i = indexAt (e.x); if (i != hover) { hover = i; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
private:
    int indexAt (int x) const
    {
        const int n = labels.size();
        const float gap = 6.0f, w = ((float) getWidth() - gap * (float) (n - 1)) / (float) n;
        const int i = (int) ((float) x / (w + gap));
        return juce::isPositiveAndBelow (i, n) ? i : -1;
    }
    juce::StringArray labels; int sel = 0, hover = -1;
};

// ---------------------------------------------------------------------------
class ModDestButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    using Types = std::function<void (plexis::SourceType*)>;
    ModDestButton (juce::AudioProcessorValueTreeState& s, const char* paramId, Types t) : getTypes (std::move (t))
    {
        auto* p = s.getParameter (paramId);
        attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { dest = juce::roundToInt (v); repaint(); }, nullptr);
        attachment->sendInitialUpdate();
        setTooltip ("Destination de la modulation (clic : menu)");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        plexis::SourceType t[plexis::kNumOscillators]; getTypes (t);
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (lcdBg); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (hover ? accent : panelEdge); g.drawRoundedRectangle (r, 4.0f, 1.0f);
        char buf[48]; plexis::modDestName (dest, t, buf, 48);
        const bool ok = dest == 0 || plexis::modDestValid (dest, t);
        g.setColour (dest == 0 ? textDim : (ok ? accentText : textDim.withAlpha (0.6f))); g.setFont (font (12.0f, true, 0.03f));
        g.drawText (juce::String (buf), getLocalBounds().reduced (8, 0), juce::Justification::centredLeft);
        juce::Path tri; const float cx = (float) getWidth() - 12.0f, cy = (float) getHeight() * 0.5f;
        tri.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3); g.setColour (textDim); g.fillPath (tri);
    }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override
    {
        plexis::SourceType t[plexis::kNumOscillators]; getTypes (t);
        juce::PopupMenu m, glob;
        m.addItem (1, "OFF", true, dest == 0);
        char buf[48];
        for (int d = 1; d < plexis::kModDestOscBase; ++d) { plexis::modDestName (d, t, buf, 48); glob.addItem (d + 1, buf, true, d == dest); }
        for (int d = plexis::kModDestFxBase; d < plexis::kNumModDest; ++d) { plexis::modDestName (d, t, buf, 48); glob.addItem (d + 1, buf, true, d == dest); }
        m.addSubMenu ("PITCH / FILTERS", glob);
        for (int o = 0; o < plexis::kNumOscillators; ++o)
        {
            juce::PopupMenu sub;
            for (int k = 0; k < plexis::kModDestPerOsc; ++k)
            {
                const int d = plexis::modDestOsc (o, k);
                if (! plexis::modDestValid (d, t)) continue;
                plexis::modDestName (d, t, buf, 48); sub.addItem (d + 1, buf, true, d == dest);
            }
            m.addSubMenu ("OSC " + juce::String (o + 1), sub);
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                         [this] (int r) { if (r > 0) attachment->setValueAsCompleteGesture ((float) (r - 1)); });
    }
    int getDest() const { return dest; }
private:
    Types getTypes; int dest = 0; bool hover = false;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// ---------------------------------------------------------------------------
class AmountBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    AmountBar (juce::AudioProcessorValueTreeState& s, const char* paramId)
    {
        param = s.getParameter (paramId);
        attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v) { value = v; repaint(); }, nullptr);
        attachment->sendInitialUpdate();
        setTooltip ("Quantite -100 % .. +100 % (glisser ; double-clic : 0)");
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    }
    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (lcdBg); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (panelEdge); g.drawRoundedRectangle (r, 4.0f, 1.0f);
        const float mid = r.getCentreX(), half = r.getWidth() * 0.5f - 3.0f, x = mid + value * half;
        auto bar = juce::Rectangle<float> (std::min (mid, x), r.getY() + 3, std::abs (x - mid), r.getHeight() - 6);
        g.setColour (accentDim); g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (accent); g.fillRect (x - 1.0f, r.getY() + 2, 2.0f, r.getHeight() - 4);
        g.setColour (panelEdge.brighter (0.4f)); g.fillRect (mid - 0.5f, r.getY() + 2, 1.0f, r.getHeight() - 4);
        g.setColour (std::abs (value) < 0.005f ? textDim : juce::Colours::white); g.setFont (font (11.5f, true));
        const int pct = juce::roundToInt (value * 100.0f);
        g.drawText ((pct > 0 ? "+" : "") + juce::String (pct) + " %", getLocalBounds(), juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent& e) override { attachment->beginGesture(); set (e.x); }
    void mouseDrag (const juce::MouseEvent& e) override { set (e.x); }
    void mouseUp (const juce::MouseEvent&) override { attachment->endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { attachment->setValueAsCompleteGesture (0.0f); }
private:
    void set (int x)
    {
        float v = ((float) x / (float) getWidth()) * 2.0f - 1.0f;
        v = juce::jlimit (-1.0f, 1.0f, std::round (v * 100.0f) / 100.0f);
        if (std::abs (v) < 0.03f) v = 0.0f;
        attachment->setValueAsPartOfGesture (v);
    }
    juce::RangedAudioParameter* param = nullptr; float value = 0.0f;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};
