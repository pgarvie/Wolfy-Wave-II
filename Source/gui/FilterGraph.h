// =============================================================================
//  PLEXIS Labs — Wolfy Wave II
//  FilterGraph.h : graphe de réponse en fréquence (F1, F2 et résultat selon le routage)
//  Courbe théorique petit signal (voir dsp/FilterResponse.h) : sans DRIVE, sans modulation, sans FEEDBACK.
// =============================================================================
#pragma once
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PlexisLookAndFeel.h"
#include "dsp/FilterResponse.h"

struct FilterGraph : public juce::Component
{
    struct State
    {
        bool on1 = true, on2 = false, serial = true;
        plexis::FilterType t1 = plexis::FilterType::LP24, t2 = plexis::FilterType::LP24;
        float cut1 = 1000.0f, cut2 = 1000.0f, res1 = 0.0f, res2 = 0.0f, balance = 0.0f;
    };
    std::function<State()> getState;
    static constexpr double kFs = 48000.0, kLoHz = 20.0, kHiHz = 20000.0, kDbLo = -60.0, kDbHi = 24.0;

    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        auto r = getLocalBounds().toFloat();
        g.setColour (lcdBg); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (panelEdge); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        const auto a = r.reduced (44.0f, 14.0f).withTrimmedBottom (12.0f);
        auto xOf = [&] (double hz) { return a.getX() + a.getWidth() * (float) (std::log (hz / kLoHz) / std::log (kHiHz / kLoHz)); };
        auto yOf = [&] (double db) { return a.getBottom() - a.getHeight() * (float) ((juce::jlimit (kDbLo, kDbHi, db) - kDbLo) / (kDbHi - kDbLo)); };

        // grille
        g.setFont (font (10.5f)); 
        for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            g.setColour (juce::Colour (0xff16294a)); g.fillRect (xOf (hz), a.getY(), 1.0f, a.getHeight());
            g.setColour (textDim); g.drawText (hz >= 1000.0 ? juce::String (hz / 1000.0, hz == 1000.0 || hz >= 2000.0 ? 0 : 1) + "k" : juce::String ((int) hz),
                                               juce::Rectangle<float> (xOf (hz) - 20, a.getBottom() + 1, 40, 12), juce::Justification::centred);
        }
        for (double db : { -48.0, -36.0, -24.0, -12.0, 0.0, 12.0, 24.0 })
        {
            g.setColour (db == 0.0 ? juce::Colour (0xff2a4778) : juce::Colour (0xff16294a)); g.fillRect (a.getX(), yOf (db), a.getWidth(), 1.0f);
            g.setColour (textDim); g.drawText (juce::String ((int) db), juce::Rectangle<float> (r.getX() + 4, yOf (db) - 6, 34, 12), juce::Justification::centredRight);
        }
        if (! getState) return;
        const auto s = getState();
        auto build = [&] (auto fn)
        {
            juce::Path p; const int N = 360;
            for (int i = 0; i <= N; ++i)
            {
                const double hz = kLoHz * std::pow (kHiHz / kLoHz, (double) i / N);
                const float x = xOf (hz), y = yOf (fn (hz));
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            return p;
        };
        auto single = [&] (bool on, plexis::FilterType t, float cut, float res)
        { return [=] (double hz) { return on ? 20.0 * std::log10 (std::max (1.0e-6, std::abs (plexis::filterResponse (t, hz, cut, res, kFs)))) : 0.0; }; };
        auto total = [&] (double hz)
        { return plexis::filterChainDb (s.on1, s.t1, s.cut1, s.res1, s.on2, s.t2, s.cut2, s.res2, s.serial, s.balance, hz, kFs); };

        // courbes individuelles (discrètes) puis courbe résultante (remplie)
        if (s.on2)
        {
            g.setColour (juce::Colour (0xff6fb7e8).withAlpha (0.35f)); g.strokePath (build (single (s.on1, s.t1, s.cut1, s.res1)), juce::PathStrokeType (1.2f));
            g.setColour (juce::Colour (0xffe8b86f).withAlpha (0.45f)); g.strokePath (build (single (true, s.t2, s.cut2, s.res2)), juce::PathStrokeType (1.2f));
        }
        auto p = build (total);
        juce::Path fill (p); fill.lineTo (a.getRight(), a.getBottom()); fill.lineTo (a.getX(), a.getBottom()); fill.closeSubPath();
        g.setColour (accent.withAlpha (0.12f)); g.fillPath (fill);
        g.setColour (accent.withAlpha (0.28f)); g.strokePath (p, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accentText); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        // repères de coupure
        auto mark = [&] (float cut, juce::Colour c) { g.setColour (c.withAlpha (0.55f)); const float x = xOf (cut); g.fillRect (x, a.getBottom() - 8.0f, 1.5f, 8.0f); };
        if (s.on1) mark (s.cut1, juce::Colour (0xff6fb7e8));
        if (s.on2) mark (s.cut2, juce::Colour (0xffe8b86f));
        g.setColour (textDim); g.setFont (font (10.0f, true, 0.04f));
        g.drawText ("dB", juce::Rectangle<float> (r.getX() + 4, r.getY() + 2, 30, 12), juce::Justification::centredLeft);
    }
};
