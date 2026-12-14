// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  Presets.h : banque d'usine (valeurs en unités réelles). « Mono Brass » = valeurs par
//  défaut. Les autres partent d'un patch « Init » propre (OSC 1 seul, effets éteints, filtre 2
//  éteint, matrice vide) puis appliquent leurs réglages.
//  Index des choix : voir Parameters.h  (waves : 0 Tri, 1 Tri-Saw, 2 Saw, 3 Square,
//  4 Wide, 5 Narrow ; ranges : 0 LO, 1 32', 2 16', 3 8', 4 4', 5 2' ; voiceMode : 0 MONO,
//  1 POLY ; polyphony / unison : nombre - 1 ; transpose : 0..4 = -2..+2 octaves ;
//  bendRange : index dans 0,1,2,3,5,7,12,24 st ; filtres : 0 Ladder 24, 1 Ladder 12, 2 Band-pass ;
//  warp : 0 OFF 1 BEND+ 2 BEND- 3 SYNC 4 PWM 5 MIRROR 6 FLIP ;
//  tables : 0 SINE>SAW 1 SINE>SQUARE 2 SAW>SQUARE 3 TRI>SAW 4 ODD>EVEN 5 PULSE WIDTH 6 PWM SAW
//  7 VOWELS 8 CHOIR 9 OVERTONE 10 ORGAN 11 TILT 12 LP SWEEP 13 BP SWEEP 14 FORMANT 15-17 FM
//  18 BELL 19 METAL 20 FOLD SINE 21 FOLD TRI 22 TANH 23 BITCRUSH 24 DECIMATE 25 PHASE WARP
//  26 SYNC SAW 27 RING SINE 28 RANDOM SPECTRA 29 PPG ANCHORS).
//  Matrice : sources 0 LFO 1, 1 LFO 2, 2 ENV 2, 3 ENV 3 ; destinations : voir dsp/ModMatrix.h.
// =============================================================================
#pragma once
#include "Parameters.h"
#include <vector>
#include <utility>

struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

namespace PresetBuild
{
    using Values = std::vector<std::pair<const char*, float>>;
    namespace D = plexis;

    // Source VA (n = 1..4) : forme, plage, SHAPE, niveau, FREQUENCY (OSC 2-4), ON
    inline Values osc (int n, int wave, int range, float shape, float level, float freq = 0.0f, bool on = true)
    {
        using namespace ParamID;
        static const char* R[] = { osc1Range, osc2Range, osc3Range, osc4Range };
        static const char* W[] = { osc1Wave, osc2Wave, osc3Wave, osc4Wave };
        static const char* S[] = { osc1Shape, osc2Shape, osc3Shape, osc4Shape };
        static const char* L[] = { osc1Level, osc2Level, osc3Level, osc4Level };
        static const char* O[] = { osc1On, osc2On, osc3On, osc4On };
        static const char* F[] = { nullptr, osc2Freq, osc3Freq, osc4Freq };
        static const char* T[] = { src1Type, src2Type, src3Type, src4Type };
        const int i = n - 1;
        Values v { { T[i], 0.0f }, { R[i], (float) range }, { W[i], (float) wave }, { S[i], shape }, { L[i], level }, { O[i], on ? 1.0f : 0.0f } };
        if (F[i]) v.push_back ({ F[i], freq });
        return v;
    }

    // Source WAVETABLE (n = 1..4) : table, POSITION, niveau, plage, FREQUENCY, SMOOTH, mode et quantité de WARP
    inline Values wt (int n, int table, float pos, float level, int range = 3, float freq = 0.0f, float smooth = 0.8f,
                      int warpMode = 0, float warpAmt = 0.0f, bool ppg = false, float phase = 0.0f)
    {
        using namespace ParamID;
        static const char* F[] = { nullptr, osc2Freq, osc3Freq, osc4Freq };
        static const char* R[] = { osc1Range, osc2Range, osc3Range, osc4Range };
        static const char* L[] = { osc1Level, osc2Level, osc3Level, osc4Level };
        static const char* O[] = { osc1On, osc2On, osc3On, osc4On };
        static const char* T[] = { src1Type, src2Type, src3Type, src4Type };
        const int i = n - 1;
        Values v { { T[i], 1.0f }, { srcTable[i], (float) table }, { srcPosition[i], pos }, { srcSmooth[i], smooth }, { srcPhase[i], phase },
                   { srcCharacter[i], ppg ? 1.0f : 0.0f }, { srcWarpMode[i], (float) warpMode }, { srcWarpAmt[i], warpAmt },
                   { R[i], (float) range }, { L[i], level }, { O[i], 1.0f } };
        if (F[i]) v.push_back ({ F[i], freq });
        return v;
    }

