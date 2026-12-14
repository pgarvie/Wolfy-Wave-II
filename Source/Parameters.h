// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  Parameters.h : identifiants, plages et valeurs par défaut de tous les paramètres
//  (automatisables dans le DAW), et conversion vers plexis::SynthParams.
//  Les valeurs par défaut reproduisent le patch « Mono Brass » de la maquette (prise 5).
// =============================================================================
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstring>
#include "dsp/SynthParams.h"

// Chaîne UTF-8 sûre quel que soit l'encodage du fichier source (MSVC)
inline juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

namespace ParamID
{
    // CONTROLLERS
    inline constexpr const char* tune = "tune", *glide = "glide", *glideOn = "glideOn", *modMix = "modMix",
                                 *oscMod = "oscMod", *osc4Ctrl = "osc4Ctrl", *bendRange = "bendRange", *transpose = "transpose";
    // LFO 1
    inline constexpr const char* lfoWave = "lfoWave", *lfoSync = "lfoSync", *lfoRate = "lfoRate", *lfoDelay = "lfoDelay";
    // OSCILLATOR BANK (une rangée par oscillateur)
    inline constexpr const char* osc1Range = "osc1Range", *osc2Range = "osc2Range", *osc3Range = "osc3Range", *osc4Range = "osc4Range";
    // Type de source de chaque rangée (VA / WAVETABLE) — état version 2
    inline constexpr const char* src1Type = "src1Type", *src2Type = "src2Type", *src3Type = "src3Type", *src4Type = "src4Type";
    // Source Wavetable de chaque rangée (livraison A) : table, POSITION, PHASE, SMOOTH, caractère SMOOTH | PPG
    inline constexpr const char* srcTable[4]     = { "src1Table", "src2Table", "src3Table", "src4Table" };
    inline constexpr const char* srcPosition[4]  = { "src1Position", "src2Position", "src3Position", "src4Position" };
    inline constexpr const char* srcPhase[4]     = { "src1Phase", "src2Phase", "src3Phase", "src4Phase" };
    inline constexpr const char* srcSmooth[4]    = { "src1Smooth", "src2Smooth", "src3Smooth", "src4Smooth" };
    inline constexpr const char* srcCharacter[4] = { "src1Character", "src2Character", "src3Character", "src4Character" };
    inline constexpr const char* srcWarpMode[4]  = { "src1WarpMode", "src2WarpMode", "src3WarpMode", "src4WarpMode" };
    inline constexpr const char* srcWarpAmt[4]   = { "src1WarpAmt", "src2WarpAmt", "src3WarpAmt", "src4WarpAmt" };
    inline constexpr const char* osc1Wave = "osc1Wave", *osc2Wave = "osc2Wave", *osc3Wave = "osc3Wave", *osc4Wave = "osc4Wave";
    inline constexpr const char* osc1Shape = "osc1Shape", *osc2Shape = "osc2Shape", *osc3Shape = "osc3Shape", *osc4Shape = "osc4Shape";
    inline constexpr const char* osc1Level = "osc1Level", *osc2Level = "osc2Level", *osc3Level = "osc3Level", *osc4Level = "osc4Level";
    inline constexpr const char* osc1On = "osc1On", *osc2On = "osc2On", *osc3On = "osc3On", *osc4On = "osc4On";
    inline constexpr const char* osc1Freq = "osc1Freq", *osc2Freq = "osc2Freq", *osc3Freq = "osc3Freq", *osc4Freq = "osc4Freq";
    // Contrôles par oscillateur de Wolfy Wave II : PAN, FINE (cents), RND PHASE
    inline constexpr const char* oscPan[4]  = { "osc1Pan", "osc2Pan", "osc3Pan", "osc4Pan" };
    inline constexpr const char* oscFine[4] = { "osc1Fine", "osc2Fine", "osc3Fine", "osc4Fine" };
    inline constexpr const char* oscRnd[4]  = { "osc1Rnd", "osc2Rnd", "osc3Rnd", "osc4Rnd" };
    inline constexpr const char* sync2 = "sync2", *ring2 = "ring2", *sync3 = "sync3", *ring3 = "ring3", *osc4Lo = "osc4Lo", *osc4Kbd = "osc4Kbd";
    // X-MOD
    inline constexpr const char* xmod = "xmod";
    // LFO 2 (livraison D : LFO général, la PWM passe par la matrice)
    inline constexpr const char* lfo2Wave = "lfo2Wave", *lfo2Sync = "lfo2Sync", *lfo2Rate = "lfo2Rate", *lfo2Delay = "lfo2Delay";
    // LFO 3 et LFO 4 (livraison v0.9.5)
    inline constexpr const char* lfo3Wave = "lfo3Wave", *lfo3Sync = "lfo3Sync", *lfo3Rate = "lfo3Rate", *lfo3Delay = "lfo3Delay";
    inline constexpr const char* lfo4Wave = "lfo4Wave", *lfo4Sync = "lfo4Sync", *lfo4Rate = "lfo4Rate", *lfo4Delay = "lfo4Delay";
    // FILTRE 2 + routage (livraison D)
    inline constexpr const char* filter2On = "filter2On", *filter2Type = "filter2Type", *cutoff2 = "cutoff2",
                                 *emphasis2 = "emphasis2", *contourAmt2 = "contourAmt2";
    inline constexpr const char* keyTrack = "keyTrack", *keyTrack2 = "keyTrack2", *filter1On = "filter1On", *drive1 = "drive1", *drive2 = "drive2",
                                 *fbLevel = "fbLevel";
    // ENV 3
    inline constexpr const char* e3A = "e3A", *e3D = "e3D", *e3S = "e3S", *e3R = "e3R", *e3Vel = "e3Vel";
    // MIXER
    inline constexpr const char* noiseLevel = "noiseLevel", *noiseOn = "noiseOn", *noiseColor = "noiseColor";
    // MODIFIERS
    inline constexpr const char* filterType = "filterType", *cutoff = "cutoff", *emphasis = "emphasis", *contourAmt = "contourAmt";
    inline constexpr const char* filterMod = "filterMod";
    inline constexpr const char* fltA = "fltA", *fltD = "fltD", *fltS = "fltS", *fltR = "fltR", *fltVel = "fltVel";
    inline constexpr const char* ldA = "ldA", *ldD = "ldD", *ldS = "ldS", *ldR = "ldR", *ldVel = "ldVel";
    inline constexpr const char* releaseOn = "releaseOn";
    // VOICES
    inline constexpr const char* voiceMode = "voiceMode", *legato = "legato", *polyphony = "polyphony", *unison = "unison", *uniDetune = "uniDetune",
                                 *spread = "spread", *drift = "drift", *velAmp = "velAmp", *autoDamp = "autoDamp";
    // EFFECTS
    inline constexpr const char* distOn = "distOn", *distAmt = "distAmt", *distTone = "distTone", *distLevel = "distLevel";
    inline constexpr const char* chorus1 = "chorus1", *chorus2 = "chorus2", *chorusRate = "chorusRate", *chorusMix = "chorusMix";
    // OUTPUT
    inline constexpr const char* volume = "volume", *a440 = "a440", *limiter = "limiter";
}

