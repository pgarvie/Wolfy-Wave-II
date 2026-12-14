// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  Parameters.cpp
// =============================================================================
#include "Parameters.h"
#include "dsp/wavetable/FactoryTables.h"

using namespace juce;
using APF = AudioParameterFloat;
using APC = AudioParameterChoice;
using APB = AudioParameterBool;

namespace
{
    // Format français : virgule décimale, vrai signe moins
    String frNum (float v, int decimals)
    {
        String s = String (std::abs (v), decimals).replaceCharacter ('.', ',');
        const bool neg = v < 0 && s.containsAnyOf ("123456789");
        return (neg ? u8 ("\xe2\x88\x92") : String()) + s;
    }

    NormalisableRange<float> timeRange (float lo, float hi)
    {
        NormalisableRange<float> r (lo, hi);
        // Centre de la courbe : moyenne géométrique si lo > 0. Si lo == 0 (GLIDE, LFO DELAY),
        // la moyenne géométrique vaut 0 -> skew nul -> NaN. On place alors le centre à 10 % de la plage.
        const float centre = lo > 0.0f ? std::sqrt (lo * hi) * 0.6f : lo + (hi - lo) * 0.1f;
        r.setSkewForCentre (centre);
        return r;
    }

    std::unique_ptr<APF> pct (const char* id, const char* name, float def)
    {
        return std::make_unique<APF> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def,
                                      AudioParameterFloatAttributes().withStringFromValueFunction (
                                          [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; }));
    }

    std::unique_ptr<APF> seconds (const char* id, const char* name, float lo, float hi, float def)
    {
        return std::make_unique<APF> (ParameterID { id, 1 }, name, timeRange (lo, hi), def,
                                      AudioParameterFloatAttributes().withStringFromValueFunction (
                                          [] (float v, int) { return v < 1.0f ? frNum (v * 1000.0f, v < 0.01f ? 1 : 0) + " ms"
                                                                              : frNum (v, 2) + " s"; }));
    }

    std::unique_ptr<APF> hertz (const char* id, const char* name, float lo, float hi, float centre, float def)
    {
        NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return std::make_unique<APF> (ParameterID { id, 1 }, name, r, def,
                                      AudioParameterFloatAttributes().withStringFromValueFunction (
                                          [] (float v, int) { return frNum (v, v < 1 ? 2 : 1) + " Hz"; }));
    }

    std::unique_ptr<APF> semis (const char* id, const char* name, float range, float def)
    {
        return std::make_unique<APF> (ParameterID { id, 1 }, name, NormalisableRange<float> (-range, range, 0.01f), def,
                                      AudioParameterFloatAttributes().withStringFromValueFunction (
                                          [] (float v, int) { return (v > 0.004f ? String ("+") : String()) + frNum (v, 2) + " st"; }));
    }

    std::unique_ptr<APC> choice (const char* id, const char* name, const StringArray& c, int def)
    {
        return std::make_unique<APC> (ParameterID { id, 1 }, name, c, def);
    }

    std::unique_ptr<APB> toggle (const char* id, const char* name, bool def)
    {
        return std::make_unique<APB> (ParameterID { id, 1 }, name, def);
    }
}

namespace
{
    struct ModIds
    {
        char sr[plexis::kNumModSlots][8], d[plexis::kNumModSlots][8], a[plexis::kNumModSlots][8];
        char macro[plexis::kNumMacros][8], curve[5][3][8];
        ModIds()
        {
            for (int k = 0; k < plexis::kNumModSlots; ++k)
            {
                std::snprintf (sr[k], 8, "mS%d", k + 1); std::snprintf (d[k], 8, "mD%d", k + 1); std::snprintf (a[k], 8, "mA%d", k + 1);
            }
            for (int k = 0; k < plexis::kNumMacros; ++k) std::snprintf (macro[k], 8, "macro%d", k + 1);
            for (int e = 0; e < 5; ++e) for (int k = 0; k < 3; ++k) std::snprintf (curve[e][k], 8, "cv%d%c", e, "ADR"[k]);
        }
    };
    const ModIds& modIds() { static const ModIds ids; return ids; }
}
namespace
{
    struct FltIds
    {
        char id[(int) FltParam::Count][plexis::kNumFilters][16];
        FltIds()
        {
            const char* base[] = { "filter%dOn", "filter%dType", "cutoff%d", "emphasis%d", "contourAmt%d", "keyTrack%d", "drive%d",
                                   "fLevel%d", "fEnv%d", "f%dOsc1", "f%dOsc2", "f%dOsc3", "f%dOsc4", "f%dNoise", "f%dPrev" };
            const char* legacy[2][7] = { { "filter1On", "filterType", "cutoff", "emphasis", "contourAmt", "keyTrack", "drive1" },
                                         { "filter2On", "filter2Type", "cutoff2", "emphasis2", "contourAmt2", "keyTrack2", "drive2" } };
            for (int k = 0; k < (int) FltParam::Count; ++k)
                for (int f = 0; f < plexis::kNumFilters; ++f)
                {
                    if (k < 7 && f < 2) std::snprintf (id[k][f], 16, "%s", legacy[f][k]);
                    else std::snprintf (id[k][f], 16, base[k], f + 1);
                }
        }
    };
    const FltIds& fltIds() { static const FltIds ids; return ids; }
    struct EnvXIds
    {
        char id[1][5][8];
        EnvXIds() { const char* p[] = { "A", "D", "S", "R", "Vel" }; for (int e = 0; e < 1; ++e) for (int k = 0; k < 5; ++k) std::snprintf (id[e][k], 8, "x%d%s", e + 3, p[k]); }
    };
    const EnvXIds& envXIds() { static const EnvXIds ids; return ids; }
}
const char* fltId (FltParam kind, int filter) { return fltIds().id[(int) kind][filter]; }
const char* envXId (int env, int part) { return envXIds().id[env][part]; }
const char* modSrcId (int slot)   { return modIds().sr[slot]; }
const char* modDestId (int slot)  { return modIds().d[slot]; }
const char* macroId (int i)       { return modIds().macro[i]; }
const char* envCurveId (int e, int p) { return modIds().curve[e][p]; }
const char* modAmountId (int slot) { return modIds().a[slot]; }

AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    namespace C = ParamChoices;

    // ---- CONTROLLERS ---------------------------------------------------------
    l.add (std::make_unique<APF> (ParameterID { ParamID::tune, 1 }, "Tune", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
                                  AudioParameterFloatAttributes().withStringFromValueFunction (
                                      [] (float v, int) { return (v > 0.04f ? String ("+") : String()) + frNum (v, 1) + " ct"; })));
    l.add (seconds (ParamID::glide, "Glide", 0.0f, 3.0f, 0.12f));
    l.add (toggle  (ParamID::glideOn, "Glide On", true));
    l.add (pct     (ParamID::modMix, "Mod Mix (OSC4/LFO1 <-> Noise)", 0.37f));
    l.add (toggle  (ParamID::oscMod, "Osc Mod", true));
    l.add (toggle  (ParamID::osc4Ctrl, "Osc 4 Ctrl (OSC 4 = mod source)", true));
    l.add (choice  (ParamID::bendRange, "Pitch Bend Range", C::bend(), 2));
    l.add (choice  (ParamID::transpose, "Transpose", C::transpose(), 2));

    // ---- LFO 1 ---------------------------------------------------------------
    l.add (choice (ParamID::lfoWave, "LFO 1 Wave", C::lfoWaves, 1));
    l.add (choice (ParamID::lfoSync, "LFO 1 Sync", C::lfoSync, 7));
    l.add (hertz  (ParamID::lfoRate, "LFO 1 Rate", 0.02f, 40.0f, 2.0f, 4.5f));
    l.add (seconds (ParamID::lfoDelay, "LFO 1 Delay", 0.0f, 5.0f, 0.1f));

    // ---- OSCILLATOR BANK -----------------------------------------------------
    const char* ranges[] = { ParamID::osc1Range, ParamID::osc2Range, ParamID::osc3Range, ParamID::osc4Range };
    const char* waves[]  = { ParamID::osc1Wave, ParamID::osc2Wave, ParamID::osc3Wave, ParamID::osc4Wave };
    const char* shapes[] = { ParamID::osc1Shape, ParamID::osc2Shape, ParamID::osc3Shape, ParamID::osc4Shape };
    const char* levels[] = { ParamID::osc1Level, ParamID::osc2Level, ParamID::osc3Level, ParamID::osc4Level };
    const char* ons[]    = { ParamID::osc1On, ParamID::osc2On, ParamID::osc3On, ParamID::osc4On };
    const char* types[]  = { ParamID::src1Type, ParamID::src2Type, ParamID::src3Type, ParamID::src4Type };
    const char* names[]  = { "Osc1", "Osc2", "Osc3", "Osc4" };
    const int   defRange[] = { 3, 3, 2, 3 }, defWave[] = { 2, 2, 4, 3 };
    const float defShape[] = { 0.15f, 0.0f, 0.33f, 0.10f }, defLevel[] = { 0.80f, 0.70f, 0.59f, 0.40f };
    for (int o = 0; o < 4; ++o)
    {
        const String n (names[o]);
        // 0 = VA, 1 = WAVETABLE (rendu à partir de M3 ; silencieux d'ici là)
        l.add (choice (types[o],  (n + " Source Type").toRawUTF8(), StringArray { "VA", "WAVETABLE" }, 0));
        {   // source Wavetable : table (0..29 usine, 30 = importée), position dans la table, phase, SMOOTH, caractère
            StringArray tableNames;
            for (int t = 0; t < plexis::kNumFactoryTables; ++t) tableNames.add (plexis::factoryTableName (t));
            tableNames.add ("USER");
            l.add (choice (ParamID::srcTable[o], (n + " WT Table").toRawUTF8(), tableNames, 1));
            l.add (pct    (ParamID::srcPosition[o], (n + " WT Position").toRawUTF8(), 0.0f));
            l.add (std::make_unique<APF> (ParameterID { ParamID::srcPhase[o], 1 }, (n + " WT Phase").toRawUTF8(), NormalisableRange<float> (0.0f, 360.0f, 1.0f), 0.0f,
                                          AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String ((int) std::lround (v)) + u8 ("\xc2\xb0"); })));
            l.add (pct    (ParamID::srcSmooth[o], (n + " WT Smooth").toRawUTF8(), 0.8f));
            l.add (choice (ParamID::srcCharacter[o], (n + " WT Character").toRawUTF8(), StringArray { "SMOOTH", "PPG" }, 0));
            l.add (choice (ParamID::srcWarpMode[o], (n + " WT Warp Mode").toRawUTF8(), StringArray { "OFF", "BEND +", "BEND -", "SYNC", "PWM", "MIRROR", "FLIP" }, 0));
            l.add (pct    (ParamID::srcWarpAmt[o], (n + " WT Warp Amount").toRawUTF8(), 0.0f));
        }
        l.add (choice (ranges[o], (n + " Range").toRawUTF8(), C::ranges, defRange[o]));
        l.add (choice (waves[o],  (n + " Waveform").toRawUTF8(), C::waves, defWave[o]));
        l.add (pct (shapes[o], (n + " Shape").toRawUTF8(), defShape[o]));
        l.add (pct (levels[o], (n + " Level").toRawUTF8(), defLevel[o]));
        l.add (toggle (ons[o], (n + " On").toRawUTF8(), true));
    }
    l.add (semis (ParamID::osc1Freq, "Osc1 Frequency", 7.0f, 0.0f));
    for (int o = 0; o < 4; ++o)
    {
        const String n (names[o]);
        l.add (std::make_unique<APF> (ParameterID { ParamID::oscPan[o], 1 }, (n + " Pan").toRawUTF8(), NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f,
                                      AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                                          { const int p = (int) std::lround (v * 100.0f); return p == 0 ? String ("C") : (p < 0 ? "L " + String (-p) : "R " + String (p)); })));
        l.add (std::make_unique<APF> (ParameterID { ParamID::oscFine[o], 1 }, (n + " Fine").toRawUTF8(), NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
                                      AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                                          { const int c = (int) std::lround (v); return (c > 0 ? String ("+") : String()) + String (c) + " ct"; })));
        l.add (toggle (ParamID::oscRnd[o], (n + " Random Phase").toRawUTF8(), true));
    }
    l.add (semis (ParamID::osc2Freq, "Osc2 Frequency", 7.0f, 0.07f));
    l.add (semis (ParamID::osc3Freq, "Osc3 Frequency", 7.0f, -0.05f));
    l.add (semis (ParamID::osc4Freq, "Osc4 Frequency", 7.0f, 0.12f));
    l.add (toggle (ParamID::sync2, "Osc2 Sync (master OSC1)", false));
    l.add (toggle (ParamID::ring2, "Osc2 Ring (master OSC1)", false));
    l.add (toggle (ParamID::sync3, "Osc3 Sync (master OSC1)", true));
    l.add (toggle (ParamID::ring3, "Osc3 Ring (master OSC1)", false));
    l.add (toggle (ParamID::osc4Lo,  "Osc4 LO", false));
    l.add (toggle (ParamID::osc4Kbd, "Osc4 KBD", true));

    // ---- X-MOD ----------------------------------------------------------------
    l.add (pct (ParamID::xmod, "X-MOD (OSC1 -> OSC2)", 0.0f));

    // ---- LFO 2 (général) -------------------------------------------------------
    l.add (choice (ParamID::lfo2Wave, "LFO 2 Wave", C::lfoWaves, 1));
    l.add (choice (ParamID::lfo2Sync, "LFO 2 Sync", C::lfoSync, 0));
    l.add (hertz  (ParamID::lfo2Rate, "LFO 2 Rate", 0.02f, 40.0f, 2.0f, 0.8f));
    l.add (seconds (ParamID::lfo2Delay, "LFO 2 Delay", 0.0f, 5.0f, 0.0f));

    // ---- LFO 3 et LFO 4 (sources de la matrice) -----------------------------------
    l.add (choice (ParamID::lfo3Wave, "LFO 3 Wave", C::lfoWaves, 0));
    l.add (choice (ParamID::lfo3Sync, "LFO 3 Sync", C::lfoSync, 0));
    l.add (hertz  (ParamID::lfo3Rate, "LFO 3 Rate", 0.02f, 40.0f, 2.0f, 0.5f));
    l.add (seconds (ParamID::lfo3Delay, "LFO 3 Delay", 0.0f, 5.0f, 0.0f));
    l.add (choice (ParamID::lfo4Wave, "LFO 4 Wave", C::lfoWaves, 0));
    l.add (choice (ParamID::lfo4Sync, "LFO 4 Sync", C::lfoSync, 0));
    l.add (hertz  (ParamID::lfo4Rate, "LFO 4 Rate", 0.02f, 40.0f, 2.0f, 2.0f));
    l.add (seconds (ParamID::lfo4Delay, "LFO 4 Delay", 0.0f, 5.0f, 0.0f));

    // ---- MIXER ---------------------------------------------------------------
    l.add (pct (ParamID::noiseLevel, "Noise Volume", 0.18f));
    l.add (toggle (ParamID::noiseOn, "Noise On", false));
    l.add (std::make_unique<APF> (ParameterID { ParamID::noiseColor, 1 }, "Noise Color (white-pink)", NormalisableRange<float> (0.0f, 1.0f), 0.0f,
                                  AudioParameterFloatAttributes().withStringFromValueFunction (
                                      [] (float v, int) { return v < 0.02f ? String ("white") : v > 0.98f ? String ("pink") : String (roundToInt (v * 100.0f)) + " % pink"; })));

    // ---- MODIFIERS -----------------------------------------------------------
    l.add (choice (ParamID::filterType, "Filter Type", C::filterType, 0));
    {
        NormalisableRange<float> r (20.0f, 20000.0f);
        r.setSkewForCentre (630.0f);
        l.add (std::make_unique<APF> (ParameterID { ParamID::cutoff, 1 }, "Cutoff", r, 420.0f,
                                      AudioParameterFloatAttributes().withStringFromValueFunction (
                                          [] (float v, int) { return v < 1000 ? String (roundToInt (v)) + " Hz" : frNum (v / 1000.0f, 2) + " kHz"; })));
    }
    l.add (pct (ParamID::emphasis,   "Emphasis", 0.50f));
    l.add (pct (ParamID::contourAmt, "Amount of Contour", 0.46f));
    l.add (pct (ParamID::keyTrack, "Filter 1 Key Track", 1.0f / 3.0f));
    l.add (pct (ParamID::fbLevel, "Filter Feedback", 0.0f));
    l.add (toggle (ParamID::filterMod, "Filter Mod", false));
    l.add (seconds (ParamID::fltA, "Env 2 Attack",  0.0005f, 10.0f, 0.004f));
    l.add (seconds (ParamID::fltD, "Env 2 Decay",   0.001f,  10.0f, 0.35f));
    l.add (pct     (ParamID::fltS, "Env 2 Sustain", 0.33f));
    l.add (seconds (ParamID::fltR, "Env 2 Release", 0.001f,  10.0f, 0.15f));
    l.add (pct     (ParamID::fltVel, "Env 2 Velocity", 0.22f));
    l.add (seconds (ParamID::ldA, "Env 1 (Amp) Attack",  0.0005f, 10.0f, 0.003f));
    l.add (seconds (ParamID::ldD, "Env 1 (Amp) Decay",   0.001f,  10.0f, 0.5f));
    l.add (pct     (ParamID::ldS, "Env 1 (Amp) Sustain", 0.81f));
    l.add (seconds (ParamID::ldR, "Env 1 (Amp) Release", 0.001f,  10.0f, 0.15f));
    l.add (pct     (ParamID::ldVel, "Env 1 (Amp) Velocity", 0.35f));
    l.add (toggle (ParamID::releaseOn, "Release On", true));

    // ---- FILTRES 1..4 : ON, type, réglages, entrées, série ----------------------------------------
    for (int f = 0; f < plexis::kNumFilters; ++f)
    {
        const String n ("Filter " + String (f + 1) + " ");
        l.add (toggle (fltId (FltParam::On, f), (n + "On").toRawUTF8(), f == 0));
        if (f > 0) l.add (choice (fltId (FltParam::Type, f), (n + "Type").toRawUTF8(), C::filterType, 0));
        else l.add (pct (fltId (FltParam::Drive, 0), "Filter 1 Drive", 0.0f));
        if (f > 0)
        {
            NormalisableRange<float> r (20.0f, 20000.0f);
            r.setSkewForCentre (630.0f);
            l.add (std::make_unique<APF> (ParameterID { fltId (FltParam::Cutoff, f), 1 }, (n + "Cutoff").toRawUTF8(), r, 2000.0f,
                                          AudioParameterFloatAttributes().withStringFromValueFunction (
                                              [] (float v, int) { return v < 1000 ? String (roundToInt (v)) + " Hz" : frNum (v / 1000.0f, 2) + " kHz"; })));
            l.add (pct (fltId (FltParam::Res, f), (n + "Emphasis").toRawUTF8(), 0.20f));
            l.add (pct (fltId (FltParam::Contour, f), (n + "Amount of Contour").toRawUTF8(), 0.0f));
            l.add (pct (fltId (FltParam::KeyTrack, f), (n + "Key Track").toRawUTF8(), 0.0f));
            l.add (pct (fltId (FltParam::Drive, f), (n + "Drive").toRawUTF8(), 0.0f));
        }
        l.add (pct (fltId (FltParam::Level, f), (n + "Level").toRawUTF8(), 1.0f));
        l.add (choice (fltId (FltParam::EnvSrc, f), (n + "Env Source").toRawUTF8(), StringArray { "ENV 1 (AMP)", "ENV 2", "ENV 3", "ENV 4" }, juce::jmin (f + 1, 3)));
        for (int o = 0; o < plexis::kNumOscillators; ++o)
            l.add (toggle (fltId ((FltParam) ((int) FltParam::InOsc1 + o), f), (n + "In Osc " + String (o + 1)).toRawUTF8(), f == 0));
        l.add (toggle (fltId (FltParam::InNoise, f), (n + "In Noise").toRawUTF8(), f == 0));
        l.add (toggle (fltId (FltParam::FromPrev, f), (n + "From Previous Filter").toRawUTF8(), f > 0));
    }

    // ---- ENV 3 -------------------------------------------------------------------
    l.add (seconds (ParamID::e3A, "Env 3 Attack",  0.0005f, 10.0f, 0.01f));
    l.add (seconds (ParamID::e3D, "Env 3 Decay",   0.001f,  10.0f, 0.5f));
    l.add (pct     (ParamID::e3S, "Env 3 Sustain", 0.5f));
    l.add (seconds (ParamID::e3R, "Env 3 Release", 0.001f,  10.0f, 0.3f));
    l.add (pct     (ParamID::e3Vel, "Env 3 Velocity", 0.0f));
    for (int e = 0; e < 1; ++e)
    {
        const String n ("Env " + String (e + 4) + " ");
        l.add (seconds (envXId (e, 0), (n + "Attack").toRawUTF8(),  0.0005f, 10.0f, 0.01f));
        l.add (seconds (envXId (e, 1), (n + "Decay").toRawUTF8(),   0.001f,  10.0f, 0.5f));
        l.add (pct     (envXId (e, 2), (n + "Sustain").toRawUTF8(), 0.5f));
        l.add (seconds (envXId (e, 3), (n + "Release").toRawUTF8(), 0.001f,  10.0f, 0.3f));
        l.add (pct     (envXId (e, 4), (n + "Velocity").toRawUTF8(), 0.0f));
    }

    // ---- MATRICE DE MODULATION : 4 sources × 8 emplacements --------------------
    {
        StringArray destNames { "OFF", "PITCH (ALL)", "F1 CUTOFF", "F1 EMPHASIS", "F2 CUTOFF", "F2 EMPHASIS" };
        for (int o = 0; o < plexis::kNumOscillators; ++o)
        {
            const String n ("OSC " + String (o + 1) + " ");
            destNames.add (n + "PITCH"); destNames.add (n + "LEVEL");
            for (int k = 0; k < plexis::kMaxModTargets; ++k) destNames.add (n + "PARAM " + String (k + 1));
        }
        destNames.add ("F3 CUTOFF"); destNames.add ("F3 EMPHASIS"); destNames.add ("F4 CUTOFF"); destNames.add ("F4 EMPHASIS");
        StringArray srcNames;
        for (int m = 0; m < plexis::kNumModSources; ++m) srcNames.add (plexis::modSourceName (m));
        for (int k = 0; k < plexis::kNumModSlots; ++k)
        {
            const String tag ("Mod " + String (k + 1));
            l.add (choice (modSrcId (k), (tag + " Source").toRawUTF8(), srcNames, 0));
            l.add (choice (modDestId (k), (tag + " Destination").toRawUTF8(), destNames, 0));
            l.add (std::make_unique<APF> (ParameterID { modAmountId (k), 1 }, (tag + " Amount").toRawUTF8(),
                                          NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f,
                                          AudioParameterFloatAttributes().withStringFromValueFunction (
                                              [] (float v, int) { return (v > 0.004f ? String ("+") : String()) + frNum (v * 100.0f, 0) + " %"; })));
        }
        for (int k = 0; k < plexis::kNumMacros; ++k) l.add (pct (macroId (k), ("Macro " + String (k + 1)).toRawUTF8(), 0.0f));
        for (int e = 0; e < 4; ++e) for (int k = 0; k < 3; ++k)
            l.add (std::make_unique<APF> (ParameterID { envCurveId (e, k), 1 }, (String (e == 0 ? "Env 1 (Amp)" : "Env " + String (e + 1)) + " Curve " + "ADR"[k]).toRawUTF8(),
                                          NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f,
                                          AudioParameterFloatAttributes().withStringFromValueFunction (
                                              [] (float v, int) { return (v > 0.004f ? String ("+") : String()) + frNum (v * 100.0f, 0) + " %"; })));
    }

    // ---- VOICES --------------------------------------------------------------
    l.add (choice (ParamID::voiceMode, "Voice Mode (MONO / POLY)", C::voiceMode, 1));
    l.add (toggle (ParamID::legato, "Legato (MONO only)", false));
    l.add (choice (ParamID::polyphony, "Voices (1-12)", C::polyphony, 7));
    l.add (choice (ParamID::unison,    "Unison", C::unison, 0));
    l.add (pct (ParamID::uniDetune, "Unison Detune", 0.18f));
    l.add (pct (ParamID::spread,    "Stereo Spread", 0.55f));
    l.add (pct (ParamID::drift,     "Drift", 0.33f));
    l.add (pct (ParamID::velAmp,    "Velocity -> Amp (mixer level)", 0.54f));
    l.add (toggle (ParamID::autoDamp, "Auto Damp", true));

    // ---- EFFECTS -------------------------------------------------------------
    l.add (toggle (ParamID::distOn, "Distortion On", true));
    l.add (pct (ParamID::distAmt,   "Distortion Amount", 0.26f));
    l.add (pct (ParamID::distTone,  "Distortion Tone", 0.50f));
    l.add (pct (ParamID::distLevel, "Distortion Level", 0.50f));
    l.add (toggle (ParamID::chorus1, "Chorus I", true));
    l.add (toggle (ParamID::chorus2, "Chorus II", false));
    l.add (hertz (ParamID::chorusRate, "Chorus Rate", 0.1f, 8.0f, 0.8f, 0.5f));
    l.add (pct (ParamID::chorusMix, "Chorus Mix", 0.40f));

    // ---- OUTPUT --------------------------------------------------------------
    l.add (std::make_unique<APF> (ParameterID { ParamID::volume, 1 }, "Volume", NormalisableRange<float> (-48.0f, 6.0f, 0.1f), -9.0f,
                                  AudioParameterFloatAttributes().withStringFromValueFunction (
                                      [] (float v, int) { return v <= -47.9f ? String ("-inf") : frNum (v, 1) + " dB"; })));
    l.add (toggle (ParamID::a440, "A-440", false));
    l.add (toggle (ParamID::limiter, "Limiter", true));
    return l;
}

