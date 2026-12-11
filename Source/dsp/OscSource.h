// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  OscSource.h : emplacement de source d'une rangée d'oscillateur (voix × unisson × rangée).
//
//  Il contient une instance de chaque type de source implémenté — pré-allouées, aucune
//  allocation sur le fil audio — et délègue à celle que choisit SourceSettings::type.
//  Un type réservé (non implémenté) ne produit que du silence.
//  Pour ajouter un type : un membre, un cas dans active(), et l'entrée
//  « implemented = true » du registre (SourceTypes.h). La voix n'a pas à changer.
// =============================================================================
#pragma once
#include "AnalogSource.h"
#include "WavetableSource.h"

namespace plexis
{
class OscSource
{
public:
    void prepare (double sampleRate) { sr = sampleRate; analog.prepare (sampleRate); wavetable.prepare (sampleRate); }

    // Choix du type (appelé à chaque bloc ; ne fait rien si le type est inchangé)
    void select (SourceType t)
    {
        if (t == type) return;
        type = t;
        if (ISource* s = active()) s->reset (0.0);
    }

    void noteOn (const NoteOnInfo& info) { if (ISource* s = active()) s->noteOn (info); }
    void noteOff()                       { if (ISource* s = active()) s->noteOff(); }

    void render (const SourceRenderIO& io)
    {
        if (ISource* s = active()) s->render (io);
        else std::fill (io.out, io.out + io.n, 0.0f);     // type réservé : silence
    }

    SourceType getType() const { return type; }

private:
    ISource* active()
    {
        if (type == SourceType::Analog)    return &analog;
        if (type == SourceType::Wavetable) return &wavetable;
        return nullptr;          // Fm, Sample, Additive, Physical : réservés
    }

    double sr = 44100.0;
    SourceType type = SourceType::Analog;
    AnalogSource analog;
    WavetableSource wavetable;
};
} // namespace plexis