    // Emplacement de matrice : source m (0..3), emplacement k (0..7), destination, quantité -1..+1
    inline Values mod (int m, int k, int dest, float amount)
    {
        // m : 0 LFO 1, 1 LFO 2, 2 ENV 2 (contour de filtre, ex-« ENV 1 »), 3 ENV 3 (ex-« ENV 2 ») -> sources de la matrice v0.9.5
        static constexpr int srcOf[4] = { D::kModSrcLfo1, D::kModSrcLfo2, D::kModSrcEnv2, D::kModSrcEnv3 };
        const int slot = k * 4 + m;          // emplacement à plat (m < 4, k < 4)
        return { { modSrcId (slot), (float) srcOf[m] }, { modDestId (slot), (float) dest }, { modAmountId (slot), amount } };
    }
    inline int dOsc (int osc1based, int k) { return D::modDestOsc (osc1based - 1, k); }   // k : 0 pitch, 1 level, 2.. paramètres
    // paramètres de modulation : VA -> SHAPE = 2 ; WT -> POSITION 2, WARP AMT 3, PHASE 4, SMOOTH 5
    constexpr int kPos = 2, kWarpAmt = 3, kPhaseT = 4, kSmoothT = 5, kShape = 2;

    // Patch « Init » : propre, OSC 1 seul, aucun effet, matrice vide, filtre 2 éteint
    inline Values init()
    {
        using namespace ParamID;
        Values v {
            { sync2, 0 }, { ring2, 0 }, { sync3, 0 }, { ring3, 0 }, { osc4Lo, 0 }, { osc4Kbd, 1 },
            { oscMod, 0 }, { osc4Ctrl, 0 }, { modMix, 0 }, { xmod, 0 },
            { noiseOn, 0 }, { noiseLevel, 0 }, { filterMod, 0 }, { keyTrack, 0 }, { filter1On, 1 }, { drive1, 0 }, { drive2, 0 }, { fbLevel, 0 },
            { filterType, 0 }, { cutoff, 6000 }, { emphasis, 0.15f }, { contourAmt, 0.25f },
            { filter2On, 0 }, { filter2Type, 0 }, { cutoff2, 2000 }, { emphasis2, 0.2f }, { contourAmt2, 0 }, { keyTrack2, 0 },
            { fltA, 0.002f }, { fltD, 0.5f }, { fltS, 0.2f }, { fltR, 0.3f }, { fltVel, 0 },
            { ldA, 0.003f }, { ldD, 0.4f }, { ldS, 0.75f }, { ldR, 0.25f }, { ldVel, 0 },
            { e3A, 0.01f }, { e3D, 0.5f }, { e3S, 0.5f }, { e3R, 0.3f }, { e3Vel, 0 },
            { glideOn, 0 }, { velAmp, 0 }, { drift, 0.25f }, { uniDetune, 0.2f }, { unison, 0 },
            { voiceMode, 1 }, { legato, 0 }, { autoDamp, 1 }, { transpose, 2 }, { polyphony, 7 }, { spread, 0.55f },
            { distOn, 0 }, { chorus1, 0 }, { chorus2, 0 }, { chorusMix, 0.4f },
            { lfoSync, 0 }, { lfoRate, 5.5f }, { lfoWave, 0 }, { lfoDelay, 0.3f },
            { lfo2Sync, 0 }, { lfo2Rate, 0.8f }, { lfo2Wave, 1 }, { lfo2Delay, 0 } };
        for (int k = 0; k < D::kNumModSlots; ++k) { v.push_back ({ modSrcId (k), 0.0f }); v.push_back ({ modDestId (k), 0.0f }); v.push_back ({ modAmountId (k), 0.0f }); }
        for (int k = 0; k < D::kNumMacros; ++k) v.push_back ({ macroId (k), 0.0f });
        for (int e = 0; e < 5; ++e) for (int k = 0; k < 3; ++k) v.push_back ({ envCurveId (e, k), 0.0f });
        for (auto& x : wt (1, 0, 0.0f, 0.8f)) v.push_back (x);          // WOLFY WAVE II : OSC 1 et OSC 2 en wavetable
        for (auto& x : wt (2, 0, 0.0f, 0.0f)) v.push_back (x);
        for (int n = 3; n <= 4; ++n) for (auto& x : osc (n, 2, 3, 0.0f, 0.0f, 0.0f, false)) v.push_back (x);
        return v;
    }