const std::vector<const char*>& allParameterIds()
{
    using namespace ParamID;
    const std::vector<const char*> ids {
        tune, glide, glideOn, modMix, oscMod, osc4Ctrl, bendRange, transpose,
        lfoWave, lfoSync, lfoRate, lfoDelay,
        src1Type, src2Type, src3Type, src4Type,
        srcTable[0], srcTable[1], srcTable[2], srcTable[3], srcPosition[0], srcPosition[1], srcPosition[2], srcPosition[3],
        srcPhase[0], srcPhase[1], srcPhase[2], srcPhase[3], srcSmooth[0], srcSmooth[1], srcSmooth[2], srcSmooth[3],
        srcCharacter[0], srcCharacter[1], srcCharacter[2], srcCharacter[3],
        srcWarpMode[0], srcWarpMode[1], srcWarpMode[2], srcWarpMode[3], srcWarpAmt[0], srcWarpAmt[1], srcWarpAmt[2], srcWarpAmt[3],
        osc1Range, osc2Range, osc3Range, osc4Range, osc1Wave, osc2Wave, osc3Wave, osc4Wave,
        osc1Shape, osc2Shape, osc3Shape, osc4Shape, osc1Level, osc2Level, osc3Level, osc4Level,
        osc1On, osc2On, osc3On, osc4On,
        osc1Freq, osc2Freq, osc3Freq, osc4Freq,
        oscPan[0], oscPan[1], oscPan[2], oscPan[3], oscFine[0], oscFine[1], oscFine[2], oscFine[3], oscRnd[0], oscRnd[1], oscRnd[2], oscRnd[3],
        sync2, ring2, sync3, ring3, osc4Lo, osc4Kbd,
        xmod, lfo2Wave, lfo2Sync, lfo2Rate, lfo2Delay, lfo3Wave, lfo3Sync, lfo3Rate, lfo3Delay, lfo4Wave, lfo4Sync, lfo4Rate, lfo4Delay,
        noiseLevel, noiseOn, noiseColor,
        fbLevel, filterMod,
        fltA, fltD, fltS, fltR, fltVel, ldA, ldD, ldS, ldR, ldVel, releaseOn,
        e3A, e3D, e3S, e3R, e3Vel,
        voiceMode, legato, polyphony, unison, uniDetune, spread, drift, velAmp, autoDamp,
        distOn, distAmt, distTone, distLevel, chorus1, chorus2, chorusRate, chorusMix,
        volume, a440, limiter };
    static const std::vector<const char*> all = [&]
    {
        auto v = ids;
        for (int k = 0; k < plexis::kNumModSlots; ++k) { v.push_back (modSrcId (k)); v.push_back (modDestId (k)); v.push_back (modAmountId (k)); }
        for (int k = 0; k < plexis::kNumMacros; ++k) v.push_back (macroId (k));
        for (int e = 0; e < 4; ++e) for (int k = 0; k < 3; ++k) v.push_back (envCurveId (e, k));
        for (int f = 0; f < plexis::kNumFilters; ++f) for (int k = 0; k < (int) FltParam::Count; ++k)
        {
            const auto kind = (FltParam) k;
            if (f < 2 && k < 7 && kind != FltParam::Type && kind != FltParam::On) { v.push_back (fltId (kind, f)); continue; }
            v.push_back (fltId (kind, f));
        }
        for (int e = 0; e < 1; ++e) for (int k = 0; k < 5; ++k) v.push_back (envXId (e, k));
        return v;
    }();
    return all;
}

