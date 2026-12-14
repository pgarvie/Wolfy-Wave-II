// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  ModMatrix.h : matrice de modulation par module.
//
//  Sources (matrice à plat de 16 emplacements) :
//      LFO 1..4 (bipolaires, -1..+1) ; ENV 1 (AMP)..ENV 4 (unipolaires, 0..1) ; VELOCITY, AFTERTOUCH, MOD WHEEL,
//      PITCH BEND, KEY, MACRO 1..8
//  Chaque emplacement = (destination, quantité bipolaire -100 % .. +100 %).
//  Les effets de plusieurs emplacements sur une même destination s'additionnent.
//
//  Destinations (code entier stable, sauvegardé dans l'état du plugin) :
//      0  OFF
//      1  PITCH (toutes les sources)               ±12 demi-tons à 100 %
//      2  F1 CUTOFF   3  F1 EMPHASIS               ±5 octaves / ±100 %
//      4  F2 CUTOFF   5  F2 EMPHASIS
//      6 + 8 n + k    (source n = 0..3)
//             k = 0  PITCH de la source             ±12 demi-tons
//             k = 1  LEVEL de la source             ±100 % (avant la courbe quadratique du mélangeur)
//             k = 2..7  paramètres modulables du type de la source (SourceTypes.h,
//                       sourceModTargets) : VA = SHAPE ; WT = POSITION, WARP AMT, PHASE, SMOOTH
//                       étendue = (max - min) du descripteur du paramètre
//  Les destinations d'une source dont le type n'a pas le paramètre sont inactives (ignorées).
// =============================================================================
#pragma once
#include <cctype>
#include <cstdio>
#include "SourceTypes.h"

