// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  OscPanel.h : composants du panneau OSCILLATORS
//    SourceTabs     : 4 onglets « 1 · VA », « 2 · WT »… (sélection de la source éditée)
//    WavetableView  : affichage 3D (cascade) de la table, trame courante, barre FRAME n / 64
//    ActionButton   : bouton à clic simple (IMPORT WAV)
// =============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "PlexisLookAndFeel.h"
#include "../dsp/wavetable/Wavetable.h"

// ---------------------------------------------------------------------------
class SourceTabs : public juce::Component
{
public:
    std::function<void (int)> onSelect;
    std::function<int (int)> typeOf;          // 0 = VA, 1 = WT

    void setSelected (int s) { if (s != sel) { sel = s; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        const int n = 4;
        const float gap = 6.0f, w = ((float) getWidth() - gap * (float) (n - 1)) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            auto r = juce::Rectangle<float> ((w + gap) * (float) i, 0.0f, w, (float) getHeight());
            const bool on = i == sel;
            g.setColour (on ? accentDim : lcdBg); g.fillRoundedRectangle (r, 4.0f);
            g.setColour (on ? accent : (i == hover ? accentDim : panelEdge)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, on ? 1.6f : 1.0f);
            const int t = typeOf ? typeOf (i) : 0;
            g.setColour (on ? juce::Colours::white : textDim);
            g.setFont (font (14.0f, true, 0.04f));
            g.drawText (juce::String (i + 1) + juce::String::fromUTF8 (" \xc2\xb7 ") + (t == 1 ? "WAVETABLE" : "VA"), r, juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { const int i = indexAt (e.x); if (i >= 0 && onSelect) onSelect (i); }
    void mouseMove (const juce::MouseEvent& e) override { const int i = indexAt (e.x); if (i != hover) { hover = i; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
private:
    int indexAt (int x) const
    {
        const float gap = 6.0f, w = ((float) getWidth() - gap * 3.0f) / 4.0f;
        const int i = (int) ((float) x / (w + gap));
        return juce::isPositiveAndBelow (i, 4) ? i : -1;
    }
    int sel = 0, hover = -1;
};

// ---------------------------------------------------------------------------
class ActionButton : public juce::Button
{
public:
    explicit ActionButton (const juce::String& t) : juce::Button (t) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool hover, bool down) override
    {
        using namespace PlexisTheme;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (down ? accentDim : (hover ? accentDim.withAlpha (0.55f) : lcdBg)); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (hover ? accent : panelEdge); g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (accentText); g.setFont (font (12.5f, true, 0.05f));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
    }
};

// ---------------------------------------------------------------------------
class WavetableView : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct State { const plexis::WaveTable* table = nullptr; float position = 0.0f; bool ppg = false; };
    std::function<State()> getState;
    std::function<void (float v, int phase)> onPosition;     // phase : 0 début, 1 glissement, 2 fin

    WavetableView() { setTooltip ("Glisser horizontalement : POSITION dans la table"); setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); }

    // Appelé par la minuterie : repeint seulement si l'état affiché a changé
    void refresh()
    {
        const State s = getState ? getState() : State();
        if (s.table != shown.table || s.ppg != shown.ppg || std::abs (s.position - shown.position) > 1.0e-4f || statusDirty)
        {
            shown = s; statusDirty = false; repaint();
        }
    }
    void setStatus (const juce::String& s, bool error) { status = s; statusError = error; statusTicks = 150; statusDirty = true; }
    void tickStatus() { if (statusTicks > 0 && --statusTicks == 0) { status.clear(); statusDirty = true; } }

    static constexpr int kLines = 32, kPts = 192, kDisplayLevel = 4;   // niveau 4 : 64 harmoniques

    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        auto r = getLocalBounds().toFloat();
        g.setColour (lcdBg); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (panelEdge); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);

        auto head = r.reduced (10.0f, 0.0f).removeFromTop (22.0f);
        auto foot = r.reduced (10.0f, 0.0f).removeFromBottom (24.0f);
        auto plot = r.reduced (10.0f, 0.0f).withTop (head.getBottom()).withBottom (foot.getY() - 2.0f);

        const auto* t = shown.table;
        g.setColour (accentText); g.setFont (font (12.0f, true, 0.06f));
        g.drawText (t != nullptr ? juce::String (t->name).toUpperCase() : juce::String ("LOADING..."), head, juce::Justification::centredLeft);
        if (status.isNotEmpty())
        {
            g.setColour (statusError ? ledOn : textDim); g.setFont (font (10.5f, false));
            g.drawFittedText (status, head.withLeft (head.getX() + 150.0f).toNearestInt(), juce::Justification::centredRight, 1);
        }

        // grille
        g.setColour (juce::Colour (0xff1b2d4d).withAlpha (0.8f));
        for (int i = 0; i <= 4; ++i) g.drawHorizontalLine ((int) (plot.getY() + plot.getHeight() * (float) i / 4.0f), plot.getX(), plot.getRight());

        if (t != nullptr)
        {
            const float amp = plot.getHeight() * 0.20f;
            const float baseW = plot.getWidth() * 0.62f;
            const float sx = (plot.getWidth() - baseW) / (float) (kLines - 1);
            const float sy = (plot.getHeight() - 2.0f * amp - 6.0f) / (float) (kLines - 1);
            const int len = plexis::kWtMipLen[kDisplayLevel];

            auto buildLine = [&] (float frameF, int k /* 0 = devant */, juce::Path& line, juce::Path& fill)
            {
                const int f0 = juce::jlimit (0, plexis::kWtFrames - 1, (int) frameF);
                const int f1 = juce::jmin (f0 + 1, plexis::kWtFrames - 1);
                const float fr = shown.ppg ? 0.0f : frameF - (float) f0;
                const float* a = t->frame (kDisplayLevel, shown.ppg ? juce::jlimit (0, plexis::kWtFrames - 1, juce::roundToInt (frameF)) : f0);
                const float* b = t->frame (kDisplayLevel, f1);
                const float ox = plot.getX() + sx * (float) k, oy = plot.getBottom() - amp - 3.0f - sy * (float) k;
                for (int i = 0; i <= kPts; ++i)
                {
                    const int idx = juce::jmin (len - 1, i * len / kPts);
                    const float v = shown.ppg ? a[idx] : a[idx] + (b[idx] - a[idx]) * fr;
                    const float x = ox + baseW * (float) i / (float) kPts, y = oy - amp * juce::jlimit (-1.2f, 1.2f, v);
                    if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
                }
                fill = line;
                fill.lineTo (ox + baseW, oy + amp + sy + 2.0f); fill.lineTo (ox, oy + amp + sy + 2.0f); fill.closeSubPath();
            };

            // cascade de fond (32 lignes) : mise en cache dans une image, reconstruite seulement si la table, le mode PPG,
            // la taille ou l'échelle d'écran changent ; le glissement de POSITION ne redessine que la trame courante
            const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
            const auto plotI = plot.toNearestInt();
            if (! cache.isValid() || cacheTable != t || cachePpg != shown.ppg || cacheScale != scale || cache.getWidth() != juce::roundToInt ((float) plotI.getWidth() * scale)
                || cache.getHeight() != juce::roundToInt ((float) plotI.getHeight() * scale))
            {
                cache = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) plotI.getWidth() * scale)), juce::jmax (1, juce::roundToInt ((float) plotI.getHeight() * scale)), true);
                cacheTable = t; cachePpg = shown.ppg; cacheScale = scale;
                juce::Graphics ig (cache);
                ig.addTransform (juce::AffineTransform::translation ((float) -plotI.getX(), (float) -plotI.getY()).scaled (scale));
                ig.reduceClipRegion (plotI);
                for (int k = kLines - 1; k >= 0; --k)                       // du fond vers l'avant
                {
                    juce::Path line, fill;
                    buildLine ((float) k * (float) (plexis::kWtFrames - 1) / (float) (kLines - 1), k, line, fill);
                    ig.setColour (panel.darker (0.4f)); ig.fillPath (fill);
                    const float depth = 1.0f - (float) k / (float) (kLines - 1);
                    ig.setColour (accent.withAlpha (0.22f + 0.5f * depth));
                    ig.strokePath (line, juce::PathStrokeType (1.0f));
                }
            }
            g.saveState(); g.reduceClipRegion (plotI);
            g.drawImage (cache, plotI.getX(), plotI.getY(), plotI.getWidth(), plotI.getHeight(), 0, 0, cache.getWidth(), cache.getHeight());
            // trame courante : mise en évidence (ligne placée à la profondeur de la position)
            const float frameF = juce::jlimit (0.0f, 1.0f, shown.position) * (float) (plexis::kWtFrames - 1);
            const float kPos = frameF * (float) (kLines - 1) / (float) (plexis::kWtFrames - 1);
            juce::Path line, fill;
            buildLine (shown.ppg ? (float) juce::roundToInt (frameF) : frameF, 0, line, fill);
            line.applyTransform (juce::AffineTransform::translation (sx * kPos, -sy * kPos));
            g.setColour (accent.withAlpha (0.25f)); g.strokePath (line, juce::PathStrokeType (5.0f));
            g.setColour (juce::Colour (0xffeaffff)); g.strokePath (line, juce::PathStrokeType (1.8f));
            g.restoreState();
        }

        // barre FRAME n / 64
        const int frame = 1 + juce::jlimit (0, plexis::kWtFrames - 1, juce::roundToInt (shown.position * (float) (plexis::kWtFrames - 1)));
        g.setColour (textDim); g.setFont (font (11.0f, true, 0.05f));
        g.drawText ("FRAME " + juce::String (frame) + " / " + juce::String (plexis::kWtFrames), foot.removeFromLeft (110.0f), juce::Justification::centredLeft);
        auto bar = foot.reduced (0.0f, 8.0f);
        g.setColour (juce::Colour (0xff1b2d4d)); g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (accent); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, shown.position)).withTrimmedRight (0.0f), 2.0f);
        if (shown.ppg) { g.setColour (accentText); g.setFont (font (10.0f)); g.drawText ("PPG", foot.withTrimmedLeft (foot.getWidth() - 30.0f), juce::Justification::centredRight); }
    }

    void mouseDown (const juce::MouseEvent& e) override { if (onPosition) { onPosition (valueAt (e.x), 0); } }
    void mouseDrag (const juce::MouseEvent& e) override { if (onPosition) onPosition (valueAt (e.x), 1); }
    void mouseUp (const juce::MouseEvent&) override { if (onPosition) onPosition (-1.0f, 2); }

private:
    float valueAt (int x) const { return juce::jlimit (0.0f, 1.0f, ((float) x - 10.0f) / juce::jmax (1.0f, (float) getWidth() - 20.0f)); }
    State shown;
    juce::Image cache; const plexis::WaveTable* cacheTable = nullptr; bool cachePpg = false; float cacheScale = 0.0f;
    juce::String status; bool statusError = false, statusDirty = false; int statusTicks = 0;
};