void fillSynthParams (const ParamPointers& pp, plexis::SynthParams& sp, double bpm)
{
    using namespace plexis;
    auto i = [&] (const char* id) { return (int) std::lround (pp.get (id)); };
    auto f = [&] (const char* id) { const float v = pp.get (id); return std::isfinite (v) ? v : 0.0f; };
    auto b = [&] (const char* id) { return pp.get (id) > 0.5f; };

    // OSCILLATOR BANK (niveau et ON par rangée : le mélangeur des oscillateurs)
    const char* ranges[]  = { ParamID::osc1Range, ParamID::osc2Range, ParamID::osc3Range, ParamID::osc4Range };
    const char* srcTypes[] = { ParamID::src1Type, ParamID::src2Type, ParamID::src3Type, ParamID::src4Type };
    const char* waves[]   = { ParamID::osc1Wave, ParamID::osc2Wave, ParamID::osc3Wave, ParamID::osc4Wave };
    const char* shapes[]  = { ParamID::osc1Shape, ParamID::osc2Shape, ParamID::osc3Shape, ParamID::osc4Shape };
    const char* levels[]  = { ParamID::osc1Level, ParamID::osc2Level, ParamID::osc3Level, ParamID::osc4Level };
    const char* ons[]     = { ParamID::osc1On, ParamID::osc2On, ParamID::osc3On, ParamID::osc4On };
    for (int o = 0; o < kNumOscillators; ++o)
    {
        sp.osc[o].range = i (ranges[o]);
        sp.osc[o].src.type = (SourceType) juce::jlimit (0, kNumSourceTypes - 1, i (srcTypes[o]));
        if (sp.osc[o].src.type == SourceType::Wavetable)
        {
            auto& q = sp.osc[o].src.p;
            q[WavetableParam::Position]  = f (ParamID::srcPosition[o]);
            q[WavetableParam::Phase]     = f (ParamID::srcPhase[o]);
            q[WavetableParam::Smooth]    = f (ParamID::srcSmooth[o]);
            q[WavetableParam::Character] = (float) i (ParamID::srcCharacter[o]);
            q[WavetableParam::Table]     = (float) i (ParamID::srcTable[o]);
            q[WavetableParam::WarpMode]  = (float) i (ParamID::srcWarpMode[o]);
            q[WavetableParam::WarpAmt]   = f (ParamID::srcWarpAmt[o]);
        }
        else
        {
            sp.osc[o].setWave ((Waveform) i (waves[o]));
            sp.osc[o].setShape (f (shapes[o]));
        }
        sp.osc[o].level = f (levels[o]);
        sp.osc[o].on    = b (ons[o]);
    }
    sp.osc[0].freq = f (ParamID::osc1Freq);      // OSC 1 : 0 par défaut (référence d'accord)
    for (int o = 0; o < kNumOscillators; ++o)
    {
        sp.osc[o].pan = f (ParamID::oscPan[o]); sp.osc[o].fine = f (ParamID::oscFine[o]); sp.osc[o].rndPhase = b (ParamID::oscRnd[o]);
    }
    sp.osc[1].freq = f (ParamID::osc2Freq);
    sp.osc[2].freq = f (ParamID::osc3Freq);
    sp.osc[3].freq = f (ParamID::osc4Freq);
    sp.sync[1] = b (ParamID::sync2); sp.ring[1] = b (ParamID::ring2);
    sp.sync[2] = b (ParamID::sync3); sp.ring[2] = b (ParamID::ring3);
    sp.osc4Lo = b (ParamID::osc4Lo); sp.osc4Kbd = b (ParamID::osc4Kbd);
    sp.xmod = f (ParamID::xmod);

    // CONTROLLERS + LFO 1
    sp.masterTune = f (ParamID::tune);
    sp.glide      = b (ParamID::glideOn) ? f (ParamID::glide) : 0.0f;
    sp.modMix     = f (ParamID::modMix);
    sp.oscMod     = b (ParamID::oscMod);
    sp.osc4Ctrl   = b (ParamID::osc4Ctrl);
    sp.bendRange  = (float) ParamChoices::bendSteps[juce::jlimit (0, 7, i (ParamID::bendRange))];
    sp.transpose  = juce::jlimit (-2, 2, i (ParamID::transpose) - 2);
    sp.lfoWave    = (LfoWave) i (ParamID::lfoWave);
    sp.lfoDelay   = f (ParamID::lfoDelay);
    const int syncIdx = i (ParamID::lfoSync);
    if (syncIdx > 0 && bpm > 0.0) sp.lfoRateHz = (float) ((bpm / 60.0) / ParamChoices::syncBeats (syncIdx));
    else                          sp.lfoRateHz = f (ParamID::lfoRate);
    sp.lfo2Wave  = (LfoWave) i (ParamID::lfo2Wave);
    sp.lfo2Delay = f (ParamID::lfo2Delay);
    const int sync2Idx = i (ParamID::lfo2Sync);
    if (sync2Idx > 0 && bpm > 0.0) sp.lfo2RateHz = (float) ((bpm / 60.0) / ParamChoices::syncBeats (sync2Idx));
    else                           sp.lfo2RateHz = f (ParamID::lfo2Rate);
    {
        const char* w3[] = { ParamID::lfo3Wave, ParamID::lfo4Wave }, *sy[] = { ParamID::lfo3Sync, ParamID::lfo4Sync },
                   *rt[] = { ParamID::lfo3Rate, ParamID::lfo4Rate }, *dl[] = { ParamID::lfo3Delay, ParamID::lfo4Delay };
        for (int k = 0; k < 2; ++k)
        {
            sp.lfoXWave[k] = (LfoWave) i (w3[k]); sp.lfoXDelay[k] = f (dl[k]);
            const int si = i (sy[k]);
            sp.lfoXRateHz[k] = (si > 0 && bpm > 0.0) ? (float) ((bpm / 60.0) / ParamChoices::syncBeats (si)) : f (rt[k]);
        }
    }

    // MIXER (bruit, rétroaction)
    sp.noiseLevel = f (ParamID::noiseLevel); sp.noiseOn = b (ParamID::noiseOn); sp.noiseColor = f (ParamID::noiseColor);

    // MODIFIERS
    sp.filterMod = b (ParamID::filterMod); sp.feedback = f (ParamID::fbLevel);
    sp.filterEnv = { f (ParamID::fltA), f (ParamID::fltD), f (ParamID::fltS), f (ParamID::fltR) };
    sp.loudEnv   = { f (ParamID::ldA),  f (ParamID::ldD),  f (ParamID::ldS),  f (ParamID::ldR) };
    sp.filterVel = f (ParamID::fltVel); sp.loudVel = f (ParamID::ldVel);
    sp.releaseOn = b (ParamID::releaseOn);

    // FILTRES 1..4, ENV 2..4
    for (int fi = 0; fi < kNumFilters; ++fi)
    {
        auto& fs = sp.flt[fi];
        fs.on = b (fltId (FltParam::On, fi));
        fs.type = (FilterType) juce::jlimit (0, 3, i (fltId (FltParam::Type, fi)));
        fs.cutoff = f (fltId (FltParam::Cutoff, fi)); fs.res = f (fltId (FltParam::Res, fi));
        fs.contour = f (fltId (FltParam::Contour, fi)); fs.keyTrack = f (fltId (FltParam::KeyTrack, fi)); fs.drive = f (fltId (FltParam::Drive, fi));
        fs.level = f (fltId (FltParam::Level, fi));
        fs.envSrc = juce::jlimit (0, 3, i (fltId (FltParam::EnvSrc, fi)));
        for (int o = 0; o < kNumOscillators; ++o) fs.inOsc[o] = b (fltId ((FltParam) ((int) FltParam::InOsc1 + o), fi));
        fs.inNoise = b (fltId (FltParam::InNoise, fi));
        fs.fromPrev = fi > 0 && b (fltId (FltParam::FromPrev, fi));
    }
    sp.env3 = { f (ParamID::e3A), f (ParamID::e3D), f (ParamID::e3S), f (ParamID::e3R) };
    sp.env3Vel = f (ParamID::e3Vel);
    for (int e = 0; e < 1; ++e)
    {
        sp.envX[e] = { f (envXId (e, 0)), f (envXId (e, 1)), f (envXId (e, 2)), f (envXId (e, 3)) };
        sp.envXVel[e] = f (envXId (e, 4));
    }

    // MATRICE
    for (int k = 0; k < kNumModSlots; ++k)
    {
        sp.mod.slot[k].src    = juce::jlimit (0, kNumModSources - 1, i (modSrcId (k)));
        sp.mod.slot[k].dest   = juce::jlimit (0, kNumModDest - 1, i (modDestId (k)));
        sp.mod.slot[k].amount = juce::jlimit (-1.0f, 1.0f, f (modAmountId (k)));
    }
    for (int k = 0; k < kNumMacros; ++k) sp.macro[k] = f (macroId (k));
    {
        AdsrSettings* envs[4] = { &sp.loudEnv, &sp.filterEnv, &sp.env3, &sp.envX[0] };
        for (int e = 0; e < 4; ++e) { envs[e]->curveA = f (envCurveId (e, 0)); envs[e]->curveD = f (envCurveId (e, 1)); envs[e]->curveR = f (envCurveId (e, 2)); }
    }

    // VOICES
    sp.voiceMode    = (VoiceMode) i (ParamID::voiceMode);
    sp.legato       = b (ParamID::legato);
    sp.polyphony    = i (ParamID::polyphony) + 1;
    sp.unisonVoices = i (ParamID::unison) + 1;
    sp.unisonDetune = f (ParamID::uniDetune);
    sp.spread       = f (ParamID::spread);
    sp.drift        = f (ParamID::drift);
    sp.velAmp       = f (ParamID::velAmp);
    sp.autoDamp     = b (ParamID::autoDamp);

    // EFFECTS
    sp.distOn = b (ParamID::distOn); sp.distAmount = f (ParamID::distAmt); sp.distTone = f (ParamID::distTone); sp.distLevel = f (ParamID::distLevel);
    sp.chorus1 = b (ParamID::chorus1); sp.chorus2 = b (ParamID::chorus2); sp.chorusRate = f (ParamID::chorusRate); sp.chorusMix = f (ParamID::chorusMix);

    // OUTPUT
    const float vdb = f (ParamID::volume);
    sp.volume  = vdb <= -47.9f ? 0.0f : Decibels::decibelsToGain (vdb);
    sp.a440    = b (ParamID::a440);
    sp.limiter = b (ParamID::limiter);
}
