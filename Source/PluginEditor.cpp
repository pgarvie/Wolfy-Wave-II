// =============================================================================
//  PLEXIS Labs — Wolfy Wave II
//  PluginEditor.cpp : châssis Workstation multi-pages (espace logique 1800 x 878, coordonnées absolues)
//    Bandeau fixe : logo, onglets PRESETS | EDITOR | OPTIONS, préset, INIT, vu-mètres, voix
//    EDITOR : sous-onglets OSC | FILTERS | MOD | FX   (ARP / SEQ : livraison suivante)
//    Barre basse fixe : molettes + clavier do2-do7
// =============================================================================
#include "PluginEditor.h"
#include "Presets.h"
#include "gui/Controls.h"
#include "gui/OscPanel.h"
#include "gui/ModPanel.h"
#include "gui/FilterGraph.h"
#include "gui/EnvView.h"

using namespace PlexisTheme;

namespace
{
    // Liste des présets (page PRESETS)
    struct PresetListModel : public juce::ListBoxModel
    {
        explicit PresetListModel (WolfyWaveProcessor& p) : proc (p) {}
        int getNumRows() override { return proc.getNumPrograms(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (selected) { g.setColour (accentDim.withAlpha (0.55f)); g.fillRect (0, 0, w, h - 1); g.setColour (accent); g.fillRect (0, 0, 3, h - 1); }
            else if (row % 2 == 1) { g.setColour (juce::Colours::white.withAlpha (0.025f)); g.fillRect (0, 0, w, h - 1); }
            g.setColour (selected ? juce::Colours::white : PlexisTheme::text); g.setFont (font (15.0f, selected));
            g.drawText (juce::String (row + 1).paddedLeft ('0', 2) + "    " + proc.getProgramName (row), 16, 0, w - 24, h, juce::Justification::centredLeft);
        }
        void listBoxItemClicked (int row, const juce::MouseEvent&) override { if (row != proc.getCurrentProgram()) proc.setCurrentProgram (row); }
        WolfyWaveProcessor& proc;
    };
}

struct WolfyWaveEditor::Content : public juce::Component, private juce::Timer
{
    using R = juce::Rectangle<float>;
    using Grp = std::vector<juce::Component*>;

    // zones de la page EDITOR
    static constexpr int kPageY = 106, kPageH = 590;
    static constexpr int kBoxW = 694, kBoxH = 290;
    static int boxX (int o) { return 12 + (o % 2) * 704; }
    static int boxY (int o) { return kPageY + (o / 2) * 300; }
    // déplacement des anciens panneaux (filtre, enveloppes, LFO, effets) vers la page EDITOR

    explicit Content (WolfyWaveProcessor& p)
        : proc (p), presetModel (p), keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setLookAndFeel (&lnf);
        auto& s = proc.apvts;
        namespace C = ParamChoices;
        using K = IconSelector::Kind;

        // ---- BANDEAU --------------------------------------------------------------
        mainTabs.onSelect = [this] (int i) { mainTab = i; setPage(); };
        subTabs.onSelect  = [this] (int i) { subTab = i;  setPage(); };
        addAndMakeVisible (mainTabs); addAndMakeVisible (subTabs);
        initBtn.onClick = [this]
        {
            for (int i = 0; i < proc.getNumPrograms(); ++i) if (proc.getProgramName (i) == "Init") { proc.setCurrentProgram (i); break; }
        };
        initBtn.setTooltip ("Charger le preset Init");
        addAndMakeVisible (initBtn);

        // ---- BANDE OSCILLATEURS (une boîte par oscillateur) -------------------------------------------
        const char* rangeIds[] = { ParamID::osc1Range, ParamID::osc2Range, ParamID::osc3Range, ParamID::osc4Range };
        const char* waveIds[]  = { ParamID::osc1Wave, ParamID::osc2Wave, ParamID::osc3Wave, ParamID::osc4Wave };
        const char* shapeIds[] = { ParamID::osc1Shape, ParamID::osc2Shape, ParamID::osc3Shape, ParamID::osc4Shape };
        const char* levelIds[] = { ParamID::osc1Level, ParamID::osc2Level, ParamID::osc3Level, ParamID::osc4Level };
        const char* onIds[]    = { ParamID::osc1On, ParamID::osc2On, ParamID::osc3On, ParamID::osc4On };
        const char* freqIds[]  = { ParamID::osc1Freq, ParamID::osc2Freq, ParamID::osc3Freq, ParamID::osc4Freq };
        const char* typeIds[]  = { ParamID::src1Type, ParamID::src2Type, ParamID::src3Type, ParamID::src4Type };
        for (int o = 0; o < 4; ++o)
        {
            onSw[o]    = &make<LedToggle> (gOsc, s, onIds[o], "ON");
            typeBox[o] = &make<LcdChoice> (gOsc, s, typeIds[o]);
            rnd[o]     = &make<LedToggle> (gOsc, s, ParamID::oscRnd[o], "RND PHASE");
            level[o]   = &make<Knob> (gOsc, s, levelIds[o], "LEVEL", Knob::Text::Both);
            pan[o]     = &make<Knob> (gOsc, s, ParamID::oscPan[o], "PAN", Knob::Text::Both);
            range[o]   = &make<Knob> (gOsc, s, rangeIds[o], "OCTAVE", Knob::Text::Both, 225.0f, 450.0f);   // 6 crans de 45°
            freq[o]    = &make<Knob> (gOsc, s, freqIds[o], "SEMITONE", Knob::Text::Both);
            fine[o]    = &make<Knob> (gOsc, s, ParamID::oscFine[o], "FINE", Knob::Text::Both);
            wave[o]    = &make<IconSelector> (gOsc, s, waveIds[o], K::Wave);
            shape[o]   = &make<Knob> (gOsc, s, shapeIds[o], "SHAPE");
            wtPos[o]   = &make<Knob> (gOsc, s, ParamID::srcPosition[o], "POSITION");
            warpAmt[o] = &make<Knob> (gOsc, s, ParamID::srcWarpAmt[o], "WARP AMT");
            wtPhase[o] = &make<Knob> (gOsc, s, ParamID::srcPhase[o], "PHASE");
            wtSmooth[o]= &make<Knob> (gOsc, s, ParamID::srcSmooth[o], "SMOOTH");
            editBtn[o] = std::make_unique<ActionButton> ("Edit WT"); gOsc.push_back (editBtn[o].get()); addAndMakeVisible (*editBtn[o]);
            editBtn[o]->onClick = [this, o] { wtEdit = o; setPage(); };
            editBtn[o]->setTooltip ("Ouvrir la vue detaillee de la table (table, import .wav, WARP, caractere)");
            preview[o] = std::make_unique<WavetableView>(); gOsc.push_back (preview[o].get()); addAndMakeVisible (*preview[o]);
            bindView (*preview[o], o);
            // vue détaillée (Edit WT) : contrôles propres à chaque oscillateur
            ovTable[o]   = &make<LcdChoice> (gOvr, s, ParamID::srcTable[o]);
            ovWarpMode[o]= &make<LcdChoice> (gOvr, s, ParamID::srcWarpMode[o]);
            ovChar[o]    = &make<RadioGrid> (gOvr, s, ParamID::srcCharacter[o], juce::StringArray { "SMOOTH", "PPG" },
                                             std::vector<juce::Point<int>> { { 0, 0 }, { 110, 0 } }, 100);
            ovPos[o]     = &make<Knob> (gOvr, s, ParamID::srcPosition[o], "POSITION");
            ovWarpAmt[o] = &make<Knob> (gOvr, s, ParamID::srcWarpAmt[o], "WARP AMT");
            ovPhase[o]   = &make<Knob> (gOvr, s, ParamID::srcPhase[o], "PHASE");
            ovSmooth[o]  = &make<Knob> (gOvr, s, ParamID::srcSmooth[o], "SMOOTH");
        }
        sync2 = &make<LedToggle> (gOsc, s, ParamID::sync2, "SYNC");  ring2 = &make<LedToggle> (gOsc, s, ParamID::ring2, "RING");
        sync3 = &make<LedToggle> (gOsc, s, ParamID::sync3, "SYNC");  ring3 = &make<LedToggle> (gOsc, s, ParamID::ring3, "RING");
        lo4   = &make<LedToggle> (gOsc, s, ParamID::osc4Lo, "LO");   kbd4  = &make<LedToggle> (gOsc, s, ParamID::osc4Kbd, "KBD");
        xmod  = &make<Knob> (gOsc, s, ParamID::xmod, u8 ("OSC 1 \xe2\x86\x92 2"));

