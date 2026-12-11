// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  SourceTypes.h : registre des types de source, descripteurs de paramètres,
//                  réglages génériques d'une source (type + P1..P8 + bloc de données).
//
//  Une source = un type (enum extensible) + 8 emplacements de paramètres P1..P8 dont le
//  nom, l'étendue, l'unité et l'affichage dépendent du type (descripteurs ci-dessous).
//  L'interface graphique (M6) et la matrice de modulation (M5) se génèrent à partir de ces
//  descripteurs : une cible de modulation = (source n, paramètre k).
//
//  Types : Analog (VA, moteur de Monty) et Wavetable sont les deux de la v1.0. Fm, Sample,
//  Additive et Physical sont RÉSERVÉS (placemarks : aucune interface, aucun rendu).
// =============================================================================
#pragma once
#include "DspCommon.h"
#include "Oscillator.h"
#include <atomic>
#include <cstdio>
#include <cstring>

namespace plexis
{
constexpr int kNumSourceParams = 8;     // P1..P8

// ---- Compteurs de l'architecture (placemarks : v1.0 = 2 filtres / 2 LFO / 3 enveloppes ;
//      les synthés suivants passeront à 4 / 4 / 4). Utilisés par la matrice de modulation (M5). -------------
constexpr int kNumFilters        = 2;
constexpr int kNumLfos           = 2;
constexpr int kNumEnvelopes      = 3;   // AMP (fixe) + ENV 2 + ENV 3
constexpr int kModSlotsVisible   = 4;   // emplacements de modulation visibles par module
constexpr int kModSlotsStored    = 8;   // emplacements stockés (défilement)

enum class SourceType : int { Analog = 0, Wavetable, Fm, Sample, Additive, Physical, NumTypes };
constexpr int kNumSourceTypes = (int) SourceType::NumTypes;

// Routage entre sources (placemark) : une seule valeur active en v1.0.
enum class SourceRouting : int { AllParallel = 0 /*, Pairs, Series, ... (synthés suivants)*/ };

// Cible de modulation : (source n, paramètre k)
struct SourceParamRef { int source = 0; int param = 0; };

// ---- Descripteur de paramètre ------------------------------------------------------
enum class ParamDisplay : int { Linear, Percent, Choice, Semitones, Degrees, Integer };

struct ParamDescriptor
{
    const char*   name;
    float         minValue, maxValue, defaultValue;
    const char*   unit;          // "" si sans objet
    ParamDisplay  display;
    const char*   choices;       // "A|B|C" pour ParamDisplay::Choice, sinon ""
};

// Nombre d'éléments d'une liste "A|B|C"
inline int countChoices (const char* list)
{
    if (list == nullptr || list[0] == '\0') return 0;
    int n = 1;
    for (const char* c = list; *c; ++c) if (*c == '|') ++n;
    return n;
}

// Copie l'élément 'index' d'une liste "A|B|C" dans buf (tronqué si nécessaire)
inline void choiceAt (const char* list, int index, char* buf, int bufSize)
{
    buf[0] = '\0';
    if (list == nullptr || bufSize <= 0) return;
    int idx = 0; const char* start = list;
    for (const char* c = list;; ++c)
    {
        if (*c == '|' || *c == '\0')
        {
            if (idx == index)
            {
                const int len = std::min ((int) (c - start), bufSize - 1);
                std::memcpy (buf, start, (size_t) len); buf[len] = '\0';
                return;
            }
            if (*c == '\0') return;
            ++idx; start = c + 1;
        }
    }
}

// Valeur physique <-> normalisée (0..1, courbe linéaire)
inline float normaliseParam (const ParamDescriptor& d, float value)
{
    const float span = d.maxValue - d.minValue;
    return span > 0.0f ? clampf ((value - d.minValue) / span, 0.0f, 1.0f) : 0.0f;
}
inline float denormaliseParam (const ParamDescriptor& d, float norm)
{
    return d.minValue + clampf (norm, 0.0f, 1.0f) * (d.maxValue - d.minValue);
}

// Texte d'affichage d'une valeur physique selon le descripteur
inline void formatParamValue (const ParamDescriptor& d, float v, char* buf, int bufSize)
{
    switch (d.display)
    {
        case ParamDisplay::Percent:   std::snprintf (buf, (size_t) bufSize, "%d %%", (int) std::lround (v * 100.0f)); break;
        case ParamDisplay::Choice:    choiceAt (d.choices, (int) std::lround (v), buf, bufSize); break;
        case ParamDisplay::Semitones: std::snprintf (buf, (size_t) bufSize, "%+.2f st", (double) v); break;
        case ParamDisplay::Degrees:   std::snprintf (buf, (size_t) bufSize, "%d\xc2\xb0", (int) std::lround (v)); break;
        case ParamDisplay::Integer:   std::snprintf (buf, (size_t) bufSize, "%d", (int) std::lround (v)); break;
        case ParamDisplay::Linear:
        default:
            if (d.unit[0]) std::snprintf (buf, (size_t) bufSize, "%.2f %s", (double) v, d.unit);
            else           std::snprintf (buf, (size_t) bufSize, "%.2f", (double) v);
            break;
    }
}

// ---- Indices de paramètres par type -------------------------------------------------
namespace AnalogParam   { constexpr int Waveform = 0, Shape = 1; }
namespace WavetableParam { constexpr int Position = 0, WarpMode = 1, WarpAmt = 2, Phase = 3, Smooth = 4, Character = 5, Table = 6; }
// Modes de WARP (P2) : 0 = OFF
constexpr int kWarpOff = 0, kWarpBendPlus = 1, kWarpBendMinus = 2, kWarpSync = 3, kWarpPwm = 4, kWarpMirror = 5, kWarpFlip = 6, kNumWarpModes = 7;

// ---- Fiche d'un type de source -------------------------------------------------------
struct SourceTypeInfo
{
    SourceType type;
    const char* name;            // « VIRTUAL ANALOG », « WAVETABLE »...
    const char* shortName;       // « VA », « WT » (étiquette des onglets et du mélangeur)
    bool implemented;            // false = type réservé : aucun rendu (silence)
    bool usesData;               // la source lit un bloc de données (table, échantillon...)
    int  pwmParam;               // paramètre que l'interrupteur PWM de la rangée module (-1 = aucun)
    int  numParams;              // nombre de P1..P8 utilisés
    ParamDescriptor params[kNumSourceParams];
};

inline const SourceTypeInfo& sourceTypeInfo (SourceType t)
{
    static const SourceTypeInfo table[kNumSourceTypes] =
    {
        { SourceType::Analog, "VIRTUAL ANALOG", "VA", true, false, AnalogParam::Shape, 2,
          { { "Waveform", 0.0f, 5.0f, 2.0f, "", ParamDisplay::Choice, "Triangle|Tri-Saw|Saw|Square|Wide Pulse|Narrow Pulse" },
            { "Shape",    0.0f, 1.0f, 0.0f, "", ParamDisplay::Percent, "" } } },

        // Paramètres de la maquette : POSITION, WARP MODE / AMT (M4), PHASE, SMOOTH, SMOOTH | PPG, table.
        { SourceType::Wavetable, "WAVETABLE", "WT", true, true, -1, 7,
          { { "Position",  0.0f, 1.0f,   0.0f, "", ParamDisplay::Percent, "" },
            { "Warp Mode", 0.0f, 6.0f,   0.0f, "", ParamDisplay::Choice,  "Off|Bend +|Bend -|Sync|PWM|Mirror|Flip" },
            { "Warp Amt",  0.0f, 1.0f,   0.0f, "", ParamDisplay::Percent, "" },
            { "Phase",     0.0f, 360.0f, 0.0f, "", ParamDisplay::Degrees, "" },
            { "Smooth",    0.0f, 1.0f,   0.8f, "", ParamDisplay::Percent, "" },
            { "Character", 0.0f, 1.0f,   0.0f, "", ParamDisplay::Choice,  "Smooth|PPG" },
            { "Table",     0.0f, 30.0f,  1.0f, "", ParamDisplay::Integer, "" } } },        // 0..29 usine, 30 = table importée

        { SourceType::Fm,       "FM",       "FM",  false, false, -1, 0, {} },
        { SourceType::Sample,   "SAMPLE",   "SMP", false, true,  -1, 0, {} },
        { SourceType::Additive, "ADDITIVE", "ADD", false, true,  -1, 0, {} },
        { SourceType::Physical, "PHYSICAL", "PHY", false, false, -1, 0, {} },
    };
    const int i = (int) t;
    return table[(i < 0 || i >= kNumSourceTypes) ? 0 : i];
}

// ---- Bloc de données d'une source (table wavetable ; échantillon, spectre... pour les types futurs) ------
// Objet à adresse stable, appartenant au plugin. Le contenu pointé est IMMUABLE ; seul le pointeur
// change, de façon atomique, lorsqu'une nouvelle table est prête (construite hors du fil audio).
struct WaveTable;
struct SourceData
{
    std::atomic<const WaveTable*> wavetable { nullptr };
};

// ---- Réglages génériques d'une source ---------------------------------------------------
struct SourceSettings
{
    SourceType type = SourceType::Analog;
    float p[kNumSourceParams] {};
    const SourceData* data = nullptr;        // non propriétaire ; nul pour une source sans données

    SourceSettings() { resetParams(); }

    // Remet P1..P8 aux valeurs par défaut du type courant
    void resetParams()
    {
        const auto& info = sourceTypeInfo (type);
        for (int k = 0; k < kNumSourceParams; ++k) p[k] = (k < info.numParams) ? info.params[k].defaultValue : 0.0f;
    }
};
} // namespace plexis