namespace plexis
{
constexpr int kNumModSources   = 21;     // voir kModSrc* ci-dessous
constexpr int kNumModSlots     = 16;     // matrice à plat : chaque emplacement choisit sa source, sa destination, sa quantité
constexpr int kNumMacros       = 8;
constexpr int kModSrcLfo1 = 0, kModSrcLfo2 = 1, kModSrcLfo3 = 2, kModSrcLfo4 = 3;
constexpr int kModSrcEnv1 = 4, kModSrcEnv2 = 5, kModSrcEnv3 = 6, kModSrcEnv4 = 7;   // ENV 1 = AMP (VCA), ENV 2..4 libres
constexpr int kModSrcVelocity = 8, kModSrcAftertouch = 9, kModSrcModWheel = 10, kModSrcPitchBend = 11, kModSrcKey = 12, kModSrcMacro1 = 13;
inline const char* modSourceName (int s)
{
    static const char* n[] = { "LFO 1", "LFO 2", "LFO 3", "LFO 4", "ENV 1 (AMP)", "ENV 2", "ENV 3", "ENV 4",
                               "VELOCITY", "AFTERTOUCH", "MOD WHEEL", "PITCH BEND", "KEY",
                               "MACRO 1", "MACRO 2", "MACRO 3", "MACRO 4", "MACRO 5", "MACRO 6", "MACRO 7", "MACRO 8" };
    return (s >= 0 && s < kNumModSources) ? n[s] : "?";
}
constexpr int kMaxModTargets   = 6;      // paramètres modulables par source (k = 2..7)

constexpr int kModDestOff = 0, kModDestPitch = 1, kModDestF1Cut = 2, kModDestF1Res = 3, kModDestF2Cut = 4, kModDestF2Res = 5;
constexpr int kModDestOscBase = 6, kModDestPerOsc = 8;
constexpr int kModDestFxBase = kModDestOscBase + kModDestPerOsc * kNumOscillators;   // 38 : F3 CUT, F3 RES, F4 CUT, F4 RES
constexpr int kNumModDest = kModDestFxBase + 4;                                       // 42
inline constexpr int modDestFiltCut (int f) { return f < 2 ? kModDestF1Cut + 2 * f : kModDestFxBase + 2 * (f - 2); }
inline constexpr int modDestFiltRes (int f) { return modDestFiltCut (f) + 1; }

constexpr int kModPitchSemis = 12;       // PITCH : demi-tons à 100 %
constexpr int kModCutoffOct  = 5;        // CUTOFF : octaves à 100 %

inline constexpr int modDestOsc (int osc, int k) { return kModDestOscBase + kModDestPerOsc * osc + k; }   // k : 0 pitch, 1 level, 2.. paramètres

struct ModSlot { int src = 0; int dest = kModDestOff; float amount = 0.0f; };
struct ModBank { ModSlot slot[kNumModSlots]; };

// Paramètres modulables d'un type de source : indices dans ses paramètres génériques P1..P8
struct ModTargets { int n = 0; int idx[kMaxModTargets] {}; };
inline ModTargets sourceModTargets (SourceType t)
{
    ModTargets m;
    if (t == SourceType::Analog)    { m.n = 1; m.idx[0] = AnalogParam::Shape; }
    if (t == SourceType::Wavetable) { m.n = 4; m.idx[0] = WavetableParam::Position; m.idx[1] = WavetableParam::WarpAmt;
                                      m.idx[2] = WavetableParam::Phase; m.idx[3] = WavetableParam::Smooth; }
    return m;
}

// La destination a-t-elle un sens pour les types de source actuels ?
inline bool modDestValid (int dest, const SourceType types[kNumOscillators])
{
    if (dest <= kModDestOff || dest >= kNumModDest) return false;
    if (dest < kModDestOscBase || dest >= kModDestFxBase) return true;
    const int o = (dest - kModDestOscBase) / kModDestPerOsc, k = (dest - kModDestOscBase) % kModDestPerOsc;
    return k < 2 || (k - 2) < sourceModTargets (types[o]).n;
}

// Étendue d'une destination pour une quantité de 100 % (unités physiques de la destination)
inline float modDestSpan (int dest, const SourceType types[kNumOscillators])
{
    if (dest == kModDestPitch) return (float) kModPitchSemis;
    for (int f = 0; f < kNumFilters; ++f) if (dest == modDestFiltCut (f)) return (float) kModCutoffOct;
    if (dest < kModDestOscBase || dest >= kModDestFxBase) return 1.0f;
    const int o = (dest - kModDestOscBase) / kModDestPerOsc, k = (dest - kModDestOscBase) % kModDestPerOsc;
    if (k == 0) return (float) kModPitchSemis;
    if (k == 1) return 1.0f;
    const auto& info = sourceTypeInfo (types[o]);
    const int pi = sourceModTargets (types[o]).idx[k - 2];
    return info.params[pi].maxValue - info.params[pi].minValue;
}

// Nom lisible d'une destination (« F1 CUTOFF », « OSC 2 POSITION »...) selon les types de source actuels
inline void modDestName (int dest, const SourceType types[kNumOscillators], char* buf, int size)
{
    static const char* fixed[] = { "OFF", "PITCH (ALL)", "F1 CUTOFF", "F1 EMPHASIS", "F2 CUTOFF", "F2 EMPHASIS" };
    if (dest >= 0 && dest < kModDestOscBase) { std::snprintf (buf, (size_t) size, "%s", fixed[dest]); return; }
    if (dest >= kModDestFxBase && dest < kNumModDest)
    { const int f = 2 + (dest - kModDestFxBase) / 2; std::snprintf (buf, (size_t) size, "F%d %s", f + 1, (dest - kModDestFxBase) % 2 ? "EMPHASIS" : "CUTOFF"); return; }
    if (dest < kModDestOscBase || dest >= kNumModDest) { std::snprintf (buf, (size_t) size, "?"); return; }
    const int o = (dest - kModDestOscBase) / kModDestPerOsc, k = (dest - kModDestOscBase) % kModDestPerOsc;
    if (k == 0) { std::snprintf (buf, (size_t) size, "OSC %d PITCH", o + 1); return; }
    if (k == 1) { std::snprintf (buf, (size_t) size, "OSC %d LEVEL", o + 1); return; }
    const auto mt = sourceModTargets (types[o]);
    if (k - 2 >= mt.n) { std::snprintf (buf, (size_t) size, "OSC %d (-)", o + 1); return; }
    const char* nm = sourceTypeInfo (types[o]).params[mt.idx[k - 2]].name;
    char up[32]; int j = 0; for (; nm[j] && j < 31; ++j) up[j] = (char) std::toupper ((unsigned char) nm[j]); up[j] = 0;
    std::snprintf (buf, (size_t) size, "OSC %d %s", o + 1, up);
}
} // namespace plexis