        // vue détaillée
        bindView (bigView, -1);
        gOvr.push_back (&bigView); addAndMakeVisible (bigView);
        tPrev.onClick = [this] { stepTable (-1); };
        tNext.onClick = [this] { stepTable (+1); };
        importBtn.onClick = [this] { startImport(); };
        closeBtn.onClick = [this] { wtEdit = -1; setPage(); };
        for (auto* c : std::initializer_list<juce::Component*> { &tPrev, &tNext, &importBtn, &closeBtn }) { gOvr.push_back (c); addAndMakeVisible (*c); }
        importBtn.setTooltip ("Importer un fichier .wav comme table USER de la source (voir README)");

        // ---- VOICE (colonne de droite) ----------------------------------------------------
        voiceMode = &make<RadioGrid> (gOsc, s, ParamID::voiceMode, C::voiceMode, std::vector<juce::Point<int>> { { 0, 0 }, { 0, 21 } }, 90);
        legato    = &make<LedToggle> (gOsc, s, ParamID::legato, "LEGATO");
        polyphony = &make<LcdChoice> (gOsc, s, ParamID::polyphony, true);
        unison    = &make<LcdChoice> (gOsc, s, ParamID::unison, true);
        volume    = &make<Knob> (gOsc, s, ParamID::volume, "MASTER");
        glide     = &make<Knob> (gOsc, s, ParamID::glide, "GLIDE");
        tune      = &make<Knob> (gOsc, s, ParamID::tune, "TUNE");
        detune    = &make<Knob> (gOsc, s, ParamID::uniDetune, "DETUNE");
        spread    = &make<Knob> (gOsc, s, ParamID::spread, "SPREAD");
        drift     = &make<Knob> (gOsc, s, ParamID::drift, "DRIFT");
        velAmp    = &make<Knob> (gOsc, s, ParamID::velAmp, u8 ("VEL\xe2\x86\x92" "AMP"));
        modMix    = &make<Knob> (gOsc, s, ParamID::modMix, "MOD MIX");
        noiseKnob = &make<Knob> (gOsc, s, ParamID::noiseLevel, "NOISE");
        noiseOn   = &make<RockerSwitch> (gOsc, s, ParamID::noiseOn, "ON");
        noiseColor = &make<NoiseColorStrip> (gOpt, s, ParamID::noiseColor);
        transpose = &make<LcdChoice> (gOsc, s, ParamID::transpose);
        bend      = &make<LcdChoice> (gOsc, s, ParamID::bendRange);
        autoDamp  = &make<LedToggle> (gOsc, s, ParamID::autoDamp, "AUTO DAMP");
        oscMod    = &make<LedToggle> (gOsc, s, ParamID::oscMod, "OSC MOD");
        osc4Ctrl  = &make<LedToggle> (gOsc, s, ParamID::osc4Ctrl, "OSC 4 CTRL");

        // ---- FILTERS : 4 rangées (un filtre par oscillateur) + FEEDBACK / FILTER MOD ------------------------
        for (int f = 0; f < plexis::kNumFilters; ++f)
        {
            fOn[f]    = &make<LedToggle> (gFilt, s, fltId (FltParam::On, f), "ON");
            fType[f]  = &make<LcdChoice> (gFilt, s, fltId (FltParam::Type, f));
            fCut[f]   = &make<Knob> (gFilt, s, fltId (FltParam::Cutoff, f), "CUTOFF");
            fRes[f]   = &make<Knob> (gFilt, s, fltId (FltParam::Res, f), "RESO");
            fDrive[f] = &make<Knob> (gFilt, s, fltId (FltParam::Drive, f), "DRIVE");
            fKey[f]   = &make<Knob> (gFilt, s, fltId (FltParam::KeyTrack, f), "KEY TRK");
            fCont[f]  = &make<Knob> (gFilt, s, fltId (FltParam::Contour, f), "ENV AMT");
            fEnv[f]   = &make<LcdChoice> (gFilt, s, fltId (FltParam::EnvSrc, f));
            fLevel[f] = &make<Knob> (gFilt, s, fltId (FltParam::Level, f), "LEVEL");
            for (int o = 0; o < plexis::kNumOscillators; ++o)
                fIn[f][o] = &make<LedToggle> (gFilt, s, fltId ((FltParam) ((int) FltParam::InOsc1 + o), f), ("OSC " + juce::String (o + 1)).toRawUTF8());
            fIn[f][4] = &make<LedToggle> (gFilt, s, fltId (FltParam::InNoise, f), "NOISE");
            if (f > 0) fPrev[f] = &make<LedToggle> (gFilt, s, fltId (FltParam::FromPrev, f), ("FROM F" + juce::String (f)).toRawUTF8());
        }
        fbKnob    = &make<Knob> (gFilt, s, ParamID::fbLevel, "FEEDBACK");
        filterMod = &make<LedToggle> (gFilt, s, ParamID::filterMod, "FILTER MOD");
        filterGraph.getState = [this] { return graphState(); };
        gFilt.push_back (&filterGraph); addAndMakeVisible (filterGraph);

        // ---- ENVELOPES : AMP + ENV 1..4, côte à côte, avec courbes A / D / R --------------------------
        const char* envIds[5][5] = { { ParamID::ldA, ParamID::ldD, ParamID::ldS, ParamID::ldR, ParamID::ldVel },
                                     { ParamID::fltA, ParamID::fltD, ParamID::fltS, ParamID::fltR, ParamID::fltVel },
                                     { ParamID::e3A, ParamID::e3D, ParamID::e3S, ParamID::e3R, ParamID::e3Vel },
                                     { envXId (0, 0), envXId (0, 1), envXId (0, 2), envXId (0, 3), envXId (0, 4) },
                                     { envXId (1, 0), envXId (1, 1), envXId (1, 2), envXId (1, 3), envXId (1, 4) } };
        const char* names[] = { "ATK", "DEC", "SUS", "REL", "VEL" }, *cnames[] = { "A CURVE", "D CURVE", "R CURVE" };
        const juce::Colour envCol[5] = { juce::Colour (0xff7fd1ff), juce::Colour (0xff4aa3ff), juce::Colour (0xffffb347), juce::Colour (0xff6bd68a), juce::Colour (0xffe070d8) };
        for (int e = 0; e < 5; ++e)
        {
            envView[e] = std::make_unique<EnvView> (s, envIds[e][0], envIds[e][1], envIds[e][2], envIds[e][3],
                                                    envCurveId (e, 0), envCurveId (e, 1), envCurveId (e, 2), envCol[e]);
            addAndMakeVisible (*envView[e]); gEnv.push_back (envView[e].get());
            for (int i = 0; i < 5; ++i) envKnob[e][i] = &make<Knob> (gEnv, s, envIds[e][i], names[i]);
            for (int i = 0; i < 3; ++i) envCurve[e][i] = &make<Knob> (gEnv, s, envCurveId (e, i), cnames[i]);
        }

