// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  ISource.h : interface d'une source (module interchangeable d'une rangée d'oscillateur).
//
//  Cycle de vie (un objet par voix, par unisson et par oscillateur : l'état est propre à
//  chaque voix, indispensable aux futures sources à excitation — corde, cloche) :
//      prepare (fe)               avant le rendu, hors fil audio
//      noteOn (info)              à chaque déclenchement (vélocité, hauteur, phase de départ)
//      render (io)                rendu par bloc ; aucune allocation
//      noteOff()                  relâchement de la note
//      getParamDescriptors()      descripteurs des paramètres P1..P8 du type
//
//  Entrées par échantillon (tableau) : incrément de phase (modulations de hauteur incluses),
//  paramètres modulés, SYNC (esclave : drapeau + fraction d'échantillon), et — réservé, non
//  exposé — le canal de modulation audio (retard d'un échantillon) pour la future FM.
//  Sorties : échantillons, et pour un maître de SYNC les bouclages de phase.
// =============================================================================
#pragma once
#include "SourceTypes.h"

namespace plexis
{
struct NoteOnInfo
{
    float  velocity   = 1.0f;     // 0..1
    float  pitch      = 60.0f;    // note MIDI (fractionnaire possible)
    double startPhase = 0.0;      // phase de départ (utilisée si resetPhase)
    bool   resetPhase = true;     // false : redéclenchement d'une voix déjà sonnante (phase conservée)
};

struct SourceRenderIO
{
    int n = 0;                                     // nombre d'échantillons

    const double* incr = nullptr;                  // cycles par échantillon (obligatoire)

    // paramètres P1..P8 : constantes sur le bloc, ou tableau par échantillon si params[k] != nullptr
    float         paramConst[kNumSourceParams] {};
    const float*  params[kNumSourceParams] {};
    const SourceData* data = nullptr;

    // SYNC (source esclave) : remise de phase à l'échantillon i si syncIn[i] ≠ 0, à la fraction syncFrac[i]
    const uint8_t* syncIn   = nullptr;
    const double*  syncFrac = nullptr;
    // SYNC (source maître) : bouclage de phase à l'échantillon i, et fraction écoulée après le bouclage
    uint8_t*       wrapOut     = nullptr;
    double*        wrapFracOut = nullptr;

    // Réservé (non exposé) : canal de modulation audio de la voix, retardé d'un échantillon
    const float*  audioMod = nullptr;

    float* out = nullptr;                          // n échantillons dans [-1, 1]

    inline float param (int k, int i) const { return params[k] != nullptr ? params[k][i] : paramConst[k]; }

    // Même bloc, à partir de l'échantillon 'start' (rendu en deux segments)
    SourceRenderIO offsetBy (int start) const
    {
        SourceRenderIO r = *this;
        r.n -= start;
        r.incr += start; r.out += start;
        for (int k = 0; k < kNumSourceParams; ++k) if (r.params[k]) r.params[k] += start;
        if (r.syncIn)      r.syncIn += start;
        if (r.syncFrac)    r.syncFrac += start;
        if (r.wrapOut)     r.wrapOut += start;
        if (r.wrapFracOut) r.wrapFracOut += start;
        if (r.audioMod)    r.audioMod += start;
        return r;
    }
};

class ISource
{
public:
    virtual ~ISource() = default;

    virtual SourceType getType() const = 0;
    virtual void prepare (double sampleRate) = 0;
    virtual void reset (double phase) = 0;                 // remise à zéro de l'état (phase)
    virtual void noteOn (const NoteOnInfo& info) = 0;
    virtual void noteOff() = 0;
    virtual void render (const SourceRenderIO& io) = 0;

    // Descripteurs des paramètres P1..P8 du type (nom, plage, unité, affichage)
    const ParamDescriptor* getParamDescriptors() const { return sourceTypeInfo (getType()).params; }
    int getNumParams() const                           { return sourceTypeInfo (getType()).numParams; }
};
} // namespace plexis
