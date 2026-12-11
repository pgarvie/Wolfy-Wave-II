// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  PluginEditor.cpp : grille du cahier des charges (espace logique 1800 x 878), coordonnées absolues.
//  CONTROLLERS(+VOICES) | OSCILLATORS | FILTER (F1|F2) | MIXER
//  ENVELOPES (AMP|ENV 2|ENV 3) | LFO (1|2) | EFFECTS (DIST|CHORUS) | OUTPUT | jeu + clavier
// =============================================================================
#include "PluginEditor.h"
#include "Presets.h"
#include "gui/Controls.h"
#include "gui/OscPanel.h"
#include "gui/ModPanel.h"

using namespace PlexisTheme;

struct WolfyWaveEditor::Content : public juce::Component, private juce::Timer
{
    using R = juce::Rectangle<float>;
    static constexpr int kOff = 0;
    static int Y (float v) { return juce::roundToInt (v) - kOff; }

    explicit Content (WolfyWaveProcessor& p)
        : proc (p), keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setLookAndFeel (&lnf);
        auto& s = proc.apvts;
        namespace C = ParamChoices;
        using K = IconSelector::Kind;

        // ---- CONTROLLERS -------------------------------------------------------
        tune     = &make<Knob> (s, ParamID::tune, "TUNE");
        glide    = &make<Knob> (s, ParamID::glide, "GLIDE");
        modMix   = &make<Knob> (s, ParamID::modMix, "MOD MIX");
        oscMod   = &make<LedToggle> (s, ParamID::oscMod, "OSC MOD");
        osc4Ctrl = &make<LedToggle> (s, ParamID::osc4Ctrl, "OSC 4\nCTRL");
        transpose = &make<LcdChoice> (s, ParamID::transpose);
        bend      = &make<LcdChoice> (s, ParamID::bendRange);

        // ---- OSCILLATOR BANK ---------------------------------------------------
        const char* rangeIds[] = { ParamID::osc1Range, ParamID::osc2Range, ParamID::osc3Range, ParamID::osc4Range };
        const char* waveIds[]  = { ParamID::osc1Wave, ParamID::osc2Wave, ParamID::osc3Wave, ParamID::osc4Wave };
        const char* shapeIds[] = { ParamID::osc1Shape, ParamID::osc2Shape, ParamID::osc3Shape, ParamID::osc4Shape };
        const char* levelIds[] = { ParamID::osc1Level, ParamID::osc2Level, ParamID::osc3Level, ParamID::osc4Level };
        const char* onIds[]    = { ParamID::osc1On, ParamID::osc2On, ParamID::osc3On, ParamID::osc4On };
        const char* freqIds[]  = { nullptr, ParamID::osc2Freq, ParamID::osc3Freq, ParamID::osc4Freq };
        for (int o = 0; o < 4; ++o)
        {
            range[o] = &make<Knob> (s, rangeIds[o], "", Knob::Text::Value, 225.0f, 450.0f);   // 6 crans de 45°
            if (freqIds[o] != nullptr) freq[o] = &make<Knob> (s, freqIds[o], "", Knob::Text::Value);
            wave[o]  = &make<IconSelector> (s, waveIds[o], K::Wave);
            shape[o] = &make<Knob> (s, shapeIds[o], "", Knob::Text::Value);
            level[o] = &make<Knob> (s, levelIds[o], "", Knob::Text::None);
            on[o]    = &make<RockerSwitch> (s, onIds[o], "ON");
        }
        // ---- OSCILLATORS : onglets, type, tables wavetable ----------------------------------
        const char* typeIds[] = { ParamID::src1Type, ParamID::src2Type, ParamID::src3Type, ParamID::src4Type };
        for (int o = 0; o < 4; ++o)
        {
            typeBox[o]   = &make<LcdChoice> (s, typeIds[o]);
            tableBox[o]  = &make<LcdChoice> (s, ParamID::srcTable[o]);
            wtPos[o]     = &make<Knob> (s, ParamID::srcPosition[o], "POSITION");
            wtPhase[o]   = &make<Knob> (s, ParamID::srcPhase[o], "PHASE");
            wtSmooth[o]  = &make<Knob> (s, ParamID::srcSmooth[o], "SMOOTH");
            warpMode[o]  = &make<LcdChoice> (s, ParamID::srcWarpMode[o]);
            warpAmt[o]   = &make<Knob> (s, ParamID::srcWarpAmt[o], "WARP AMT");
            wtChar[o]    = &make<RadioGrid> (s, ParamID::srcCharacter[o], juce::StringArray { "SMOOTH", "PPG" },
                                             std::vector<juce::Point<int>> { { 0, 0 }, { 0, 22 } }, 92);
        }
        tabs.typeOf = [this] (int o) { return srcType (o); };
        tabs.onSelect = [this] (int o) { sel = o; proc.apvts.state.setProperty ("uiSource", o, nullptr); updateSourceUi(); };
        sel = juce::jlimit (0, 3, (int) proc.apvts.state.getProperty ("uiSource", 0));
        addAndMakeVisible (tabs);
        view.getState = [this]
        {
            WavetableView::State st;
            st.table = proc.getDisplayTable (sel);
            st.position = proc.apvts.getRawParameterValue (ParamID::srcPosition[sel])->load();
            st.ppg = proc.apvts.getRawParameterValue (ParamID::srcCharacter[sel])->load() > 0.5f;
            return st;
        };
        view.onPosition = [this] (float v, int phase)
        {
            auto* prm = proc.apvts.getParameter (ParamID::srcPosition[sel]);
            if (phase == 0) { prm->beginChangeGesture(); prm->setValueNotifyingHost (v); }
            else if (phase == 1) prm->setValueNotifyingHost (v);
            else prm->endChangeGesture();
        };
        addAndMakeVisible (view);
        tPrev.onClick = [this] { stepTable (-1); };
        tNext.onClick = [this] { stepTable (+1); };
        importBtn.onClick = [this] { startImport(); };
        addAndMakeVisible (tPrev); addAndMakeVisible (tNext); addAndMakeVisible (importBtn);
        importBtn.setTooltip ("Importer un fichier .wav comme table USER de la source (voir README)");