        // ---- LFO 1 et LFO 2, côte à côte -------------------------------------------------------------
        const char* lwIds[] = { ParamID::lfoWave, ParamID::lfo2Wave }, *lsIds[] = { ParamID::lfoSync, ParamID::lfo2Sync },
                   *lrIds[] = { ParamID::lfoRate, ParamID::lfo2Rate }, *ldIds[] = { ParamID::lfoDelay, ParamID::lfo2Delay };
        for (int l = 0; l < 2; ++l)
        {
            lfoWave[l]  = &make<IconSelector> (gLfo, s, lwIds[l], K::LfoWave);
            lfoSync[l]  = &make<LcdChoice> (gLfo, s, lsIds[l]);
            lfoRate[l]  = &make<Knob> (gLfo, s, lrIds[l], "RATE");
            lfoDelay[l] = &make<Knob> (gLfo, s, ldIds[l], "DELAY");
        }

        // ---- MACROS 1..8 -------------------------------------------------------------------------------
        for (int m = 0; m < plexis::kNumMacros; ++m) macroKnob[m] = &make<Knob> (gLfo, s, macroId (m), ("MACRO " + juce::String (m + 1)).toRawUTF8());

        // ---- matrice de modulation : 16 emplacements à plat (source -> destination, quantité) ---------------
        auto typesFn = [this] (plexis::SourceType* t) { for (int o = 0; o < 4; ++o) t[o] = (plexis::SourceType) srcType (o); };
        for (int k = 0; k < plexis::kNumModSlots; ++k)
        {
            mSrc[k]  = &make<LcdChoice> (gLfo, s, modSrcId (k));
            mDest[k] = std::make_unique<ModDestButton> (s, modDestId (k), typesFn); addAndMakeVisible (*mDest[k]); gLfo.push_back (mDest[k].get());
            mAmt[k]  = std::make_unique<AmountBar> (s, modAmountId (k));            addAndMakeVisible (*mAmt[k]);  gLfo.push_back (mAmt[k].get());
        }

        // ---- EFFECTS -----------------------------------------------------------
        distAmt   = &make<Knob> (gFx, s, ParamID::distAmt, "DIST");
        distTone  = &make<Knob> (gFx, s, ParamID::distTone, "TONE");
        distLevel = &make<Knob> (gFx, s, ParamID::distLevel, "LEVEL");
        distOn    = &make<RockerSwitch> (gFx, s, ParamID::distOn, "ON");
        chorus1   = &make<ChorusPad> (gFx, s, ParamID::chorus1, "I");
        chorus2   = &make<ChorusPad> (gFx, s, ParamID::chorus2, "II");
        chRate    = &make<Knob> (gFx, s, ParamID::chorusRate, "RATE");
        chMix     = &make<Knob> (gFx, s, ParamID::chorusMix, "MIX");

        // ---- OPTIONS ----------------------------------------------------------
        limiter = &make<LedToggle> (gOpt, s, ParamID::limiter, "LIMITER");
        a440    = &make<LedToggle> (gOpt, s, ParamID::a440, "A-440");
        addAndMakeVisible (meterL); addAndMakeVisible (meterR);

        // ---- page PRESETS -----------------------------------------------------------
        presetList.setModel (&presetModel);
        presetList.setRowHeight (32);
        presetList.setColour (juce::ListBox::backgroundColourId, lcdBg);
        presetList.setColour (juce::ListBox::outlineColourId, panelEdge);
        presetList.setOutlineThickness (1);
        addAndMakeVisible (presetList);

        // ---- panneau de jeu ----------------------------------------------------
        glideOn   = &make<RockerSwitch> (s, ParamID::glideOn);
        releaseOn = &make<RockerSwitch> (s, ParamID::releaseOn);
        pitchWheel = &makeW<Wheel> (true, [this] (float v) { proc.setUiPitchBend ((v - 0.5f) * 2.0f); }, 0.5f);
        modWheel   = &makeW<Wheel> (false, [this] (float v) { proc.setUiModWheel (v); }, 0.0f);
        pitchWheel->setTooltip ("Pitch (rappel au centre) - amplitude : BEND");
        modWheel->setTooltip ("Mod : profondeur du bus de modulation (OSC MOD / FILTER MOD)");

        // ---- présets -----------------------------------------------------------
        presetBox.getProperties().set ("bigFont", true);
        addAndMakeVisible (presetBox);
        refreshPresetBox();
        presetBox.onChange = [this]
        {
            const int idx = presetBox.getSelectedItemIndex();
            if (idx >= 0 && idx != proc.getCurrentProgram()) { proc.setCurrentProgram (idx); lastProgram = idx; }
        };
        prevBtn.onClick = [this] { const int n = proc.getNumPrograms(); presetBox.setSelectedItemIndex ((proc.getCurrentProgram() + n - 1) % n); };
        nextBtn.onClick = [this] { const int n = proc.getNumPrograms(); presetBox.setSelectedItemIndex ((proc.getCurrentProgram() + 1) % n); };
        addAndMakeVisible (prevBtn); addAndMakeVisible (nextBtn);

