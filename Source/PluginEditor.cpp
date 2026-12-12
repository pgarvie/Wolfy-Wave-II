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
    static constexpr float kFiltDx = -1017.0f, kFiltDy = 30.0f;
    static constexpr float kEnvDx = -235.0f, kEnvDy = -374.0f;      // ENVELOPES (247,480) -> (12,106) ; LFO (799,480) -> (564,106)
    static constexpr float kFxDx = -1339.0f, kFxDy = -374.0f;       // EFFECTS (1351,480) -> (12,106)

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
        noiseColor = &make<NoiseColorStrip> (gOsc, s, ParamID::noiseColor);
        transpose = &make<LcdChoice> (gOsc, s, ParamID::transpose);
        bend      = &make<LcdChoice> (gOsc, s, ParamID::bendRange);
        autoDamp  = &make<LedToggle> (gOsc, s, ParamID::autoDamp, "AUTO DAMP");
        oscMod    = &make<LedToggle> (gOsc, s, ParamID::oscMod, "OSC MOD");
        osc4Ctrl  = &make<LedToggle> (gOsc, s, ParamID::osc4Ctrl, "OSC 4 CTRL");

        // ---- FILTER (F1 | F2) ----------------------------------------------------------
        const char* ftIds[] = { ParamID::filterType, ParamID::filter2Type }, *cuIds[] = { ParamID::cutoff, ParamID::cutoff2 },
                   *emIds[] = { ParamID::emphasis, ParamID::emphasis2 }, *coIds[] = { ParamID::contourAmt, ParamID::contourAmt2 },
                   *k1Ids[] = { ParamID::kbd1, ParamID::kbd1b }, *k2Ids[] = { ParamID::kbd2, ParamID::kbd2b };
        for (int f = 0; f < 2; ++f)
        {
            filterType[f] = &make<IconSelector> (gFilt, s, ftIds[f], K::FilterType);
            cutoff[f]   = &make<Knob> (gFilt, s, cuIds[f], "CUTOFF");
            emphasis[f] = &make<Knob> (gFilt, s, emIds[f], "EMPHASIS");
            contour[f]  = &make<Knob> (gFilt, s, coIds[f], "AMOUNT OF\nCONTOUR");
            kbd1[f] = &make<LedToggle> (gFilt, s, k1Ids[f], "KBD 1");
            kbd2[f] = &make<LedToggle> (gFilt, s, k2Ids[f], "KBD 2");
        }
        filterMod = &make<LedToggle> (gFilt, s, ParamID::filterMod, "FILTER MOD");
        filter2On = &make<RockerSwitch> (gFilt, s, ParamID::filter2On, "ON");
        routing   = &make<RadioGrid> (gFilt, s, ParamID::filterSerial, C::routing, std::vector<juce::Point<int>> { { 0, 0 }, { 0, 22 } }, 110);
        filterTabs.onSelect = [this] (int i) { fTab = i; updateTabs(); };
        gFilt.push_back (&filterTabs); addAndMakeVisible (filterTabs);

        // ---- ENVELOPES (AMP | ENV 2 | ENV 3) ----------------------------------------------
        const char* fIds[] = { ParamID::fltA, ParamID::fltD, ParamID::fltS, ParamID::fltR, ParamID::fltVel };
        const char* lIds[] = { ParamID::ldA, ParamID::ldD, ParamID::ldS, ParamID::ldR, ParamID::ldVel };
        const char* eIds[] = { ParamID::e3A, ParamID::e3D, ParamID::e3S, ParamID::e3R, ParamID::e3Vel };
        const char* names[] = { "ATK", "DEC", "SUS", "REL", "VEL" };
        for (int i = 0; i < 5; ++i)
        {
            ldKnob[i]  = &make<Knob> (gEnv, s, lIds[i], names[i]);
            fltKnob[i] = &make<Knob> (gEnv, s, fIds[i], names[i]);
            e3Knob[i]  = &make<Knob> (gEnv, s, eIds[i], names[i]);
        }
        envTabs.onSelect = [this] (int i) { eTab = i; updateTabs(); };
        gEnv.push_back (&envTabs); addAndMakeVisible (envTabs);

        // ---- LFO (1 | 2) ----------------------------------------------------------------------
        const char* lwIds[] = { ParamID::lfoWave, ParamID::lfo2Wave }, *lsIds[] = { ParamID::lfoSync, ParamID::lfo2Sync },
                   *lrIds[] = { ParamID::lfoRate, ParamID::lfo2Rate }, *ldIds[] = { ParamID::lfoDelay, ParamID::lfo2Delay };
        for (int l = 0; l < 2; ++l)
        {
            lfoWave[l]  = &make<IconSelector> (gLfo, s, lwIds[l], K::LfoWave);
            lfoSync[l]  = &make<LcdChoice> (gLfo, s, lsIds[l]);
            lfoRate[l]  = &make<Knob> (gLfo, s, lrIds[l], "RATE");
            lfoDelay[l] = &make<Knob> (gLfo, s, ldIds[l], "DELAY");
        }
        lfoTabs.onSelect = [this] (int i) { lTab = i; updateTabs(); };
        gLfo.push_back (&lfoTabs); addAndMakeVisible (lfoTabs);

        // ---- matrice de modulation : 8 emplacements par source (4 visibles) ---------------------
        auto typesFn = [this] (plexis::SourceType* t) { for (int o = 0; o < 4; ++o) t[o] = (plexis::SourceType) srcType (o); };
        for (int m = 0; m < plexis::kNumModSources; ++m)
        {
            slotsView[m] = std::make_unique<ModSlotsView> (s, m, typesFn); addAndMakeVisible (*slotsView[m]);
            (m < 2 ? gLfo : gEnv).push_back (slotsView[m].get());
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
        fxTabs.onSelect = [this] (int i) { xTab = i; updateTabs(); };
        gFx.push_back (&fxTabs); addAndMakeVisible (fxTabs);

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
        if (! (ed && subTab == 1)) hideAll (gFilt);
        if (! (ed && subTab == 2)) { hideAll (gEnv); hideAll (gLfo); }
        if (! (ed && subTab == 3)) hideAll (gFx);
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
                                                                 noiseKnob, noiseOn, noiseColor, transpose, bend, autoDamp, oscMod, osc4Ctrl }) c->setVisible (base);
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
        noiseOn->setBounds (1438, 544, RockerSwitch::kW, RockerSwitch::kH + 18);
        noiseColor->setBounds (1492, 540, NoiseColorStrip::kBarW, 38);
        transpose->setBounds (1442, 608, 74, 23);  bend->setBounds (1534, 608, 74, 23);
        autoDamp->setBounds (1632, 612, 130, 15);
        oscMod->setBounds (1442, 670, 110, 15);  osc4Ctrl->setBounds (1580, 670, 130, 15);

        // ---- FILTER (F1 | F2) : coordonnées d'origine, puis décalage vers la page ---------------------
        filterTabs.setBounds (1041, 108, 352, 26);
        filter2On->setBounds (1125, 150, RockerSwitch::kW, RockerSwitch::kH + 18);
        routing->setBounds (1190, 148, 150, 40);
        for (int f = 0; f < 2; ++f)
        {
            filterType[f]->setBounds (1041, 142, 60, 40);
            cutoff[f]->place (1100, 255, 64, 110);  emphasis[f]->place (1210, 255, 56, 110);  contour[f]->place (1310, 255, 56, 110);
            kbd1[f]->setBounds (1041, 336, 80, 14);  kbd2[f]->setBounds (1135, 336, 80, 14);
        }
        filterMod->setBounds (1260, 336, 120, 14);

        // ---- ENVELOPES ----------------------------------------------------------------------------
        envTabs.setBounds (259, 510, 516, 26);
        const float ex[] = { 285, 335, 385, 435, 485 };
        for (int i = 0; i < 5; ++i) { ldKnob[i]->place (ex[i], 596, 40, 50); fltKnob[i]->place (ex[i], 596, 40, 50); e3Knob[i]->place (ex[i], 596, 40, 50); }
        slotsView[2]->setBounds (530, 548, 245, 4 * ModSlotsView::kRowH + 22);
        slotsView[3]->setBounds (530, 548, 245, 4 * ModSlotsView::kRowH + 22);

        // ---- LFO ---------------------------------------------------------------------------------------
        lfoTabs.setBounds (811, 510, 516, 26);
        for (int l = 0; l < 2; ++l)
        {
            lfoWave[l]->setBounds (811, 556, 69, 41);
            lfoSync[l]->setBounds (811, 622, 74, 23);
            lfoRate[l]->place (944, 590, 36, 60);  lfoDelay[l]->place (1008, 590, 36, 60);
        }
        slotsView[0]->setBounds (1060, 548, 267, 4 * ModSlotsView::kRowH + 22);
        slotsView[1]->setBounds (1060, 548, 267, 4 * ModSlotsView::kRowH + 22);

        // ---- EFFECTS --------------------------------------------------------------------------------
        fxTabs.setBounds (1363, 510, 226, 26);
        distAmt->place (1383, 582, 38, 60);  distTone->place (1443, 582, 38, 60);  distLevel->place (1503, 582, 38, 60);
        distOn->setBounds (1551, 574, RockerSwitch::kW, RockerSwitch::kH + 18);
        chorus1->setBounds (1368, 552, 56, 34);  chorus2->setBounds (1436, 552, 56, 34);
        chRate->place (1405, 630, 38, 70);  chMix->place (1485, 630, 38, 70);

        // décalage des anciens panneaux vers la page EDITOR
        auto shift = [] (const Grp& g, float dx, float dy) { for (auto* c : g) c->setTopLeftPosition (c->getX() + juce::roundToInt (dx), c->getY() + juce::roundToInt (dy)); };
        shift (gFilt, kFiltDx, kFiltDy);
        shift (gEnv, kEnvDx, kEnvDy);
        shift (gLfo, kEnvDx, kEnvDy);
        shift (gFx, kFxDx, kFxDy);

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
        filterTabs.setSelected (fTab); envTabs.setSelected (eTab); lfoTabs.setSelected (lTab); fxTabs.setSelected (xTab);
        for (int f = 0; f < 2; ++f)
        {
            const bool v = f == fTab;
            filterType[f]->setVisible (v); cutoff[f]->setVisible (v); emphasis[f]->setVisible (v); contour[f]->setVisible (v);
            kbd1[f]->setVisible (v); kbd2[f]->setVisible (v);
        }
        filter2On->setVisible (fTab == 1); routing->setVisible (fTab == 1);
        for (int i = 0; i < 5; ++i) { ldKnob[i]->setVisible (eTab == 0); fltKnob[i]->setVisible (eTab == 1); e3Knob[i]->setVisible (eTab == 2); }
        slotsView[2]->setVisible (eTab == 1); slotsView[3]->setVisible (eTab == 2);
        for (int l = 0; l < 2; ++l)
        {
            lfoWave[l]->setVisible (l == lTab); lfoSync[l]->setVisible (l == lTab); lfoRate[l]->setVisible (l == lTab); lfoDelay[l]->setVisible (l == lTab);
            slotsView[l]->setVisible (l == lTab);
        }
        for (auto* k : { distAmt, distTone, distLevel }) k->setVisible (xTab == 0);
        distOn->setVisible (xTab == 0);
        chorus1->setVisible (xTab == 1); chorus2->setVisible (xTab == 1); chRate->setVisible (xTab == 1); chMix->setVisible (xTab == 1);
        const bool ed = mainTab == 1;
        if (! (ed && subTab == 1)) hideAll (gFilt);
        if (! (ed && subTab == 2)) { hideAll (gEnv); hideAll (gLfo); }
        if (! (ed && subTab == 3)) hideAll (gFx);
        repaint();
    }

    // Lignes de résumé des emplacements de la matrice qui visent un ensemble de destinations
    juce::StringArray modLines (int destLo, int destHi) const
    {
        juce::StringArray out;
        plexis::SourceType t[4]; for (int o = 0; o < 4; ++o) t[o] = (plexis::SourceType) srcType (o);
        const char* srcName[] = { "LFO 1", "LFO 2", "ENV 2", "ENV 3" };
        for (int m = 0; m < plexis::kNumModSources; ++m)
            for (int k = 0; k < plexis::kModSlotsStored; ++k)
            {
                const int d = juce::roundToInt (proc.apvts.getRawParameterValue (modDestId (m, k))->load());
                const float a = proc.apvts.getRawParameterValue (modAmountId (m, k))->load();
                if (d < destLo || d > destHi || std::abs (a) < 0.005f || ! plexis::modDestValid (d, t)) continue;
                char nm[48]; plexis::modDestName (d, t, nm, 48);
                const int pct = juce::roundToInt (a * 100.0f);
                out.add (juce::String (srcName[m]) + "  " + (pct > 0 ? "+" : "") + juce::String (pct) + " %  " + juce::String (nm));
            }
        return out;
    }
    size_t modSignature() const
    {
        size_t h = 1469598103u;
        for (int m = 0; m < plexis::kNumModSources; ++m)
            for (int k = 0; k < plexis::kModSlotsStored; ++k)
            {
                h = h * 1099511628211ull + (size_t) std::lround (proc.apvts.getRawParameterValue (modDestId (m, k))->load());
                h = h * 1099511628211ull + (size_t) std::lround (proc.apvts.getRawParameterValue (modAmountId (m, k))->load() * 1000.0f + 1000.0f);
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
        if (filterType[fTab]->getIndex() != lastFilter) { lastFilter = filterType[fTab]->getIndex(); repaint(); }
        { const size_t h = modSignature(); if (h != lastModSig) { lastModSig = h; repaint(); for (auto& sv : slotsView) if (sv) sv->repaint(); } }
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
        drawPanel (g, { 1422, (float) kPageY, 366, (float) kPageH }, "VOICE");
        ctext (g, "POLYPHONY", 1631, 186, 90, 10.5f, textDim, true, 0.04f);
        ctext (g, "UNISON", 1727, 186, 90, 10.5f, textDim, true, 0.04f);
        g.setColour (panelEdge); g.fillRect (1438.0f, 522.0f, 334.0f, 1.0f); g.fillRect (1438.0f, 594.0f, 334.0f, 1.0f); g.fillRect (1438.0f, 656.0f, 334.0f, 1.0f);
        ctext (g, "TRANSPOSE", 1479, 642, 80, 10.5f, textDim, true, 0.04f);
        ctext (g, "BEND", 1571, 642, 80, 10.5f, textDim, true, 0.04f);
        {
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
        g.saveState(); g.addTransform (juce::AffineTransform::translation (kFiltDx, kFiltDy));
        drawPanel (g, { 1029, 76, 376, 392 }, "FILTER");
        const char* fn[] = { "LADDER 24", "LADDER 12", "BAND-PASS" };
        ctext (g, fn[juce::jlimit (0, 2, filterType[fTab]->getIndex())], 1071, 192, 100, 12.0f, PlexisTheme::text);
        if (fTab == 1) text (g, "ROUTING", 1190, 128, 100, 14, 10.5f, textDim, juce::Justification::centredLeft, true, 0.04f);
        g.setColour (panelEdge); g.fillRect (1041.0f, 356.0f, 352.0f, 1.0f);
        text (g, "MODULATION", 1041, 360, 200, 18, 11.5f, accentText, juce::Justification::centredLeft, true, 0.06f);
        const int lo = fTab == 0 ? plexis::kModDestF1Cut : plexis::kModDestF2Cut;
        const auto lines = modLines (lo, lo + 1);
        if (lines.isEmpty()) text (g, "aucune (ENV 2 passe par AMOUNT OF CONTOUR)", 1041, 382, 340, 16, 11.0f, textDim, juce::Justification::centredLeft, false);
        for (int i = 0; i < juce::jmin (4, lines.size()); ++i)
            text (g, lines[i], 1041, 382.0f + 16.0f * (float) i, 340, 16, 11.0f, PlexisTheme::text, juce::Justification::centredLeft, false);
        g.restoreState();
    }

    // ---- page MOD (enveloppes + LFO) -----------------------------------------------------------------------
    void paintMod (juce::Graphics& g)
    {
        g.saveState(); g.addTransform (juce::AffineTransform::translation (kEnvDx, kEnvDy));
        drawPanel (g, { 247, 480, 540, 214 }, "ENVELOPES");
        drawPanel (g, { 799, 480, 540, 214 }, "LFO");
        if (eTab == 0) text (g, "VCA : enveloppe de volume fixe (non modulable)", 530, 556, 245, 40, 11.0f, textDim, juce::Justification::topLeft, false);
        if (eTab == 1) text (g, "ENV 2 : contour de filtre par defaut", 259, 548, 250, 16, 11.0f, textDim, juce::Justification::centredLeft, false);
        if (eTab == 2) text (g, "ENV 3 : enveloppe generale", 259, 548, 250, 16, 11.0f, textDim, juce::Justification::centredLeft, false);
        ctext (g, "SYNC", 848, 654, 74, 12.0f, PlexisTheme::text);
        g.restoreState();
    }

    // ---- page FX ---------------------------------------------------------------------------------------------------
    void paintFx (juce::Graphics& g)
    {
        g.saveState(); g.addTransform (juce::AffineTransform::translation (kFxDx, kFxDy));
        drawPanel (g, { 1351, 480, 250, 214 }, "EFFECTS");
        g.restoreState();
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
    Knob *range[4] {}, *freq[4] {}, *fine[4] {}, *pan[4] {}, *shape[4] {}, *level[4] {}, *fltKnob[5] {}, *ldKnob[5] {}, *e3Knob[5] {};
    Knob *cutoff[2] {}, *emphasis[2] {}, *contour[2] {}, *lfoRate[2] {}, *lfoDelay[2] {};
    IconSelector *wave[4] {}, *lfoWave[2] {}, *filterType[2] {};
    RockerSwitch *noiseOn{}, *distOn{}, *glideOn{}, *releaseOn{}, *filter2On{};
    LedToggle *onSw[4] {}, *rnd[4] {}, *oscMod{}, *osc4Ctrl{}, *sync2{}, *ring2{}, *sync3{}, *ring3{}, *lo4{}, *kbd4{},
              *filterMod{}, *legato{}, *autoDamp{}, *a440{}, *limiter{}, *kbd1[2] {}, *kbd2[2] {};
    LcdChoice *lfoSync[2] {}, *transpose{}, *bend{}, *polyphony{}, *unison{};
    RadioGrid *voiceMode{}, *routing{};
    ChorusPad *chorus1{}, *chorus2{};
    NoiseColorStrip* noiseColor{};
    TabBar mainTabs { juce::StringArray { "PRESETS", "EDITOR", "OPTIONS" } }, subTabs { juce::StringArray { "OSC", "FILTERS", "MOD", "FX" } };
    TabBar filterTabs { juce::StringArray { "FILTER 1", "FILTER 2" } }, envTabs { juce::StringArray { "AMP", "ENV 2", "ENV 3" } },
           lfoTabs { juce::StringArray { "LFO 1", "LFO 2" } }, fxTabs { juce::StringArray { "DIST", "CHORUS" } };
    std::unique_ptr<ModSlotsView> slotsView[plexis::kNumModSources];
    int mainTab = 1, subTab = 0, fTab = 0, eTab = 1, lTab = 0, xTab = 0;
    size_t lastModSig = 0;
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
    int lastVoiceCount = 0, lastProgram = -1, overloadHold = 0, lastFilter = -1;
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
