// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  ModMatrix.h : matrice de modulation par module.
//
//  Sources (une banque de 8 emplacements stockés chacune, 4 visibles dans l'interface) :
//      LFO 1, LFO 2 (bipolaires, -1..+1) ; ENV 2, ENV 3 (unipolaires, 0..1)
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
constexpr int kNumModSources   = 4;      // LFO 1, LFO 2, ENV 2, ENV 3
constexpr int kModSrcLfo1 = 0, kModSrcLfo2 = 1, kModSrcEnv2 = 2, kModSrcEnv3 = 3;
constexpr int kMaxModTargets   = 6;      // paramètres modulables par source (k = 2..7)

constexpr int kModDestOff = 0, kModDestPitch = 1, kModDestF1Cut = 2, kModDestF1Res = 3, kModDestF2Cut = 4, kModDestF2Res = 5;
constexpr int kModDestOscBase = 6, kModDestPerOsc = 8;
constexpr int kNumModDest = kModDestOscBase + kModDestPerOsc * kNumOscillators;   // 38

constexpr int kModPitchSemis = 12;       // PITCH : demi-tons à 100 %
constexpr int kModCutoffOct  = 5;        // CUTOFF : octaves à 100 %

inline constexpr int modDestOsc (int osc, int k) { return kModDestOscBase + kModDestPerOsc * osc + k; }   // k : 0 pitch, 1 level, 2.. paramètres

struct ModSlot { int dest = kModDestOff; float amount = 0.0f; };
struct ModBank { ModSlot slot[kNumModSources][kModSlotsStored]; };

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
    if (dest < kModDestOscBase) return true;
    const int o = (dest - kModDestOscBase) / kModDestPerOsc, k = (dest - kModDestOscBase) % kModDestPerOsc;
    return k < 2 || (k - 2) < sourceModTargets (types[o]).n;
}

// Étendue d'une destination pour une quantité de 100 % (unités physiques de la destination)
inline float modDestSpan (int dest, const SourceType types[kNumOscillators])
{
    if (dest == kModDestPitch) return (float) kModPitchSemis;
    if (dest == kModDestF1Cut || dest == kModDestF2Cut) return (float) kModCutoffOct;
    if (dest < kModDestOscBase) return 1.0f;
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