namespace ParamChoices
{
    inline const juce::StringArray ranges     { "LO", "32'", "16'", "8'", "4'", "2'" };
    inline const juce::StringArray waves      { "Triangle", "Tri-Saw", "Saw", "Square", "Wide Pulse", "Narrow Pulse", "White Noise", "Pink Noise", "Red Noise", "Violet Noise" };
    inline const juce::StringArray filterType { "LP 24 (Ladder)", "LP 12", "Band-pass", "HP 12" };
    inline const juce::StringArray lfoWaves   { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H", "Random" };
    inline const juce::StringArray lfoSync    { "Off", "4/1", "2/1", "1/1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
    inline const juce::StringArray routing    { "SERIAL", "PARALLEL" };
    inline const juce::StringArray voiceMode  { "MONO", "POLY" };
    inline const juce::StringArray polyphony  { "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12" };
    inline const juce::StringArray unison     { "1", "2", "3", "4", "5", "6", "7" };

    // TRANSPOSE : -2 .. +2 octaves (index 2 = 0)
    inline juce::StringArray transpose() { return { u8 ("\xe2\x88\x92" "2 oct"), u8 ("\xe2\x88\x92" "1 oct"), "0 oct", "+1 oct", "+2 oct" }; }

    // BEND : amplitude de la molette de hauteur (demi-tons)
    inline const int bendSteps[] = { 0, 1, 2, 3, 5, 7, 12, 24 };
    inline juce::StringArray bend()
    {
        juce::StringArray a;
        for (int s : bendSteps) a.add (u8 ("\xc2\xb1") + juce::String (s) + " st");
        return a;
    }

    // durée en noires de chaque division de synchro (index 0 = Off)
    inline double syncBeats (int idx)
    {
        static const double beats[] = { 0.0, 16.0, 8.0, 4.0, 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
        return beats[juce::jlimit (0, 11, idx)];
    }
}

// Identifiants des emplacements de la matrice : « mod<M>d<S> » (destination), « mod<M>a<S> » (quantité)
// Filtres (0..3) : F1/F2 gardent leurs identifiants d'origine, F3/F4 ont les leurs
enum class FltParam { On, Type, Cutoff, Res, Contour, KeyTrack, Drive, Level, EnvSrc, InOsc1, InOsc2, InOsc3, InOsc4, InNoise, FromPrev, Count };
const char* fltId (FltParam kind, int filter);
// ENV 3 / ENV 4 (env = 0, 1) : part = 0 A, 1 D, 2 S, 3 R, 4 VEL
const char* envXId (int env, int part);
// Matrice à plat : emplacement 0..15 = source, destination, quantité
const char* modSrcId (int slot);
const char* modDestId (int slot);
const char* modAmountId (int slot);
const char* macroId (int index);                 // MACRO 1..8 (index 0..7)
// courbes d'enveloppe : env 0 = AMP, 1..4 = ENV 1..4 ; part 0 = A, 1 = D, 2 = R
const char* envCurveId (int env, int part);

// Accès rapide (temps réel, sans allocation) aux valeurs brutes
struct ParamPointers
{
    static constexpr int kMax = 640;
    const char* names[kMax] {};
    std::atomic<float>* p[kMax] {};
    int count = 0;

    void add (juce::AudioProcessorValueTreeState& s, const char* id)
    {
        jassert (count < kMax);
        names[count] = id;
        p[count] = s.getRawParameterValue (id);
        jassert (p[count] != nullptr);
        ++count;
    }
    float get (const char* id) const
    {
        for (int i = 0; i < count; ++i)
            if (names[i] == id || std::strcmp (names[i], id) == 0) return p[i]->load();
        jassertfalse;
        return 0.0f;
    }
};

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
const std::vector<const char*>& allParameterIds();
void fillSynthParams (const ParamPointers& pp, plexis::SynthParams& sp, double bpm);