        sync2 = &make<LedToggle> (s, ParamID::sync2, "SYNC");  ring2 = &make<LedToggle> (s, ParamID::ring2, "RING");
        sync3 = &make<LedToggle> (s, ParamID::sync3, "SYNC");  ring3 = &make<LedToggle> (s, ParamID::ring3, "RING");
        lo4   = &make<LedToggle> (s, ParamID::osc4Lo, "LO");   kbd4  = &make<LedToggle> (s, ParamID::osc4Kbd, "KBD");
        xmod    = &make<Knob> (s, ParamID::xmod, u8 ("OSC 1 \xe2\x86\x92 2"));

        // ---- MIXER -------------------------------------------------------------
        noiseKnob = &make<Knob> (s, ParamID::noiseLevel, "", Knob::Text::None);
        noiseOn   = &make<RockerSwitch> (s, ParamID::noiseOn, "ON");
        noiseColor = &make<NoiseColorStrip> (s, ParamID::noiseColor);

        // ---- FILTER (F1 | F2) ----------------------------------------------------------
        const char* ftIds[] = { ParamID::filterType, ParamID::filter2Type }, *cuIds[] = { ParamID::cutoff, ParamID::cutoff2 },
                   *emIds[] = { ParamID::emphasis, ParamID::emphasis2 }, *coIds[] = { ParamID::contourAmt, ParamID::contourAmt2 },
                   *k1Ids[] = { ParamID::kbd1, ParamID::kbd1b }, *k2Ids[] = { ParamID::kbd2, ParamID::kbd2b };
        for (int f = 0; f < 2; ++f)
        {
            filterType[f] = &make<IconSelector> (s, ftIds[f], K::FilterType);
            cutoff[f]   = &make<Knob> (s, cuIds[f], "CUTOFF");
            emphasis[f] = &make<Knob> (s, emIds[f], "EMPHASIS");
            contour[f]  = &make<Knob> (s, coIds[f], "AMOUNT OF\nCONTOUR");
            kbd1[f] = &make<LedToggle> (s, k1Ids[f], "KBD 1");
            kbd2[f] = &make<LedToggle> (s, k2Ids[f], "KBD 2");
        }
        filterMod = &make<LedToggle> (s, ParamID::filterMod, "FILTER MOD");
        filter2On = &make<RockerSwitch> (s, ParamID::filter2On, "ON");
        routing   = &make<RadioGrid> (s, ParamID::filterSerial, C::routing, std::vector<juce::Point<int>> { { 0, 0 }, { 0, 22 } }, 110);
        filterTabs.onSelect = [this] (int i) { fTab = i; updateTabs(); };
        addAndMakeVisible (filterTabs);