    // Init + modifications (les dernières valeurs l'emportent à l'application)
    inline FactoryPreset make (const char* name, std::initializer_list<Values> parts)
    {
        FactoryPreset p { name, init() };
        for (const auto& part : parts) p.values.insert (p.values.end(), part.begin(), part.end());
        return p;
    }
}

inline const std::vector<FactoryPreset>& getFactoryPresets()
{
    using namespace ParamID;
    using namespace PresetBuild;
    static const std::vector<FactoryPreset> presets {
        { "Mono Brass", {} },   // = valeurs par défaut

        { "Init", init() },

        // ---- Wavetable -------------------------------------------------------------
        make ("Morph Pad", { wt (1, 0, 0.0f, 0.6f), wt (2, 3, 0.2f, 0.5f, 3, 0.1f), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                             mod (1, 0, dOsc (1, kPos), 0.5f), mod (0, 0, dOsc (2, kPos), 0.3f), mod (3, 0, D::kModDestF1Cut, 0.4f),
                             Values { { lfo2Rate, 0.12f }, { lfoRate, 0.2f }, { lfoWave, 1 }, { lfoDelay, 0.0f }, { e3A, 1.2f }, { e3D, 2.0f }, { e3S, 0.5f }, { e3R, 2.0f },
                                      { cutoff, 1800 }, { emphasis, 0.15f }, { contourAmt, 0.0f }, { ldA, 0.9f }, { ldD, 1.0f }, { ldS, 0.9f }, { ldR, 1.8f },
                                      { unison, 2 }, { uniDetune, 0.25f }, { spread, 0.9f }, { chorus1, 1 }, { chorus2, 1 }, { chorusMix, 0.45f } } }),

        make ("Glass Bells", { wt (1, 18, 0.0f, 0.7f, 3), wt (2, 19, 0.3f, 0.35f, 4, 0.0f), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                               mod (2, 0, dOsc (1, kPos), 0.6f), mod (2, 1, dOsc (2, kPos), -0.4f),
                               Values { { cutoff, 12000 }, { contourAmt, 0 }, { ldA, 0.001f }, { ldD, 2.2f }, { ldS, 0.0f }, { ldR, 1.6f }, { ldVel, 0.5f },
                                        { fltD, 1.5f }, { fltS, 0 }, { spread, 0.8f }, { chorus1, 1 }, { chorusMix, 0.3f } } }),

        make ("Vowel Talker", { wt (1, 7, 0.0f, 0.8f), wt (2, 8, 0.0f, 0.4f, 3, 0.07f), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                                mod (0, 0, dOsc (1, kPos), 0.45f), mod (0, 1, dOsc (2, kPos), -0.45f), mod (2, 0, dOsc (1, kPos), 0.2f),
                                Values { { lfoWave, 1 }, { lfoRate, 0.35f }, { lfoDelay, 0.0f }, { cutoff, 4500 }, { contourAmt, 0 }, { ldA, 0.08f }, { ldS, 0.9f }, { ldR, 0.4f },
                                         { chorus1, 1 }, { chorusMix, 0.3f } } }),

        make ("Digital Lead", { wt (1, 20, 0.15f, 0.75f, 3, 0, 0.5f), wt (2, 26, 0.3f, 0.4f, 3, 0.06f, 0.5f), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                                mod (0, 0, dOsc (1, kPos), 0.25f), mod (2, 0, dOsc (1, kPos), 0.5f), mod (0, 1, D::kModDestPitch, 0.03f),
                                Values { { voiceMode, 0 }, { legato, 1 }, { glideOn, 1 }, { glide, 0.07f }, { lfoWave, 0 }, { lfoRate, 5.5f }, { lfoDelay, 0.4f },
                                         { cutoff, 5000 }, { contourAmt, 0.2f }, { fltD, 0.5f }, { fltS, 0.4f }, { ldS, 0.9f }, { distOn, 1 }, { distAmt, 0.2f }, { chorus1, 1 }, { chorusMix, 0.3f } } }),

        make ("Sync Warp Lead", { wt (1, 2, 0.0f, 0.8f, 3, 0, 0.5f, 3, 0.35f), osc (2, 0, 0, 0, 0, 0, false), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                                  mod (2, 0, dOsc (1, kWarpAmt), 0.6f), mod (0, 0, dOsc (1, kWarpAmt), 0.1f),
                                  Values { { voiceMode, 0 }, { legato, 1 }, { glideOn, 1 }, { glide, 0.06f }, { lfoRate, 5.0f }, { lfoDelay, 0.5f }, { cutoff, 7000 }, { contourAmt, 0.1f },
                                           { fltD, 0.4f }, { fltS, 0.3f }, { fltA, 0.002f }, { ldS, 0.9f }, { fltD, 0.5f }, { chorus1, 1 }, { chorusMix, 0.25f } } }),

        make ("PPG Waves", { wt (1, 29, 0.0f, 0.7f, 3, 0, 0.0f, 0, 0, true), wt (2, 28, 0.5f, 0.35f, 4, 0.05f, 0.0f, 0, 0, true), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                             mod (1, 0, dOsc (1, kPos), 0.7f), mod (3, 0, dOsc (2, kPos), 0.5f),
                             Values { { lfo2Wave, 1 }, { lfo2Rate, 0.4f }, { e3A, 0.8f }, { e3D, 1.5f }, { e3S, 0.3f }, { e3R, 1.2f }, { cutoff, 3800 }, { emphasis, 0.2f }, { contourAmt, 0.15f },
                                      { fltA, 0.4f }, { fltD, 1.0f }, { fltS, 0.5f }, { ldA, 0.2f }, { ldS, 0.85f }, { ldR, 1.0f }, { chorus1, 1 }, { chorusMix, 0.4f }, { spread, 0.8f } } }),

        make ("Fold Bass", { wt (1, 21, 0.1f, 0.8f, 2), osc (2, 3, 1, 0.0f, 0.5f), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                             mod (2, 0, dOsc (1, kPos), 0.6f), mod (0, 0, dOsc (1, kPos), 0.2f),
                             Values { { voiceMode, 0 }, { legato, 0 }, { lfoWave, 1 }, { lfoSync, 7 }, { cutoff, 600 }, { emphasis, 0.25f }, { contourAmt, 0.3f },
                                      { fltD, 0.3f }, { fltS, 0.1f }, { ldD, 0.4f }, { ldS, 0.7f }, { ldR, 0.1f }, { glideOn, 1 }, { glide, 0.03f }, { distOn, 1 }, { distAmt, 0.3f } } }),

        make ("Mirror Strings", { wt (1, 4, 0.0f, 0.55f, 3, 0, 0.8f, 5, 0.25f), wt (2, 4, 0.1f, 0.55f, 3, 0.09f, 0.8f, 5, 0.25f), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                                mod (1, 0, dOsc (1, kWarpAmt), 0.4f), mod (1, 1, dOsc (2, kWarpAmt), -0.4f), mod (1, 2, dOsc (1, kPos), 0.25f),
                                Values { { lfo2Rate, 0.3f }, { unison, 2 }, { uniDetune, 0.2f }, { cutoff, 3200 }, { contourAmt, 0.1f }, { fltA, 0.5f }, { ldA, 0.5f }, { ldS, 0.9f }, { ldR, 1.2f },
                                         { spread, 0.9f }, { chorus1, 1 }, { chorusMix, 0.5f } } }),

        // ---- Matrice : démonstrations VA / filtres ----------------------------------
        make ("PWM Strings", { osc (1, 3, 3, 0.0f, 0.55f), osc (2, 3, 3, 0.0f, 0.55f, 0.09f), osc (3, 2, 3, 0.0f, 0.35f, -0.08f), osc (4, 3, 2, 0.0f, 0.0f, 0, false),
                               mod (1, 0, dOsc (1, kShape), 0.6f), mod (1, 1, dOsc (2, kShape), -0.6f),
                               Values { { lfo2Rate, 0.7f }, { unison, 1 }, { uniDetune, 0.22f }, { spread, 0.85f },
                                        { cutoff, 2600 }, { emphasis, 0.1f }, { contourAmt, 0.15f }, { fltA, 0.5f }, { fltD, 1.0f }, { fltS, 0.7f }, { fltR, 1.0f },
                                        { ldA, 0.45f }, { ldD, 0.8f }, { ldS, 0.9f }, { ldR, 1.1f }, { chorus1, 1 }, { chorusMix, 0.5f }, { drift, 0.3f } } }),

        make ("Dual Filter Formant", { osc (1, 2, 3, 0.0f, 0.7f), osc (2, 2, 3, 0.0f, 0.5f, 0.07f), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                                       mod (1, 0, D::kModDestF1Cut, 0.5f), mod (1, 1, D::kModDestF2Cut, -0.5f), mod (0, 0, D::kModDestF2Res, 0.2f),
                                       Values { { filter2On, 1 }, { fltId (FltParam::InOsc1, 1), 1 }, { fltId (FltParam::InOsc2, 1), 1 }, { fltId (FltParam::InOsc3, 1), 1 }, { fltId (FltParam::InOsc4, 1), 1 },
                                                { fltId (FltParam::InNoise, 1), 1 }, { fltId (FltParam::FromPrev, 1), 0 }, { fltId (FltParam::FromPrev, 2), 0 }, { fltId (FltParam::FromPrev, 3), 0 }, { fltId (FltParam::Level, 0), 0.5f }, { fltId (FltParam::Level, 1), 0.5f }, { filterType, 2 }, { filter2Type, 2 }, { cutoff, 700 }, { cutoff2, 2400 },
                                                { emphasis, 0.55f }, { emphasis2, 0.55f }, { contourAmt, 0.0f }, { lfo2Rate, 0.5f }, { lfoRate, 4.0f }, { lfoWave, 0 },
                                                { ldA, 0.1f }, { ldS, 0.9f }, { ldR, 0.5f }, { chorus1, 1 }, { chorusMix, 0.35f } } }),

        make ("Warm Bass", { osc (1, 2, 2, 0.0f, 0.8f), osc (2, 4, 4, 0.0f, 0.5f, 0.0f), osc (3, 3, 1, 0.0f, 0.6f), osc (4, 0, 0, 0, 0, 0, false),
                             Values { { voiceMode, 0 }, { legato, 0 }, { cutoff, 380 }, { emphasis, 0.3f }, { contourAmt, 0.42f },
                                      { fltD, 0.28f }, { fltS, 0.0f }, { ldA, 0.001f }, { ldD, 0.6f }, { ldS, 0.8f }, { ldR, 0.08f }, { glideOn, 1 }, { glide, 0.03f }, { distOn, 1 }, { distAmt, 0.15f } } }),

        make ("Moog Lead", { osc (1, 2, 3, 0.0f, 0.8f), osc (2, 2, 3, 0.0f, 0.8f, 0.08f), osc (3, 3, 2, 0.0f, 0.5f, -0.06f), osc (4, 0, 0, 0, 0, 0, false),
                             Values { { voiceMode, 0 }, { legato, 1 }, { cutoff, 1800 }, { emphasis, 0.35f }, { contourAmt, 0.4f }, { keyTrack, 1 },
                                      { fltD, 0.5f }, { fltS, 0.3f }, { ldS, 0.9f }, { glideOn, 1 }, { glide, 0.12f }, { oscMod, 1 }, { lfoWave, 0 }, { lfoRate, 5.5f }, { lfoDelay, 0.4f }, { chorus1, 1 }, { chorusMix, 0.25f } } }),

        make ("Fat Unison Lead", { osc (1, 2, 3, 0.0f, 0.55f), osc (2, 2, 3, 0.0f, 0.55f, 0.05f), osc (3, 2, 3, 0.0f, 0.45f, -0.05f), osc (4, 3, 4, 0.0f, 0.0f, 0, false),
                                   Values { { voiceMode, 0 }, { legato, 1 }, { unison, 3 }, { uniDetune, 0.35f }, { cutoff, 2400 }, { emphasis, 0.25f }, { contourAmt, 0.3f },
                                            { glideOn, 1 }, { glide, 0.08f }, { oscMod, 1 }, { lfoWave, 0 }, { lfoRate, 5.5f }, { lfoDelay, 0.3f }, { spread, 0.8f }, { distOn, 1 }, { distAmt, 0.3f }, { chorus1, 1 } } }),

        make ("Analog Pad", { osc (1, 2, 3, 0.0f, 0.5f), osc (2, 2, 3, 0.3f, 0.5f, 0.12f), osc (3, 1, 3, 0.0f, 0.4f, -0.1f), osc (4, 3, 2, 0.0f, 0.3f, 0.0f),
                              mod (1, 0, dOsc (2, kShape), 0.4f), mod (1, 1, dOsc (4, kShape), -0.4f),
                              Values { { lfo2Rate, 0.3f }, { unison, 1 }, { uniDetune, 0.2f }, { cutoff, 1100 }, { emphasis, 0.2f }, { contourAmt, 0.25f },
                                       { fltA, 1.2f }, { fltD, 2.0f }, { fltS, 0.5f }, { fltR, 2.0f }, { ldA, 0.8f }, { ldD, 1.0f }, { ldS, 0.9f }, { ldR, 1.8f }, { ldVel, 0.2f },
                                       { spread, 0.9f }, { chorus1, 1 }, { chorus2, 1 }, { chorusMix, 0.4f } } }),

        make ("Sync Sweep", { osc (1, 2, 3, 0.0f, 0.2f), osc (2, 2, 3, 0.0f, 0.6f, 7.0f), osc (3, 3, 3, 0.0f, 0.5f, 0.1f), osc (4, 0, 0, 0, 0, 0, false),
                              mod (2, 0, dOsc (3, kShape), 0.6f), mod (3, 0, dOsc (2, 0), 0.5f),
                              Values { { sync2, 1 }, { sync3, 1 }, { cutoff, 3000 }, { emphasis, 0.2f }, { contourAmt, 0.2f }, { e3A, 0.001f }, { e3D, 0.7f }, { e3S, 0 },
                                       { fltD, 0.6f }, { fltS, 0.3f }, { ldS, 0.85f }, { chorus1, 1 }, { chorusMix, 0.3f } } }),

        make ("X-MOD Bell", { osc (1, 0, 2, 0.0f, 0.0f), osc (2, 0, 4, 0.0f, 0.8f, 0.0f), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                              Values { { xmod, 0.35f }, { cutoff, 9000 }, { contourAmt, 0.0f }, { ldA, 0.001f }, { ldD, 1.8f }, { ldS, 0.0f }, { ldR, 1.4f }, { ldVel, 0.4f }, { spread, 0.7f }, { chorus1, 1 }, { chorusMix, 0.35f } } }),

        make ("X-MOD Growl", { osc (1, 2, 1, 0.0f, 0.0f), osc (2, 2, 2, 0.0f, 0.8f, 0.0f), osc (3, 3, 2, 0.0f, 0.4f, 0.0f), osc (4, 0, 0, 0, 0, 0, false),
                               Values { { voiceMode, 0 }, { legato, 0 }, { xmod, 0.6f }, { cutoff, 700 }, { emphasis, 0.35f }, { contourAmt, 0.4f }, { fltD, 0.3f }, { fltS, 0.1f },
                                        { distOn, 1 }, { distAmt, 0.45f }, { distTone, 0.45f } } }),

        make ("Brass Section", { osc (1, 2, 3, 0.0f, 0.6f), osc (2, 2, 3, 0.0f, 0.6f, 0.15f), osc (3, 2, 3, 0.0f, 0.5f, -0.12f), osc (4, 2, 2, 0.0f, 0.4f, 0.04f),
                                 Values { { cutoff, 650 }, { emphasis, 0.1f }, { contourAmt, 0.45f }, { fltA, 0.06f }, { fltD, 0.6f }, { fltS, 0.45f },
                                          { ldA, 0.04f }, { ldS, 0.85f }, { ldR, 0.25f }, { chorus1, 1 }, { chorusMix, 0.3f } } }),

        make ("Pluck", { osc (1, 5, 3, 0.3f, 0.7f), osc (2, 2, 3, 0.0f, 0.4f, 0.0f), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                         Values { { cutoff, 300 }, { contourAmt, 0.6f }, { fltD, 0.25f }, { fltS, 0.0f }, { ldD, 0.6f }, { ldS, 0.0f }, { ldR, 0.3f }, { ldVel, 0.7f }, { fltVel, 0.5f }, { chorus1, 1 }, { chorusMix, 0.3f } } }),

        make ("Acid Line", { osc (1, 2, 3, 0.0f, 0.8f), osc (2, 0, 0, 0, 0, 0, false), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                             Values { { voiceMode, 0 }, { legato, 1 }, { cutoff, 240 }, { emphasis, 0.82f }, { contourAmt, 0.55f }, { fltD, 0.2f }, { fltS, 0.0f },
                                      { glideOn, 1 }, { glide, 0.06f }, { ldR, 0.05f }, { drift, 0.0f }, { distOn, 1 }, { distAmt, 0.35f } } }),

        make ("Supersaw", { osc (1, 2, 3, 0.0f, 0.5f), osc (2, 2, 3, 0.0f, 0.5f, 0.03f), osc (3, 2, 3, 0.0f, 0.45f, -0.03f), osc (4, 2, 4, 0.0f, 0.3f, 0.0f),
                            Values { { unison, 5 }, { uniDetune, 0.45f }, { cutoff, 9000 }, { emphasis, 0.05f }, { contourAmt, 0.0f }, { spread, 1.0f }, { ldR, 0.5f }, { chorus1, 1 }, { chorusMix, 0.35f }, { polyphony, 5 } } }),

        make ("Wobble", { osc (1, 2, 3, 0.0f, 0.8f), osc (2, 3, 2, 0.2f, 0.7f, 0.0f), osc (3, 0, 0, 0, 0, 0, false), osc (4, 0, 0, 0, 0, 0, false),
                          mod (0, 0, D::kModDestF1Cut, 0.7f),
                          Values { { voiceMode, 0 }, { legato, 0 }, { lfoWave, 1 }, { lfoSync, 7 }, { lfoDelay, 0 }, { cutoff, 350 }, { emphasis, 0.55f }, { contourAmt, 0.1f }, { distOn, 1 }, { distAmt, 0.4f } } }),

        make ("Ensemble", { osc (1, 2, 3, 0.0f, 0.5f), osc (2, 2, 3, 0.0f, 0.5f, 0.1f), osc (3, 1, 4, 0.0f, 0.35f, -0.1f), osc (4, 0, 0, 0, 0, 0, false),
                            Values { { cutoff, 3500 }, { emphasis, 0.1f }, { contourAmt, 0.15f }, { fltA, 0.15f }, { ldA, 0.2f }, { ldS, 0.9f }, { ldR, 0.7f }, { unison, 2 },
                                     { chorus1, 1 }, { chorus2, 1 }, { chorusMix, 0.6f }, { spread, 0.9f } } }),
    };
    return presets;
}
