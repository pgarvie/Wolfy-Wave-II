// =============================================================================
//  PLEXIS Labs — Wolfy Wave II
//  EnvView.h : tracé d'une enveloppe (A / D / S / R et courbes), simulé avec la vraie classe Envelope
// =============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include "PlexisLookAndFeel.h"
#include "../dsp/Envelope.h"

struct EnvView : public juce::Component
{
    // ids : A, D, S, R, curveA, curveD, curveR
    EnvView (juce::AudioProcessorValueTreeState& s, const char* a, const char* d, const char* su, const char* r,
             const char* ca, const char* cd, const char* cr, juce::Colour c)
        : apvts (s), colour (c)
    {
        ids[0] = a; ids[1] = d; ids[2] = su; ids[3] = r; ids[4] = ca; ids[5] = cd; ids[6] = cr;
    }

    // signature des paramètres : permet au propriétaire de ne redessiner que si quelque chose a changé
    size_t signature() const
    {
        size_t h = 1469598103u;
        for (auto* id : ids) h = h * 1099511628211ull + (size_t) std::llround (apvts.getRawParameterValue (id)->load() * 10000.0f);
        return h;
    }

    // Appelé par la minuterie : ne repeint (et ne ressimule l'enveloppe) que si un paramètre a changé
    void refresh() { const size_t h = signature(); if (h != shownSig) { shownSig = h; repaint(); } }

    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        auto r = getLocalBounds().toFloat();
        g.setColour (lcdBg); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (panelEdge); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        auto a = r.reduced (8.0f, 8.0f);

        plexis::AdsrSettings s;
        auto v = [this] (int k) { return apvts.getRawParameterValue (ids[k])->load(); };
        s.attack = v (0); s.decay = v (1); s.sustain = v (2); s.release = v (3); s.curveA = v (4); s.curveD = v (5); s.curveR = v (6);

        // simulation à 2 kHz : attaque, déclin, palier, relâchement
        constexpr float sr = 2000.0f;
        plexis::Envelope e; e.setSampleRate (sr); e.setSettings (s); e.noteOn();
        std::vector<float> A, D, R;
        for (int i = 0; i < 40000 && e.getStage() == plexis::Envelope::Stage::Attack; ++i) A.push_back (e.process());
        for (int i = 0; i < 40000 && e.getStage() == plexis::Envelope::Stage::Decay; ++i)  D.push_back (e.process());
        const float last = e.process();
        e.noteOff();
        for (int i = 0; i < 60000 && e.getStage() == plexis::Envelope::Stage::Release; ++i) R.push_back (e.process());
        (void) last;

        // largeur de chaque segment : racine du temps (lisible pour 1 ms comme pour 10 s), palier fixe
        auto w = [] (size_t n) { return 0.12f + std::sqrt ((float) n / 2000.0f); };
        const float wa = w (A.size()), wd = w (D.size()), ws = 0.5f, wr = w (R.size()), tot = wa + wd + ws + wr;
        auto xOf = [&] (float t) { return a.getX() + a.getWidth() * t / tot; };
        auto yOf = [&] (float val) { return a.getBottom() - a.getHeight() * juce::jlimit (0.0f, 1.0f, val); };

        juce::Path p;
        p.startNewSubPath (xOf (0), yOf (0));
        auto seg = [&] (const std::vector<float>& vv, float t0, float ww)
        {
            const int n = (int) vv.size(); const int step = std::max (1, n / 80);
            for (int i = 0; i < n; i += step) p.lineTo (xOf (t0 + ww * (float) (i + 1) / (float) n), yOf (vv[(size_t) i]));
            if (n > 0) p.lineTo (xOf (t0 + ww), yOf (vv.back()));
        };
        seg (A, 0, wa); seg (D, wa, wd);
        p.lineTo (xOf (wa + wd + ws), yOf (s.sustain));
        seg (R, wa + wd + ws, wr);
        p.lineTo (xOf (tot), yOf (0));

        juce::Path fill (p); fill.lineTo (xOf (tot), a.getBottom()); fill.lineTo (xOf (0), a.getBottom()); fill.closeSubPath();
        g.setColour (colour.withAlpha (0.14f)); g.fillPath (fill);
        g.setColour (colour); g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (panelEdge.withAlpha (0.7f));
        for (float t : { wa, wa + wd, wa + wd + ws }) g.drawVerticalLine ((int) xOf (t), a.getY(), a.getBottom());
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    const char* ids[7];
    juce::Colour colour;
    size_t shownSig = 0;
};