        // ---- ENVELOPES (AMP | ENV 2 | ENV 3) ----------------------------------------------
        const char* fIds[] = { ParamID::fltA, ParamID::fltD, ParamID::fltS, ParamID::fltR, ParamID::fltVel };
        const char* lIds[] = { ParamID::ldA, ParamID::ldD, ParamID::ldS, ParamID::ldR, ParamID::ldVel };
        const char* eIds[] = { ParamID::e3A, ParamID::e3D, ParamID::e3S, ParamID::e3R, ParamID::e3Vel };
        const char* names[] = { "ATK", "DEC", "SUS", "REL", "VEL" };
        for (int i = 0; i < 5; ++i)
        {
            ldKnob[i]  = &make<Knob> (s, lIds[i], names[i]);
            fltKnob[i] = &make<Knob> (s, fIds[i], names[i]);
            e3Knob[i]  = &make<Knob> (s, eIds[i], names[i]);
        }
        envTabs.onSelect = [this] (int i) { eTab = i; updateTabs(); };
        addAndMakeVisible (envTabs);

        // ---- LFO (1 | 2) ----------------------------------------------------------------------
        const char* lwIds[] = { ParamID::lfoWave, ParamID::lfo2Wave }, *lsIds[] = { ParamID::lfoSync, ParamID::lfo2Sync },
                   *lrIds[] = { ParamID::lfoRate, ParamID::lfo2Rate }, *ldIds[] = { ParamID::lfoDelay, ParamID::lfo2Delay };
        for (int l = 0; l < 2; ++l)
        {
            lfoWave[l]  = &make<IconSelector> (s, lwIds[l], K::LfoWave);
            lfoSync[l]  = &make<LcdChoice> (s, lsIds[l]);
            lfoRate[l]  = &make<Knob> (s, lrIds[l], "RATE");
            lfoDelay[l] = &make<Knob> (s, ldIds[l], "DELAY");
        }
        lfoTabs.onSelect = [this] (int i) { lTab = i; updateTabs(); };
        addAndMakeVisible (lfoTabs);

        // ---- matrice de modulation : 8 emplacements par source (4 visibles) ---------------------
        auto typesFn = [this] (plexis::SourceType* t) { for (int o = 0; o < 4; ++o) t[o] = (plexis::SourceType) srcType (o); };
        for (int m = 0; m < plexis::kNumModSources; ++m) { slotsView[m] = std::make_unique<ModSlotsView> (s, m, typesFn); addAndMakeVisible (*slotsView[m]); }

        // ---- VOICES ------------------------------------------------------------
        voiceMode = &make<RadioGrid> (s, ParamID::voiceMode, C::voiceMode, std::vector<juce::Point<int>> { { 0, 0 }, { 0, 21 } }, 90);
        legato    = &make<LedToggle> (s, ParamID::legato, "LEGATO");
        polyphony = &make<LcdChoice> (s, ParamID::polyphony, true);
        unison    = &make<LcdChoice> (s, ParamID::unison, true);
        detune    = &make<Knob> (s, ParamID::uniDetune, "DETUNE");
        spread    = &make<Knob> (s, ParamID::spread, "SPREAD");
        drift     = &make<Knob> (s, ParamID::drift, "DRIFT");
        velAmp    = &make<Knob> (s, ParamID::velAmp, u8 ("VEL\xe2\x86\x92" "AMP"));
        autoDamp  = &make<LedToggle> (s, ParamID::autoDamp, "AUTO DAMP");

        // ---- EFFECTS -----------------------------------------------------------
        distAmt   = &make<Knob> (s, ParamID::distAmt, "DIST");
        distTone  = &make<Knob> (s, ParamID::distTone, "TONE");
        distLevel = &make<Knob> (s, ParamID::distLevel, "LEVEL");
        distOn    = &make<RockerSwitch> (s, ParamID::distOn, "ON");
        chorus1   = &make<ChorusPad> (s, ParamID::chorus1, "I");
        chorus2   = &make<ChorusPad> (s, ParamID::chorus2, "II");
        chRate    = &make<Knob> (s, ParamID::chorusRate, "RATE");
        chMix     = &make<Knob> (s, ParamID::chorusMix, "MIX");
        fxTabs.onSelect = [this] (int i) { xTab = i; updateTabs(); };
        addAndMakeVisible (fxTabs);

        // ---- OUTPUT ------------------------------------------------------------
        volume  = &make<Knob> (s, ParamID::volume, "VOLUME");
        limiter = &make<LedToggle> (s, ParamID::limiter, "LIMITER");
        a440    = &make<LedToggle> (s, ParamID::a440, "A-440");
        addAndMakeVisible (meterL); addAndMakeVisible (meterR);

        // ---- panneau de jeu ----------------------------------------------------
        glideOn   = &make<RockerSwitch> (s, ParamID::glideOn);
        releaseOn = &make<RockerSwitch> (s, ParamID::releaseOn);
        pitchWheel = &make<Wheel> (true, [this] (float v) { proc.setUiPitchBend ((v - 0.5f) * 2.0f); }, 0.5f);
        modWheel   = &make<Wheel> (false, [this] (float v) { proc.setUiModWheel (v); }, 0.0f);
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