        // ---- clavier : do2 (36) à do7 (96) -------------------------------------------
        keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffece8e0));
        keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff1e1f22));
        keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff6d6a64));
        keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, accent.withAlpha (0.75f));
        keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, accent.withAlpha (0.25f));
        keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::black.withAlpha (0.5f));
        keyboard.setColour (juce::MidiKeyboardComponent::textLabelColourId, juce::Colour (0xff6d6a64));
        keyboard.setAvailableRange (36, 96);
        keyboard.setLowestVisibleKey (36);
        keyboard.setOctaveForMiddleC (4);
        keyboard.setScrollButtonsVisible (false);
        keyboard.setBlackNoteLengthProportion (0.62f);
        keyboard.setBlackNoteWidthProportion (0.66f);
        keyboard.setKeyWidth (1533.0f / 36.0f);
        keyboard.setWantsKeyboardFocus (false);
        addAndMakeVisible (keyboard);

        mainTab = juce::jlimit (0, 2, (int) proc.apvts.state.getProperty ("uiMainTab", 1));
        subTab  = juce::jlimit (0, 3, (int) proc.apvts.state.getProperty ("uiSubTab", 0));
        wtEdit = juce::jlimit (-1, 3, (int) proc.apvts.state.getProperty ("uiWtEdit", -1));   // (outil de rendu) vue détaillée ouverte
        layout();
        setPage();
        // (outil de rendu) séquence de changements de page, par le même chemin que les clics : "m1,s2,s0,..."
        for (auto tok : juce::StringArray::fromTokens (proc.apvts.state.getProperty ("uiSeq", "").toString(), ",", ""))
        {
            const int v = tok.substring (1).getIntValue();
            if (tok.startsWithChar ('m')) mainTabs.onSelect (v); else if (tok.startsWithChar ('s')) subTabs.onSelect (v);
        }
        for (auto& pv : preview) pv->refresh();
        bigView.refresh();
        updateEnabled();
        startTimerHz (24);
    }

    ~Content() override { presetList.setModel (nullptr); setLookAndFeel (nullptr); }

    // création d'un contrôle ajouté à un groupe de page
    template <typename T, typename... Args>
    T& make (Grp& grp, Args&&... args)
    {
        auto c = std::make_unique<T> (std::forward<Args> (args)...);
        T& ref = *c; addAndMakeVisible (ref); grp.push_back (&ref); owned.push_back (std::move (c)); return ref;
    }
    template <typename T, typename... Args>
    T& make (Args&&... args)           // contrôle de la barre basse (toujours visible)
    {
        auto c = std::make_unique<T> (std::forward<Args> (args)...);
        T& ref = *c; addAndMakeVisible (ref); owned.push_back (std::move (c)); return ref;
    }
    template <typename T, typename... Args>
    T& makeW (Args&&... args) { return make<T> (std::forward<Args> (args)...); }

    void refreshPresetBox()
    {
        presetBox.clear (juce::dontSendNotification);
        for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem (proc.getProgramName (i), i + 1);
        presetBox.setSelectedItemIndex (proc.getCurrentProgram(), juce::dontSendNotification);
        presetList.selectRow (proc.getCurrentProgram(), false, false);
        presetList.repaint();
        lastProgram = proc.getCurrentProgram();
    }

    int srcType (int o) const
    {
        const char* ids[] = { ParamID::src1Type, ParamID::src2Type, ParamID::src3Type, ParamID::src4Type };
        return (int) std::lround (proc.apvts.getRawParameterValue (ids[o])->load());
    }
    int tableIndexOf (int o) const { return (int) std::lround (proc.apvts.getRawParameterValue (ParamID::srcTable[o])->load()); }

    // Vue wavetable liée à l'oscillateur o (o = -1 : l'oscillateur édité dans la vue détaillée)
    void bindView (WavetableView& v, int o)
    {
        v.getState = [this, o]
        {
            const int k = o >= 0 ? o : juce::jmax (0, wtEdit);
            WavetableView::State st;
            st.table = proc.getDisplayTable (k);
            st.position = proc.apvts.getRawParameterValue (ParamID::srcPosition[k])->load();
            st.ppg = proc.apvts.getRawParameterValue (ParamID::srcCharacter[k])->load() > 0.5f;
            return st;
        };
        v.onPosition = [this, o] (float val, int phase)
        {
            const int k = o >= 0 ? o : juce::jmax (0, wtEdit);
            auto* prm = proc.apvts.getParameter (ParamID::srcPosition[k]);
            if (phase == 0) { prm->beginChangeGesture(); prm->setValueNotifyingHost (val); }
            else if (phase == 1) prm->setValueNotifyingHost (val);
            else prm->endChangeGesture();
        };
    }

    void stepTable (int d)
    {
        if (wtEdit < 0) return;
        auto* prm = proc.apvts.getParameter (ParamID::srcTable[wtEdit]);
        const int n = (int) plexis::kNumFactoryTables + 1;      // 30 tables + USER
        const int idx = (tableIndexOf (wtEdit) + d + n) % n;
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) idx)); prm->endChangeGesture();
    }

    void startImport()
    {
        if (wtEdit < 0) return;
        chooser = std::make_unique<juce::FileChooser> ("Importer une table (.wav)", juce::File(), "*.wav;*.WAV");
        const int src = wtEdit;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, src] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            juce::String msg;
            const bool ok = proc.importWavetable (src, f, msg);
            bigView.setStatus (ok ? msg : "ERREUR : " + msg, ! ok);
        });
    }

    // ------------------------------------------------------------------------------
    //  Pages : visibilité des groupes
    // ------------------------------------------------------------------------------
    static void hideAll (const Grp& g) { for (auto* c : g) c->setVisible (false); }

    void setPage()
    {
        proc.apvts.state.setProperty ("uiMainTab", mainTab, nullptr);
        proc.apvts.state.setProperty ("uiSubTab", subTab, nullptr);
        mainTabs.setSelected (mainTab); subTabs.setSelected (subTab);
        updateSourceUi();      // règle les visibilités internes de la page OSC et de la vue détaillée
        updateTabs();          // idem pour FILTER / ENV / LFO / FX
        const bool ed = mainTab == 1;
        subTabs.setVisible (ed);
        presetList.setVisible (mainTab == 0);
        for (auto* c : gOpt) c->setVisible (mainTab == 2);
        if (! (ed && subTab == 0)) hideAll (gOsc);
        if (! (ed && subTab == 0 && wtEdit >= 0)) hideAll (gOvr);
        for (auto* c : gFilt) c->setVisible (ed && subTab == 1);
        for (auto* c : gFx) c->setVisible (ed && subTab == 3);
        for (auto* c : gEnv) c->setVisible (ed && subTab == 2);
        for (auto* c : gLfo) c->setVisible (ed && subTab == 2);
        repaint();
    }

    // Visibilité des contrôles de la page OSC selon le type de chaque source ; vue détaillée
    void updateSourceUi()
    {
        if (wtEdit >= 0 && srcType (wtEdit) != 1) wtEdit = -1;
        const bool overlay = wtEdit >= 0;
        for (int o = 0; o < 4; ++o)
        {
            const bool wt = srcType (o) == 1;
            const bool base = ! overlay;
            for (auto* c : std::initializer_list<juce::Component*> { onSw[o], typeBox[o], rnd[o], level[o], pan[o], range[o], freq[o], fine[o] }) c->setVisible (base);
            wave[o]->setVisible (base && ! wt); shape[o]->setVisible (base && ! wt);
            wtPos[o]->setVisible (base && wt); warpAmt[o]->setVisible (base && wt); wtPhase[o]->setVisible (base && wt); wtSmooth[o]->setVisible (base && wt);
            editBtn[o]->setVisible (base && wt); preview[o]->setVisible (base && wt);
            const bool ov = overlay && o == wtEdit;
            for (auto* c : std::initializer_list<juce::Component*> { ovTable[o], ovWarpMode[o], ovChar[o], ovPos[o], ovWarpAmt[o], ovPhase[o], ovSmooth[o] }) c->setVisible (ov);
            lastType[o] = srcType (o);
        }
        for (auto* c : std::initializer_list<juce::Component*> { &bigView, &tPrev, &tNext, &importBtn, &closeBtn }) c->setVisible (overlay);
        const bool base = ! overlay;
        sync2->setVisible (base); ring2->setVisible (base); sync3->setVisible (base); ring3->setVisible (base);
        lo4->setVisible (base); kbd4->setVisible (base);
        xmod->setVisible (base);
        for (auto* c : std::initializer_list<juce::Component*> { voiceMode, legato, polyphony, unison, volume, glide, tune, detune, spread, drift, velAmp, modMix,
                                                                 noiseKnob, noiseOn, transpose, bend, autoDamp, oscMod, osc4Ctrl }) c->setVisible (base);
    }

    // LEGATO n'a de sens qu'en MONO
    void updateEnabled()
    {
        const bool mono = (int) std::lround (proc.apvts.getRawParameterValue (ParamID::voiceMode)->load()) == 0;
        if (mono != lastMono) { lastMono = mono; legato->setActive (mono); }
    }

    // ------------------------------------------------------------------------------
    void layout()
    {
        // ---- bandeau -------------------------------------------------------------------------
        mainTabs.setBounds (420, 17, 380, 30);
        subTabs.setBounds (12, 72, 560, 26);
        prevBtn.setBounds (872, 17, 30, 30);
        presetBox.setBounds (908, 17, 240, 30);
        nextBtn.setBounds (1155, 17, 31, 30);
        initBtn.setBounds (1196, 17, 62, 30);
        meterL.setBounds (1490, 10, 14, 44);  meterR.setBounds (1510, 10, 14, 44);

        // ---- boîtes d'oscillateurs ----------------------------------------------------------
        for (int o = 0; o < 4; ++o)
        {
            const int bx = boxX (o), by = boxY (o);
            onSw[o]->setBounds (bx + 14, by + 38, 52, 18);
            typeBox[o]->setBounds (bx + 72, by + 35, 116, 22);
            editBtn[o]->setBounds (bx + 420, by + 35, 90, 22);
            rnd[o]->setBounds (bx + kBoxW - 136, by + 38, 124, 18);
            preview[o]->setBounds (bx + 12, by + 68, 252, 210);
            const float cx0 = (float) bx + 276.0f + 40.0f;
            const float cy1 = (float) by + 106.0f, cy2 = (float) by + 196.0f;
            level[o]->place (cx0, cy1, 44, 80);          pan[o]->place (cx0 + 81, cy1, 44, 80);   range[o]->place (cx0 + 162, cy1, 44, 80);
            freq[o]->place (cx0 + 243, cy1, 44, 80);     fine[o]->place (cx0 + 324, cy1, 44, 80);
            wave[o]->setBounds (bx + 276 + 8, by + 178, 66, 44);
            shape[o]->place (cx0 + 81, cy2, 44, 80);
            wtPos[o]->place (cx0, cy2, 44, 80);         warpAmt[o]->place (cx0 + 81, cy2, 44, 80);
            wtPhase[o]->place (cx0 + 162, cy2, 44, 80);  wtSmooth[o]->place (cx0 + 243, cy2, 44, 80);
        }
        {   // SYNC / RING / LO / KBD : rangée du bas des boîtes ; X-MOD : OSC 1
            const int y = boxY (1) + 262, x = boxX (1) + 290;
            sync2->setBounds (x, y, 84, 15); ring2->setBounds (x + 100, y, 84, 15);
            sync3->setBounds (boxX (2) + 290, boxY (2) + 262, 84, 15); ring3->setBounds (boxX (2) + 390, boxY (2) + 262, 84, 15);
            lo4->setBounds (boxX (3) + 290, boxY (3) + 262, 84, 15); kbd4->setBounds (boxX (3) + 390, boxY (3) + 262, 84, 15);
            xmod->place ((float) boxX (0) + 276.0f + 40.0f + 324.0f, (float) boxY (0) + 196.0f, 44, 80);
        }

        // ---- vue détaillée (Edit WT) ----------------------------------------------------------
        bigView.setBounds (28, 146, 1100, 536);
        tPrev.setBounds (1150, 148, 30, 24);   tNext.setBounds (1486, 148, 30, 24);
        importBtn.setBounds (1150, 186, 150, 26);
        closeBtn.setBounds (1664, 112, 112, 26);
        closeBtn.setButtonText ("FERMER");
        for (int o = 0; o < 4; ++o)
        {
            ovTable[o]->setBounds (1188, 148, 290, 24);
            ovWarpMode[o]->setBounds (1150, 262, 230, 24);
            ovChar[o]->setBounds (1150, 340, 230, 24);
            ovPos[o]->place (1210, 470, 62, 90);   ovWarpAmt[o]->place (1330, 470, 62, 90);
            ovPhase[o]->place (1450, 470, 62, 90); ovSmooth[o]->place (1570, 470, 62, 90);
        }

        // ---- VOICE (colonne de droite) ------------------------------------------------------------
        voiceMode->setBounds (1442, 152, 100, 40);
        legato->setBounds (1442, 198, 110, 14);
        polyphony->setBounds (1596, 148, 70, 24);  unison->setBounds (1692, 148, 70, 24);
        const float vx[] = { 1486, 1605, 1724 };
        volume->place (vx[0], 262, 46);   glide->place (vx[1], 262, 46);    tune->place (vx[2], 262, 46);
        detune->place (vx[0], 358, 46);   spread->place (vx[1], 358, 46);   drift->place (vx[2], 358, 46);
        velAmp->place (vx[0], 454, 46);   modMix->place (vx[1], 454, 46);   noiseKnob->place (vx[2], 454, 46);
        noiseOn->setBounds (1442, 544, RockerSwitch::kW, RockerSwitch::kH + 18);
        noiseColor->setBounds (40, 300, NoiseColorStrip::kBarW, 38);
        transpose->setBounds (1442, 608, 74, 23);  bend->setBounds (1534, 608, 74, 23);
        autoDamp->setBounds (1632, 612, 130, 15);
        oscMod->setBounds (1442, 670, 110, 15);  osc4Ctrl->setBounds (1580, 670, 130, 15);

        // ---- FILTERS (coordonnées absolues de la page) -------------------------------------------------
        filterGraph.setBounds (24, 134, 1520, 186);
        fbKnob->place (1630, 214, 46, 110);  filterMod->setBounds (1572, 270, 150, 15);
        for (int f = 0; f < plexis::kNumFilters; ++f)
        {
            const int y = 332 + f * 90;
            fOn[f]->setBounds (26, y + 38, 56, 18);   fType[f]->setBounds (92, y + 34, 160, 24);
            const float cy = (float) y + 54.0f;
            fCut[f]->place (310, cy, 34, 64);  fRes[f]->place (378, cy, 34, 64);  fDrive[f]->place (446, cy, 34, 64);
            fKey[f]->place (514, cy, 34, 64);  fCont[f]->place (582, cy, 34, 64);
            fEnv[f]->setBounds (630, y + 34, 80, 24);
            fLevel[f]->place (758, cy, 34, 64);
            for (int o = 0; o < 5; ++o) fIn[f][o]->setBounds (830 + o * 84, y + 38, 78, 16);
            if (fPrev[f]) fPrev[f]->setBounds (1262, y + 38, 108, 16);
        }

        // ---- MOD : ENVELOPES (5 boîtes), LFO, MACROS, MATRICE ----------------------------------------------
        for (int e = 0; e < 5; ++e)
        {
            const int x = 12 + e * 357;
            envView[e]->setBounds (x + 10, 136, 328, 100);
            for (int i = 0; i < 5; ++i) envKnob[e][i]->place ((float) x + 40.0f + 67.0f * (float) i, 272, 36, 60);
            for (int i = 0; i < 3; ++i) envCurve[e][i]->place ((float) x + 74.0f + 100.0f * (float) i, 332, 30, 70);
        }
        for (int l = 0; l < 2; ++l)
        {
            const int x = 12 + l * 429;
            lfoWave[l]->setBounds (x + 16, 452, 69, 41);
            lfoSync[l]->setBounds (x + 16, 500, 74, 23);
            lfoRate[l]->place ((float) x + 170.0f, 488, 40, 70);  lfoDelay[l]->place ((float) x + 270.0f, 488, 40, 70);
        }
        for (int m = 0; m < plexis::kNumMacros; ++m) macroKnob[m]->place (936.0f + 108.0f * (float) m, 488, 40, 70);
        for (int k = 0; k < plexis::kNumModSlots; ++k)
        {
            const int col = k / 4, row = k % 4, x = 24 + col * 440, y = 588 + row * 25;
            mSrc[k]->setBounds (x, y, 100, 22);  mDest[k]->setBounds (x + 106, y, 192, 22);  mAmt[k]->setBounds (x + 304, y, 124, 22);
        }

        // ---- EFFECTS : une boîte par effet ------------------------------------------------------------
        distAmt->place (72, 206, 50, 80);  distTone->place (162, 206, 50, 80);  distLevel->place (252, 206, 50, 80);
        distOn->setBounds (330, 176, RockerSwitch::kW, RockerSwitch::kH + 18);
        chorus1->setBounds (432, 160, 70, 40);  chorus2->setBounds (512, 160, 70, 40);
        chRate->place (656, 206, 50, 80);  chMix->place (746, 206, 50, 80);


        // ---- OPTIONS ---------------------------------------------------------------------------------
        limiter->setBounds (40, 156, 110, 15);  a440->setBounds (40, 190, 110, 15);

        // ---- page PRESETS ------------------------------------------------------------------------------
        presetList.setBounds (12, kPageY, 720, kPageH);

        // ---- panneau de jeu et clavier ---------------------------------------------------------------------
        glideOn->setBounds (35, 730, RockerSwitch::kW, RockerSwitch::kH);
        releaseOn->setBounds (35, 790, RockerSwitch::kW, RockerSwitch::kH);
        pitchWheel->setBounds (112, 714, 28, 112);
        modWheel->setBounds (182, 714, 28, 112);
        keyboard.setBounds (247, 706, 1533, 152);
    }

    // Onglets : visibilité des jeux de contrôles
    void updateTabs()
    {
        repaint();
    }

    plexis::FilterNet graphState() const
    {
        auto v = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
        plexis::FilterNet n;
        for (int f = 0; f < plexis::kNumFilters; ++f)
        {
            n.on[f] = v (fltId (FltParam::On, f)) > 0.5f;
            n.type[f] = (plexis::FilterType) juce::jlimit (0, 3, (int) std::lround (v (fltId (FltParam::Type, f))));
            n.cut[f] = v (fltId (FltParam::Cutoff, f)); n.res[f] = v (fltId (FltParam::Res, f)); n.level[f] = v (fltId (FltParam::Level, f));
            n.fromPrev[f] = f > 0 && v (fltId (FltParam::FromPrev, f)) > 0.5f;
            n.hasIn[f] = v (fltId (FltParam::InNoise, f)) > 0.5f;
            for (int o = 0; o < plexis::kNumOscillators; ++o) if (v (fltId ((FltParam) ((int) FltParam::InOsc1 + o), f)) > 0.5f) n.hasIn[f] = true;
        }
        return n;
    }
    size_t graphSignature() const
    {
        const auto n = graphState();
        size_t h = 1469598103u;
        for (int f = 0; f < plexis::kNumFilters; ++f)
            for (double x : { (double) n.on[f], (double) n.type[f], n.cut[f], n.res[f], n.level[f], (double) n.fromPrev[f], (double) n.hasIn[f] })
                h = h * 1099511628211ull + (size_t) std::llround (x * 100.0);
        return h;
    }

    // Lignes de résumé des emplacements de la matrice qui visent un ensemble de destinations
    juce::StringArray modLines (int destLo, int destHi) const
    {
        juce::StringArray out;
        plexis::SourceType t[4]; for (int o = 0; o < 4; ++o) t[o] = (plexis::SourceType) srcType (o);
        for (int k = 0; k < plexis::kNumModSlots; ++k)
        {
            const int d = juce::roundToInt (proc.apvts.getRawParameterValue (modDestId (k))->load());
            const float a = proc.apvts.getRawParameterValue (modAmountId (k))->load();
            if (d < destLo || d > destHi || std::abs (a) < 0.005f || ! plexis::modDestValid (d, t)) continue;
            const int src = juce::jlimit (0, plexis::kNumModSources - 1, juce::roundToInt (proc.apvts.getRawParameterValue (modSrcId (k))->load()));
            char nm[48]; plexis::modDestName (d, t, nm, 48);
            const int pct = juce::roundToInt (a * 100.0f);
            out.add (juce::String (plexis::modSourceName (src)) + "  " + (pct > 0 ? "+" : "") + juce::String (pct) + " %  " + juce::String (nm));
        }
        return out;
    }
    size_t modSignature() const
    {
        size_t h = 1469598103u;
        for (int k = 0; k < plexis::kNumModSlots; ++k)
        {
            h = h * 1099511628211ull + (size_t) std::lround (proc.apvts.getRawParameterValue (modSrcId (k))->load());
            h = h * 1099511628211ull + (size_t) std::lround (proc.apvts.getRawParameterValue (modDestId (k))->load());
            h = h * 1099511628211ull + (size_t) std::lround (proc.apvts.getRawParameterValue (modAmountId (k))->load() * 1000.0f + 1000.0f);
        }
        return h;
    }

    void resized() override {}

    // ------------------------------------------------------------------------------
    void timerCallback() override
    {
        const int v = juce::jlimit (0, 12, proc.getActiveVoiceCount());
        if (v != lastVoiceCount) { lastVoiceCount = v; repaint (1540, 8, 260, 50); }

        const float pk = proc.consumeMixerPeak();
        const bool wasOn = overloadHold > 0;
        if (pk > 1.5f) overloadHold = 5; else if (overloadHold > 0) --overloadHold;
        if ((overloadHold > 0) != wasOn) repaint (1430, 696 - 60, 200, 30);

        float l = 0.0f, r = 0.0f;
        proc.consumeOutputPeaks (l, r);
        auto toLevel = [] (float pkv) { return pkv < 1.0e-4f ? 0.0f : juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (pkv) + 48.0f) / 48.0f); };
        shownL = juce::jmax (toLevel (l), shownL * 0.82f);
        shownR = juce::jmax (toLevel (r), shownR * 0.82f);
        meterL.setLevel (shownL); meterR.setLevel (shownR);

        if (proc.getCurrentProgram() != lastProgram) refreshPresetBox();
        pitchWheel->setValueFromHost (0.5f + 0.5f * proc.getShownPitchBend());
        modWheel->setValueFromHost (proc.getShownModWheel());
        updateEnabled();
        for (int o = 0; o < 4; ++o) if (srcType (o) != lastType[o]) { setPage(); break; }
        for (auto& pv : preview) pv->refresh();
        bigView.refresh(); bigView.tickStatus();
        if (wtEdit >= 0) { const int ti = tableIndexOf (wtEdit); if (ti != lastTableIdx) { lastTableIdx = ti; repaint(); } }
        for (int o = 0; o < 4; ++o) if (wave[o]->getIndex() != lastWave[o]) { lastWave[o] = wave[o]->getIndex(); repaint(); }
        { const size_t g = graphSignature(); if (g != lastGraphSig) { lastGraphSig = g; filterGraph.repaint(); } }
        { const size_t h = modSignature(); if (h != lastModSig) { lastModSig = h; repaint(); } }
        for (auto& ev : envView) if (ev) { const size_t h = ev->signature(); (void) h; ev->repaint(); }
    }

    // ------------------------------------------------------------------------------
    //  Dessin
    // ------------------------------------------------------------------------------
    static void text (juce::Graphics& g, const juce::String& t, float x, float y, float w, float h, float size,
                      juce::Colour c, juce::Justification j, bool bold = true, float tracking = 0.0f)
    {
        g.setColour (c); g.setFont (font (size, bold, tracking));
        g.drawText (t, juce::Rectangle<float> (x, y, w, h), j, false);
    }
    // texte centré en (cx, cy) – coordonnées de la maquette
    static void ctext (juce::Graphics& g, const juce::String& t, float cx, float cy, float w, float size, juce::Colour c, bool bold = true, float tracking = 0.0f)
    {
        text (g, t, cx - w * 0.5f, cy - 9.0f, w, 18.0f, size, c, juce::Justification::centred, bold, tracking);
    }

    void drawPanel (juce::Graphics& g, R r, const juce::String& title)
    {
        g.setColour (panelShadow.withAlpha (0.45f)); g.fillRoundedRectangle (r.translated (0, 3), 6.0f);
        g.setColour (panel); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (panelEdge); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        if (title.isEmpty()) return;
        auto bar = r.withHeight (28.0f).reduced (1.0f);
        g.setColour (headerStrip); g.fillRoundedRectangle (bar, 5.0f); g.fillRect (bar.withTop (bar.getBottom() - 6.0f));
        text (g, title, r.getX() + 12, r.getY(), r.getWidth() - 20, 28, 14.5f, accentText, juce::Justification::centredLeft, true, 0.06f);
    }

    void drawWood (juce::Graphics& g, R r)
    {
        g.setGradientFill (juce::ColourGradient (woodLight, r.getX(), 0, woodMid, r.getRight(), 0, false));
        g.fillRect (r);
        juce::Random rnd2 (7);
        for (float y = r.getY(); y < r.getBottom(); y += 4.0f)
        {
            g.setColour (woodDark.withAlpha (0.10f + 0.20f * rnd2.nextFloat()));
            g.fillRect (r.getX(), y, r.getWidth(), 1.0f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawRect (r, 1.0f);
    }

    // Aperçu d'une forme d'onde VA dans la boîte de l'oscillateur
    void drawWaveBox (juce::Graphics& g, R box, int waveIdx)
    {
        g.setColour (lcdBg); g.fillRoundedRectangle (box, 5.0f);
        g.setColour (panelEdge); g.drawRoundedRectangle (box.reduced (0.5f), 5.0f, 1.0f);
        g.setColour (juce::Colour (0xff1b2d4d));
        for (int i = 1; i < 4; ++i) g.fillRect (box.getX() + 8, box.getY() + box.getHeight() * (float) i / 4.0f, box.getWidth() - 16, 1.0f);
        auto path = makeSvgPath (waveSvg (waveIdx), box.reduced (36.0f, 50.0f));
        g.setColour (accent.withAlpha (0.25f)); g.strokePath (path, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accentText); g.strokePath (path, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void paint (juce::Graphics& g) override
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, H, false));
        g.fillAll();

        // ---- bandeau (absolu) ----------------------------------------------------------
        g.setColour (topBar); g.fillRect (0.0f, 0.0f, W, 62.0f);
        g.setColour (accent); g.fillRect (0.0f, 61.0f, W, 2.0f);
        text (g, "PLEXIS LABS", 24, 10, 200, 14, 11.5f, accent, juce::Justification::centredLeft, true, 0.12f);
        text (g, "WOLFY WAVE II", 23, 20, 390, 40, 36.0f, juce::Colour (0xfff2f5ff), juce::Justification::centredLeft, true, 0.04f);
        text (g, "PRESET", 790, 17, 74, 30, 13.0f, textDim, juce::Justification::centredRight, false);
        text (g, "VOICES", 1557, 12, 80, 16, 12.0f, textDim, juce::Justification::centredLeft, true);
        for (int i = 0; i < 12; ++i)
            PlexisLookAndFeel::drawLed (g, { 1557.0f + (float) i * 19.3f, 35.0f, 14.0f, 9.0f }, i < lastVoiceCount, false);
        text (g, "L", 1486, 46, 22, 14, 9.5f, textDim, juce::Justification::centred);
        text (g, "R", 1506, 46, 22, 14, 9.5f, textDim, juce::Justification::centred);

        // ---- joues de bois (absolues) ------------------------------------------------
        drawWood (g, { 0, 63, 12, 815 });
        drawWood (g, { 1788, 63, 12, 815 });

        // ---- panneau de jeu --------------------------------------------------------------------------------
        drawPanel (g, { 20, 706, 215, 152 }, {});
        text (g, "GLIDE", 35, 712, 100, 16, 12.0f, PlexisTheme::text, juce::Justification::centredLeft);
        text (g, "RELEASE", 35, 772, 100, 16, 12.0f, PlexisTheme::text, juce::Justification::centredLeft);
        ctext (g, "PITCH", 126, 842, 60, 12.0f, PlexisTheme::text);
        ctext (g, "MOD", 196, 842, 60, 12.0f, PlexisTheme::text);

        if (mainTab == 0) { paintPresets (g); return; }
        if (mainTab == 2) { paintOptions (g); return; }
        if (subTab == 0) { if (wtEdit >= 0) paintOverlay (g); else paintOsc (g); }
        else if (subTab == 1) paintFilter (g);
        else if (subTab == 2) paintMod (g);
        else paintFx (g);
    }

    // ---- page OSC : 4 boîtes + colonne VOICE ---------------------------------------------------------
    void paintOsc (juce::Graphics& g)
    {
        for (int o = 0; o < 4; ++o)
        {
            const int bx = boxX (o), by = boxY (o);
            drawPanel (g, { (float) bx, (float) by, (float) kBoxW, (float) kBoxH }, "OSCILLATOR " + juce::String (o + 1));
            const bool wt = srcType (o) == 1;
            if (! wt) drawWaveBox (g, { (float) bx + 12, (float) by + 68, 252, 210 }, wave[o]->getIndex());
            else
            {
                const int ti = tableIndexOf (o);
                text (g, ti < plexis::kNumFactoryTables ? juce::String (plexis::factoryTableName (ti)) : juce::String ("USER"),
                      (float) bx + 196, (float) by + 35, 220, 22, 13.0f, accentText, juce::Justification::centredLeft, true, 0.04f);
            }
            if (! wt) ctext (g, "WAVEFORM", (float) bx + 276 + 41, (float) by + 232, 100, 11.0f, textDim, true, 0.04f);
            if (o == 1 || o == 2) text (g, "OSC 1 MASTER", (float) bx + 560, (float) by + 258, 120, 14, 10.5f, textDim, juce::Justification::centredLeft, true, 0.04f);
        }

        // colonne VOICE
        drawPanel (g, { 1422, (float) kPageY, 366, (float) kPageH }, "VOICES");
        ctext (g, "POLYPHONY", 1631, 186, 90, 10.5f, textDim, true, 0.04f);
        ctext (g, "UNISON", 1727, 186, 90, 10.5f, textDim, true, 0.04f);
        g.setColour (panelEdge); g.fillRect (1438.0f, 522.0f, 334.0f, 1.0f); g.fillRect (1438.0f, 594.0f, 334.0f, 1.0f); g.fillRect (1438.0f, 656.0f, 334.0f, 1.0f);
        ctext (g, "TRANSPOSE", 1479, 642, 80, 10.5f, textDim, true, 0.04f);
        ctext (g, "BEND", 1571, 642, 80, 10.5f, textDim, true, 0.04f);
        {
            text (g, "NOISE ON", 1496, 545, 90, 15, 11.0f, PlexisTheme::text, juce::Justification::centredLeft);
            const R led (1634.0f, 566.0f, 9.0f, 9.0f);
            g.setColour (overloadHold > 0 ? ledOn.withAlpha (0.3f) : juce::Colours::transparentBlack); g.fillEllipse (led.expanded (3.0f));
            g.setColour (overloadHold > 0 ? ledOn : ledOff); g.fillEllipse (led);
            g.setColour (juce::Colours::black); g.drawEllipse (led, 1.0f);
            text (g, "OVERLOAD", 1650, 563, 80, 15, 10.5f, textDim.brighter (0.2f), juce::Justification::centredLeft);
        }
    }

    // ---- vue détaillée d'une table ---------------------------------------------------------------------
    void paintOverlay (juce::Graphics& g)
    {
        drawPanel (g, { 12, (float) kPageY, 1776, (float) kPageH }, "EDIT WAVETABLE  -  OSCILLATOR " + juce::String (wtEdit + 1));
        const int ti = tableIndexOf (wtEdit);
        const juce::String cnt = ti < plexis::kNumFactoryTables ? juce::String (ti + 1).paddedLeft ('0', 2) + " / " + juce::String (plexis::kNumFactoryTables) : juce::String ("USER");
        ctext (g, cnt, 1555, 160, 60, 12.0f, accentText, true, 0.04f);
        text (g, "WARP MODE", 1150, 242, 120, 14, 10.5f, textDim, juce::Justification::centredLeft, true, 0.04f);
        text (g, "CARACTERE", 1150, 320, 120, 14, 10.5f, textDim, juce::Justification::centredLeft, true, 0.04f);
        g.setColour (panelEdge); g.fillRect (1150.0f, 396.0f, 620.0f, 1.0f);
    }

    // ---- page FILTERS ---------------------------------------------------------------------------------------
    void paintFilter (juce::Graphics& g)
    {
        drawPanel (g, { 12, 106, 1776, 220 }, "FILTER RESPONSE");
        for (int f = 0; f < plexis::kNumFilters; ++f)
        {
            const float y = (float) (332 + f * 90);
            drawPanel (g, { 12, y, 1776, 86 }, "FILTER " + juce::String (f + 1));
            g.setColour (FilterGraph::colourOf (f)); g.fillRoundedRectangle (14.0f, y + 6.0f, 6.0f, 14.0f, 2.0f);
            text (g, "IN", 804, y + 38, 24, 16, 10.5f, textDim, juce::Justification::centredLeft, true, 0.04f);
            const int lo = plexis::modDestFiltCut (f), hi = plexis::modDestFiltRes (f);
            const auto lines = modLines (lo, hi);
            for (int i = 0; i < juce::jmin (2, lines.size()); ++i)
                text (g, lines[i], 1390, y + 30.0f + 18.0f * (float) i, 390, 16, 11.0f, PlexisTheme::text, juce::Justification::centredLeft, false);
            if (lines.isEmpty()) text (g, "Mod : aucune", 1390, y + 30, 390, 16, 11.0f, textDim, juce::Justification::centredLeft, false);
        }
    }

    // ---- page MOD (enveloppes + LFO) -----------------------------------------------------------------------
    void paintMod (juce::Graphics& g)
    {
        const char* en[] = { "AMP", "ENV 1", "ENV 2", "ENV 3", "ENV 4" };
        for (int e = 0; e < 5; ++e)
        {
            drawPanel (g, { (float) (12 + e * 357), 106, 348, 300 }, en[e]);
            text (g, e == 0 ? "VCA (fixe)" : "source de matrice", (float) (12 + e * 357 + 160), 112, 180, 16, 10.5f, textDim, juce::Justification::centredRight, false);
        }
        drawPanel (g, { 12, 416, 420, 130 }, "LFO 1");
        drawPanel (g, { 441, 416, 420, 130 }, "LFO 2");
        drawPanel (g, { 870, 416, 918, 130 }, "MACROS");
        for (int l = 0; l < 2; ++l) ctext (g, "SYNC", (float) (12 + l * 429 + 16 + 37), 527, 74, 12.0f, PlexisTheme::text);
        drawPanel (g, { 12, 556, 1776, 140 }, "MODULATION MATRIX  (16 emplacements : source -> destination)");
    }

    // ---- page FX ---------------------------------------------------------------------------------------------------
    void paintFx (juce::Graphics& g)
    {
        drawPanel (g, { 12, (float) kPageY, 392, 214 }, "DISTORTION");
        drawPanel (g, { 416, (float) kPageY, 440, 214 }, "CHORUS");
    }

    // ---- page PRESETS -----------------------------------------------------------------------------------------------
    void paintPresets (juce::Graphics& g)
    {
        drawPanel (g, { 744, (float) kPageY, 1044, 200 }, "PRESETS");
        text (g, juce::String (proc.getNumPrograms()) + " presets d'usine", 764, kPageY + 40, 400, 20, 15.0f, PlexisTheme::text, juce::Justification::centredLeft);
        text (g, "Cliquer sur un preset pour le charger. Navigateur par categories et etiquettes : livraison W2-4.",
              764, kPageY + 70, 1000, 20, 12.0f, textDim, juce::Justification::centredLeft, false);
    }

    // ---- page OPTIONS ------------------------------------------------------------------------------------------------
    void paintOptions (juce::Graphics& g)
    {
        drawPanel (g, { 12, (float) kPageY, 500, 140 }, "OUTPUT");
        drawPanel (g, { 12, (float) kPageY + 152, 500, 120 }, "NOISE");
        text (g, "Type de bruit : blanc <-> rose", 190, 304, 300, 18, 12.0f, textDim, juce::Justification::centredLeft, false);
        text (g, "Limiteur de sortie", 164, 154, 300, 18, 12.0f, textDim, juce::Justification::centredLeft, false);
        text (g, "Tonalite de reference 440 Hz", 164, 188, 300, 18, 12.0f, textDim, juce::Justification::centredLeft, false);
    }

    // ------------------------------------------------------------------------------------------------
    WolfyWaveProcessor& proc;
    PlexisLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    std::vector<std::unique_ptr<juce::Component>> owned;
    Grp gOsc, gOvr, gFilt, gEnv, gLfo, gFx, gOpt;

    Knob *tune{}, *glide{}, *modMix{}, *volume{}, *xmod{}, *noiseKnob{}, *detune{}, *spread{}, *drift{}, *velAmp{},
         *distAmt{}, *distTone{}, *distLevel{}, *chRate{}, *chMix{};
    Knob *range[4] {}, *freq[4] {}, *fine[4] {}, *pan[4] {}, *shape[4] {}, *level[4] {}, *envKnob[5][5] {}, *envCurve[5][3] {}, *macroKnob[8] {};
    Knob *fCut[4] {}, *fRes[4] {}, *fDrive[4] {}, *fKey[4] {}, *fCont[4] {}, *fLevel[4] {}, *fbKnob{}, *lfoRate[2] {}, *lfoDelay[2] {};
    IconSelector *wave[4] {}, *lfoWave[2] {};
    RockerSwitch *noiseOn{}, *distOn{}, *glideOn{}, *releaseOn{};
    LedToggle *onSw[4] {}, *rnd[4] {}, *oscMod{}, *osc4Ctrl{}, *sync2{}, *ring2{}, *sync3{}, *ring3{}, *lo4{}, *kbd4{},
              *filterMod{}, *legato{}, *autoDamp{}, *a440{}, *limiter{}, *fOn[4] {}, *fIn[4][5] {}, *fPrev[4] {};
    LcdChoice *fType[4] {}, *fEnv[4] {}, *lfoSync[2] {}, *transpose{}, *bend{}, *polyphony{}, *unison{};
    RadioGrid* voiceMode{};
    FilterGraph filterGraph;
    ChorusPad *chorus1{}, *chorus2{};
    NoiseColorStrip* noiseColor{};
    TabBar mainTabs { juce::StringArray { "PRESETS", "EDITOR", "OPTIONS" } }, subTabs { juce::StringArray { "OSC", "FILTERS", "MOD", "FX" } };
    std::unique_ptr<EnvView> envView[5];
    LcdChoice* mSrc[plexis::kNumModSlots] {};
    std::unique_ptr<ModDestButton> mDest[plexis::kNumModSlots];
    std::unique_ptr<AmountBar> mAmt[plexis::kNumModSlots];
    int mainTab = 1, subTab = 0;
    size_t lastModSig = 0, lastGraphSig = 0;
    Wheel *pitchWheel{}, *modWheel{};
    LevelMeter meterL, meterR;
    ActionButton initBtn { "INIT" }, importBtn { "IMPORT WAV" }, closeBtn { "FERMER" };
    ChevronButton tPrev { true }, tNext { false };
    LcdChoice *typeBox[4] {}, *ovTable[4] {}, *ovWarpMode[4] {};
    Knob *wtPos[4] {}, *wtPhase[4] {}, *wtSmooth[4] {}, *warpAmt[4] {}, *ovPos[4] {}, *ovWarpAmt[4] {}, *ovPhase[4] {}, *ovSmooth[4] {};
    RadioGrid* ovChar[4] {};
    std::unique_ptr<ActionButton> editBtn[4];
    std::unique_ptr<WavetableView> preview[4];
    WavetableView bigView;
    int wtEdit = -1;                       // oscillateur dont la vue détaillée est ouverte (-1 : aucune)
    std::unique_ptr<juce::FileChooser> chooser;
    int lastType[4] { -1, -1, -1, -1 }, lastTableIdx = -1, lastWave[4] { -1, -1, -1, -1 };
    float shownL = 0.0f, shownR = 0.0f;

    PresetListModel presetModel;
    juce::ListBox presetList { "presets", nullptr };
    juce::ComboBox presetBox;
    ChevronButton prevBtn { true }, nextBtn { false };
    juce::MidiKeyboardComponent keyboard;
    int lastVoiceCount = 0, lastProgram = -1, overloadHold = 0;
    bool lastMono = true;
};

// =====================================================================================
WolfyWaveEditor::WolfyWaveEditor (WolfyWaveProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);

    const float scale = juce::jlimit (0.5f, 1.5f, (float) (double) p.apvts.state.getProperty ("uiScale", 0.8));
    setResizable (true, true);
    setResizeLimits (900, 450, 2700, 1350);
    getConstrainer()->setFixedAspectRatio ((double) kLogicalW / (double) kLogicalH);
    setSize (juce::roundToInt ((float) kLogicalW * scale), juce::roundToInt ((float) kLogicalH * scale));
}

WolfyWaveEditor::~WolfyWaveEditor() = default;

void WolfyWaveEditor::paint (juce::Graphics& g) { g.fillAll (PlexisTheme::bgBottom); }

void WolfyWaveEditor::resized()
{
    const float sc = (float) getWidth() / (float) kLogicalW;
    content->setTransform (juce::AffineTransform::scale (sc));
    content->setBounds (0, 0, kLogicalW, kLogicalH);
    proc.apvts.state.setProperty ("uiScale", (double) sc, nullptr);
}