        layout();
        updateSourceUi();
        view.refresh();
        updateEnabled();
        updateTabs();
        startTimerHz (24);
    }

    ~Content() override { setLookAndFeel (nullptr); }

    template <typename T, typename... Args>
    T& make (Args&&... args)
    {
        auto c = std::make_unique<T> (std::forward<Args> (args)...);
        T& ref = *c; addAndMakeVisible (ref); owned.push_back (std::move (c)); return ref;
    }

    void refreshPresetBox()
    {
        presetBox.clear (juce::dontSendNotification);
        for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem (proc.getProgramName (i), i + 1);
        presetBox.setSelectedItemIndex (proc.getCurrentProgram(), juce::dontSendNotification);
        lastProgram = proc.getCurrentProgram();
    }

    int srcType (int o) const
    {
        const char* ids[] = { ParamID::src1Type, ParamID::src2Type, ParamID::src3Type, ParamID::src4Type };
        return (int) std::lround (proc.apvts.getRawParameterValue (ids[o])->load());
    }
    int tableIndex() const { return (int) std::lround (proc.apvts.getRawParameterValue (ParamID::srcTable[sel])->load()); }

    void stepTable (int d)
    {
        auto* prm = proc.apvts.getParameter (ParamID::srcTable[sel]);
        const int n = (int) plexis::kNumFactoryTables + 1;      // 30 tables + USER
        const int idx = (tableIndex() + d + n) % n;
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) idx)); prm->endChangeGesture();

    }

    void startImport()
    {
        chooser = std::make_unique<juce::FileChooser> ("Importer une table (.wav)", juce::File(), "*.wav;*.WAV");
        const int src = sel;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, src] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            juce::String msg;
            const bool ok = proc.importWavetable (src, f, msg);
            view.setStatus (ok ? msg : "ERREUR : " + msg, ! ok);
        });
    }

    // Visibilité des contrôles selon la source éditée et son type
    void updateSourceUi()
    {
        for (int o = 0; o < 4; ++o)
        {
            const bool s = (o == sel), wt = srcType (o) == 1;
            typeBox[o]->setVisible (s);
            tableBox[o]->setVisible (s && wt);
            warpMode[o]->setVisible (s && wt); warpAmt[o]->setVisible (s && wt);
            wtPos[o]->setVisible (s && wt); wtPhase[o]->setVisible (s && wt); wtSmooth[o]->setVisible (s && wt); wtChar[o]->setVisible (s && wt);
            wave[o]->setVisible (s && ! wt); shape[o]->setVisible (s && ! wt);
            range[o]->setVisible (s); level[o]->setVisible (s); on[o]->setVisible (s);
            if (freq[o]) freq[o]->setVisible (s);
            lastType[o] = srcType (o);
        }
        const bool wtSel = srcType (sel) == 1;
        view.setVisible (wtSel); tPrev.setVisible (wtSel); tNext.setVisible (wtSel); importBtn.setVisible (wtSel);
        sync2->setVisible (sel == 1); ring2->setVisible (sel == 1);
        sync3->setVisible (sel == 2); ring3->setVisible (sel == 2);
        lo4->setVisible (sel == 3);   kbd4->setVisible (sel == 3);
        tabs.setSelected (sel); tabs.repaint();
        repaint (247, 76, 770, 392);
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
        // CONTROLLERS (+ VOICES)
        tune->place (78, 150, 54);  glide->place (177, 150, 54);  modMix->place (78, 240, 54);
        oscMod->setBounds (135, 226, 90, 15);
        osc4Ctrl->setBounds (135, 248, 90, 30);
        transpose->setBounds (31, 320, 74, 23);  bend->setBounds (150, 320, 74, 23);
        voiceMode->setBounds (34, 398, 100, 40);
        legato->setBounds (34, 444, 100, 14);
        polyphony->setBounds (150, 396, 59, 22);  unison->setBounds (150, 446, 59, 22);
        detune->place (66, 520, 44, 90);  spread->place (176, 520, 44, 90);
        drift->place (66, 600, 44, 90);   velAmp->place (176, 600, 44, 90);
        autoDamp->setBounds (34, 668, 120, 14);

        // OSCILLATORS
        tabs.setBounds (259, 108, 746, 26);
        typeBox_layout();
        tPrev.setBounds (380, 142, 28, 22);  tNext.setBounds (616, 142, 28, 22);
        importBtn.setBounds (880, 142, 125, 22);
        view.setBounds (259, 172, 340, 150);
        for (int o = 0; o < 4; ++o)
        {
            warpMode[o]->setBounds (618, 188, 190, 22);
            wtPos[o]->place (650, 262, 44, 80);  warpAmt[o]->place (720, 262, 44, 80);  wtPhase[o]->place (790, 262, 44, 80);
            wtSmooth[o]->place (860, 262, 44, 80);
            wtChar[o]->setBounds (912, 238, 92, 44);
            wave[o]->setBounds (259, 205, 66, 44);
            shape[o]->place (375, 232, 54, 90);
            range[o]->place (345, 398, 44, 90);
            if (freq[o]) freq[o]->place (430, 398, 46, 100);
            level[o]->place (515, 398, 46, 90);
            on[o]->setBounds (560, 383, RockerSwitch::kW, RockerSwitch::kH + 18);
        }
        sync2->setBounds (650, 376, 70, 14);  ring2->setBounds (650, 398, 70, 14);
        sync3->setBounds (650, 376, 70, 14);  ring3->setBounds (650, 398, 70, 14);
        lo4->setBounds (650, 376, 70, 14);    kbd4->setBounds (650, 398, 70, 14);
        xmod->place (770, 398, 34, 90);

        // FILTER (F1 | F2)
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

        // MIXER
        noiseKnob->place (1598, 190, 56, 70);
        noiseOn->setBounds (1578, 238, RockerSwitch::kW, RockerSwitch::kH + 18);
        noiseColor->setBounds (1535, 292, NoiseColorStrip::kBarW, 38);

        // ENVELOPES
        envTabs.setBounds (259, 510, 516, 26);
        const float ex[] = { 285, 335, 385, 435, 485 };
        for (int i = 0; i < 5; ++i) { ldKnob[i]->place (ex[i], 596, 40, 50); fltKnob[i]->place (ex[i], 596, 40, 50); e3Knob[i]->place (ex[i], 596, 40, 50); }
        slotsView[2]->setBounds (530, 548, 245, 4 * ModSlotsView::kRowH + 22);
        slotsView[3]->setBounds (530, 548, 245, 4 * ModSlotsView::kRowH + 22);

        // LFO
        lfoTabs.setBounds (811, 510, 516, 26);
        for (int l = 0; l < 2; ++l)
        {
            lfoWave[l]->setBounds (811, 556, 69, 41);
            lfoSync[l]->setBounds (811, 622, 74, 23);
            lfoRate[l]->place (944, 590, 36, 60);  lfoDelay[l]->place (1008, 590, 36, 60);
        }
        slotsView[0]->setBounds (1060, 548, 267, 4 * ModSlotsView::kRowH + 22);
        slotsView[1]->setBounds (1060, 548, 267, 4 * ModSlotsView::kRowH + 22);

        // EFFECTS
        fxTabs.setBounds (1363, 510, 226, 26);
        distAmt->place (1383, 582, 38, 60);  distTone->place (1443, 582, 38, 60);  distLevel->place (1503, 582, 38, 60);
        distOn->setBounds (1551, 574, RockerSwitch::kW, RockerSwitch::kH + 18);
        chorus1->setBounds (1368, 552, 56, 34);  chorus2->setBounds (1436, 552, 56, 34);
        chRate->place (1405, 630, 38, 70);  chMix->place (1485, 630, 38, 70);

        // OUTPUT
        volume->place (1655, 548, 56, 100);
        limiter->setBounds (1628, 626, 90, 14);  a440->setBounds (1628, 650, 90, 14);
        meterL.setBounds (1736, 512, 14, 150);  meterR.setBounds (1758, 512, 14, 150);

        // panneau de jeu et clavier
        glideOn->setBounds (35, 730, RockerSwitch::kW, RockerSwitch::kH);
        releaseOn->setBounds (35, 790, RockerSwitch::kW, RockerSwitch::kH);
        pitchWheel->setBounds (112, 714, 28, 112);
        modWheel->setBounds (182, 714, 28, 112);
        keyboard.setBounds (247, 706, 1533, 152);

        // en-tête (absolu)
        prevBtn.setBounds (872, 17, 30, 30);
        presetBox.setBounds (908, 17, 240, 30);
        nextBtn.setBounds (1155, 17, 31, 30);
    }

    void typeBox_layout()
    {
        for (int o = 0; o < 4; ++o) { typeBox[o]->setBounds (259, 142, 112, 22); tableBox[o]->setBounds (412, 142, 200, 22); }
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
        repaint (247, 480, 1100, 214); repaint (1029, 76, 376, 392); repaint (1351, 480, 250, 214);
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
        if ((overloadHold > 0) != wasOn) repaint (1540, 410, 140, 24);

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
        for (int o = 0; o < 4; ++o) if (srcType (o) != lastType[o]) { updateSourceUi(); tabs.repaint(); break; }
        view.refresh(); view.tickStatus();
        if (srcType (sel) == 1) { const int ti = tableIndex(); if (ti != lastTableIdx) { lastTableIdx = ti; repaint (640, 142, 80, 22); } }
        else if (wave[sel]->getIndex() != lastWave) { lastWave = wave[sel]->getIndex(); repaint (450, 172, 555, 150); }
        if (filterType[fTab]->getIndex() != lastFilter) { lastFilter = filterType[fTab]->getIndex(); repaint (1041, 184, 120, 20); }
        { const size_t h = modSignature(); if (h != lastModSig) { lastModSig = h; repaint (835, 330, 175, 130); repaint (1041, 358, 352, 100); for (auto& v : slotsView) if (v) v->repaint(); } }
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
        juce::Random rnd (7);
        for (float y = r.getY(); y < r.getBottom(); y += 4.0f)
        {
            g.setColour (woodDark.withAlpha (0.10f + 0.20f * rnd.nextFloat()));
            g.fillRect (r.getX(), y, r.getWidth(), 1.0f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawRect (r, 1.0f);
    }

    void paint (juce::Graphics& g) override
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, H, false));
        g.fillAll();

        // ---- en-tête (absolu) --------------------------------------------------------
        g.setColour (topBar); g.fillRect (0.0f, 0.0f, W, 62.0f);
        g.setColour (accent); g.fillRect (0.0f, 61.0f, W, 2.0f);
        text (g, "PLEXIS LABS", 24, 10, 200, 14, 11.5f, accent, juce::Justification::centredLeft, true, 0.12f);
        text (g, "WOLFY WAVE", 23, 20, 330, 40, 38.0f, juce::Colour (0xfff2f5ff), juce::Justification::centredLeft, true, 0.04f);
        text (g, "4-SOURCE POLYPHONIC WAVETABLE SYNTHESIZER", 372, 29, 480, 20, 13.0f, textDim, juce::Justification::centredLeft, false, 0.08f);
        text (g, "PRESET", 760, 17, 84, 30, 13.0f, textDim, juce::Justification::centredRight, false);
        text (g, "VOICES", 1557, 12, 80, 16, 12.0f, textDim, juce::Justification::centredLeft, true);
        for (int i = 0; i < 12; ++i)
            PlexisLookAndFeel::drawLed (g, { 1557.0f + (float) i * 19.3f, 35.0f, 14.0f, 9.0f }, i < lastVoiceCount, false);

        // ---- joues de bois (absolues) ------------------------------------------------
        drawWood (g, { 0, 63, 12, 815 });
        drawWood (g, { 1788, 63, 12, 815 });

        // ---- tout le reste est décalé de -22 -------------------------------------------
        g.saveState();
        g.addTransform (juce::AffineTransform::translation (0.0f, -(float) kOff));

        drawPanel (g, { 20, 76, 215, 618 }, "CONTROLLERS");
        drawPanel (g, { 247, 76, 770, 392 }, "OSCILLATORS");
        drawPanel (g, { 1029, 76, 376, 392 }, "FILTER");
        drawPanel (g, { 1417, 76, 363, 392 }, "MIXER");
        drawPanel (g, { 247, 480, 540, 214 }, "ENVELOPES");
        drawPanel (g, { 799, 480, 540, 214 }, "LFO");
        drawPanel (g, { 1351, 480, 250, 214 }, "EFFECTS");
        drawPanel (g, { 1613, 480, 167, 214 }, "OUTPUT");
        drawPanel (g, { 20, 706, 215, 152 }, {});

        // ---- CONTROLLERS (+ VOICES) --------------------------------------------------------
        g.setColour (panelEdge); g.fillRect (34.0f, 304.0f, 187.0f, 1.0f); g.fillRect (34.0f, 366.0f, 187.0f, 1.0f);
        ctext (g, "TRANSPOSE", 68, 354, 90, 11.0f, PlexisTheme::text, true, 0.04f);
        ctext (g, "BEND", 187, 354, 74, 11.0f, PlexisTheme::text, true, 0.04f);
        text (g, "VOICES", 31, 372, 100, 18, 13.0f, accentText, juce::Justification::centredLeft, true, 0.1f);
        ctext (g, u8 ("VOICES 1\xe2\x80\x93" "12"), 180, 428, 90, 11.0f, PlexisTheme::text);
        ctext (g, "UNISON", 180, 478, 90, 11.0f, PlexisTheme::text);

        // ---- OSCILLATORS --------------------------------------------------------------------------
        {
            const bool wt = srcType (sel) == 1;
            if (wt)
            {
                const int ti = tableIndex();
                const juce::String cnt = ti < plexis::kNumFactoryTables ? juce::String (ti + 1).paddedLeft ('0', 2) + " / " + juce::String (plexis::kNumFactoryTables) : juce::String ("USER");
                ctext (g, cnt, 680, 153, 60, 12.0f, accentText, true, 0.04f);
                text (g, "WARP MODE", 618, 170, 100, 14, 10.5f, textDim, juce::Justification::centredLeft, true, 0.04f);
                text (g, "CHARACTER", 912, 222, 100, 14, 10.5f, textDim, juce::Justification::centredLeft, true, 0.04f);
            }
            else
            {
                ctext (g, "WAVEFORM", 292, 189, 100, 11.0f, textDim, true, 0.04f);
                ctext (g, "SHAPE", 375, 189, 100, 11.0f, textDim, true, 0.04f);
                const R box (450.0f, 172.0f, 555.0f, 150.0f);
                g.setColour (lcdBg); g.fillRoundedRectangle (box, 5.0f);
                g.setColour (panelEdge); g.drawRoundedRectangle (box.reduced (0.5f), 5.0f, 1.0f);
                g.setColour (juce::Colour (0xff1b2d4d));
                for (int i = 1; i < 4; ++i) g.fillRect (box.getX() + 8, box.getY() + box.getHeight() * (float) i / 4.0f, box.getWidth() - 16, 1.0f);
                auto path = makeSvgPath (waveSvg (wave[sel]->getIndex()), box.reduced (120.0f, 28.0f));
                g.setColour (accent.withAlpha (0.25f)); g.strokePath (path, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (accentText); g.strokePath (path, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            g.setColour (panelEdge.withAlpha (0.8f)); g.fillRect (258.0f, 332.0f, 746.0f, 1.0f);
            text (g, "OSC " + juce::String (sel + 1), 259, 336, 80, 18, 13.0f, PlexisTheme::text, juce::Justification::centredLeft);
            ctext (g, "RANGE", 345, 366, 100, 11.0f, textDim, true, 0.04f);
            ctext (g, "LEVEL", 515, 366, 100, 11.0f, textDim, true, 0.04f);
            ctext (g, "ON", 580, 366, 60, 11.0f, textDim, true, 0.04f);
            if (sel > 0) ctext (g, "FREQUENCY", 430, 366, 100, 11.0f, textDim, true, 0.04f);
            else { ctext (g, "TUNING", 430, 386, 80, 10.5f, textDim, false); ctext (g, "REFERENCE", 430, 399, 80, 10.5f, textDim, false); }
            if (sel == 1 || sel == 2) ctext (g, "OSC 1 MASTER", 685, 366, 100, 11.0f, textDim, true, 0.04f);
            // MOD SOURCES : emplacements de la matrice qui visent cette source
            g.setColour (panelEdge); g.fillRect (832.0f, 338.0f, 1.0f, 124.0f);
            text (g, "MOD SOURCES", 845, 336, 150, 18, 11.5f, accentText, juce::Justification::centredLeft, true, 0.06f);
            const auto lines = modLines (plexis::modDestOsc (sel, 0), plexis::modDestOsc (sel, plexis::kModDestPerOsc - 1));
            if (lines.isEmpty()) text (g, "aucune", 845, 358, 150, 16, 11.0f, textDim, juce::Justification::centredLeft, false);
            for (int i = 0; i < juce::jmin (6, lines.size()); ++i)
                text (g, lines[i], 845, 358.0f + 16.0f * (float) i, 160, 16, 10.5f, PlexisTheme::text, juce::Justification::centredLeft, false);
        }

        // ---- FILTER ---------------------------------------------------------------------------------
        {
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
        }

        // ---- MIXER -----------------------------------------------------------------------------
        ctext (g, "NOISE", 1598, 128, 120, 15.0f, PlexisTheme::text);
        {
            const R led (1566.0f, 424.0f, 9.0f, 9.0f);
            g.setColour (overloadHold > 0 ? ledOn.withAlpha (0.3f) : juce::Colours::transparentBlack); g.fillEllipse (led.expanded (3.0f));
            g.setColour (overloadHold > 0 ? ledOn : ledOff); g.fillEllipse (led);
            g.setColour (juce::Colours::black); g.drawEllipse (led, 1.0f);
            text (g, "OVERLOAD", 1582, 421, 70, 15, 10.5f, textDim.brighter (0.2f), juce::Justification::centredLeft);
        }

        // ---- ENVELOPES ---------------------------------------------------------------------------
        if (eTab == 0) text (g, "VCA : enveloppe de volume fixe (non modulable)", 530, 556, 245, 40, 11.0f, textDim, juce::Justification::topLeft, false);
        if (eTab == 1) text (g, "ENV 2 : contour de filtre par defaut", 259, 548, 250, 16, 11.0f, textDim, juce::Justification::centredLeft, false);
        if (eTab == 2) text (g, "ENV 3 : enveloppe generale", 259, 548, 250, 16, 11.0f, textDim, juce::Justification::centredLeft, false);

        // ---- LFO ----------------------------------------------------------------------------------
        ctext (g, "SYNC", 848, 654, 74, 12.0f, PlexisTheme::text);

        // ---- EFFECTS ----------------------------------------------------------------------------------
        // (onglets : le titre de chaque effet est dans l'onglet)

        // ---- OUTPUT --------------------------------------------------------------------------------------
        ctext (g, "L", 1743, 676, 20, 11.0f, textDim);
        ctext (g, "R", 1765, 676, 20, 11.0f, textDim);

        // ---- panneau de jeu --------------------------------------------------------------------------------
        text (g, "GLIDE", 35, 712, 100, 16, 12.0f, PlexisTheme::text, juce::Justification::centredLeft);
        text (g, "RELEASE", 35, 772, 100, 16, 12.0f, PlexisTheme::text, juce::Justification::centredLeft);
        ctext (g, "PITCH", 126, 842, 60, 12.0f, PlexisTheme::text);
        ctext (g, "MOD", 196, 842, 60, 12.0f, PlexisTheme::text);

        g.restoreState();
    }

    // ------------------------------------------------------------------------------------------------
    WolfyWaveProcessor& proc;
    PlexisLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    std::vector<std::unique_ptr<juce::Component>> owned;

    Knob *tune{}, *glide{}, *modMix{}, *volume{}, *xmod{}, *noiseKnob{}, *detune{}, *spread{}, *drift{}, *velAmp{},
         *distAmt{}, *distTone{}, *distLevel{}, *chRate{}, *chMix{};
    Knob *range[4] {}, *freq[4] {}, *shape[4] {}, *level[4] {}, *fltKnob[5] {}, *ldKnob[5] {}, *e3Knob[5] {};
    Knob *cutoff[2] {}, *emphasis[2] {}, *contour[2] {}, *lfoRate[2] {}, *lfoDelay[2] {};
    IconSelector *wave[4] {}, *lfoWave[2] {}, *filterType[2] {};
    RockerSwitch *on[4] {}, *noiseOn{}, *distOn{}, *glideOn{}, *releaseOn{}, *filter2On{};
    LedToggle *oscMod{}, *osc4Ctrl{}, *sync2{}, *ring2{}, *sync3{}, *ring3{}, *lo4{}, *kbd4{},
              *filterMod{}, *legato{}, *autoDamp{}, *a440{}, *limiter{}, *kbd1[2] {}, *kbd2[2] {};
    LcdChoice *lfoSync[2] {}, *transpose{}, *bend{}, *polyphony{}, *unison{};
    RadioGrid *voiceMode{}, *routing{};
    ChorusPad *chorus1{}, *chorus2{};
    NoiseColorStrip* noiseColor{};
    TabBar filterTabs { juce::StringArray { "FILTER 1", "FILTER 2" } }, envTabs { juce::StringArray { "AMP", "ENV 2", "ENV 3" } },
           lfoTabs { juce::StringArray { "LFO 1", "LFO 2" } }, fxTabs { juce::StringArray { "DIST", "CHORUS" } };
    std::unique_ptr<ModSlotsView> slotsView[plexis::kNumModSources];
    int fTab = 0, eTab = 1, lTab = 0, xTab = 0;
    size_t lastModSig = 0;
    Wheel *pitchWheel{}, *modWheel{};
    LevelMeter meterL, meterR;
    SourceTabs tabs; WavetableView view; ActionButton importBtn { "IMPORT WAV" };
    ChevronButton tPrev { true }, tNext { false };
    LcdChoice *typeBox[4] {}, *tableBox[4] {};
    Knob *wtPos[4] {}, *wtPhase[4] {}, *wtSmooth[4] {}, *warpAmt[4] {};
    LcdChoice* warpMode[4] {};
    RadioGrid* wtChar[4] {};
    std::unique_ptr<juce::FileChooser> chooser;
    int sel = 0, lastType[4] { -1, -1, -1, -1 }, lastTableIdx = -1, lastWave = -1;
    float shownL = 0.0f, shownR = 0.0f;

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
