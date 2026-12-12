// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  SynthParams.h : instantané des réglages, en unités physiques, lu par le moteur.
//  Le processeur JUCE remplit cette structure une fois par bloc audio.
// =============================================================================
#pragma once
#include "DspCommon.h"
#include "Oscillator.h"
#include "SourceTypes.h"
#include "Filters.h"
#include "Envelope.h"
#include "Lfo.h"
#include "ModMatrix.h"

namespace plexis
{
// MONO / POLY ; en MONO, l'interrupteur LEGATO choisit entre redéclenchement et legato.
enum class VoiceMode : int { Mono = 0, Poly };

// Sélecteur RANGE (identique pour les 4 oscillateurs) : LO, 32', 16', 8', 4', 2'
constexpr int kNumRanges = 6;
constexpr int kRange8    = 3;
constexpr float kLoRangeSemitones = -84.0f;   // LO : 7 octaves sous 8' (plage sub-audio / LFO)

// Décalage de hauteur de la plage, en demi-tons, par rapport à 8'
inline float rangeSemitones (int idx)
{
    static const float st[kNumRanges] = { kLoRangeSemitones, -24.0f, -12.0f, 0.0f, 12.0f, 24.0f };
    return st[idx < 0 ? 0 : (idx >= kNumRanges ? kNumRanges - 1 : idx)];
}

struct OscSettings
{
    // Source générique : type + P1..P8 (+ bloc de données). Pour une source Analog : P1 = forme d'onde, P2 = SHAPE.
    SourceSettings src;
    int      range = kRange8;   // 0..5 (LO, 32', 16', 8', 4', 2')
    float    freq  = 0.0f;      // demi-tons, ±7 (OSC 2-4 ; OSC 1 = référence d'accord)
    float    level = 0.8f;      // 0..1 (potentiomètre du mélangeur, courbe quadratique)
    bool     on    = true;      // interrupteur ON de la rangée
    float    pan   = 0.0f;      // -1..+1 : panoramique de la rangée (0 = centre, gain exactement neutre)
    float    fine  = 0.0f;      // cents, ±100 (s'ajoute à freq)
    bool     rndPhase = true;   // true = phases de départ aléatoires (comportement d'origine) ; false = phase 0 à chaque note

    // Accès commodes pour une source Analog (VA)
    Waveform wave() const              { return (Waveform) (int) std::lround (src.p[AnalogParam::Waveform]); }
    void     setWave (Waveform w)      { src.p[AnalogParam::Waveform] = (float) (int) w; }
    float    shape() const             { return src.p[AnalogParam::Shape]; }
    void     setShape (float s)        { src.p[AnalogParam::Shape] = s; }
};

struct SynthParams
{
    // ---- OSCILLATOR BANK -----------------------------------------------------
    OscSettings osc[kNumOscillators];
    // SYNC et RING : maître = OSC 1. Seuls les indices 1 (OSC 2) et 2 (OSC 3) sont utilisés.
    bool     sync[kNumOscillators] {};
    bool     ring[kNumOscillators] {};
    bool     osc4Lo   = false;             // OSC 4 : force la plage LO (raccourci)
    bool     osc4Kbd  = true;              // OSC 4 suit le clavier (sinon hauteur fixe = do central)

    // X-MOD : FM linéaire de OSC 2 par OSC 1 (OSC 1 → OSC 2 seulement)
    float     xmod         = 0.0f;         // 0..1

    // ---- CONTROLLERS ---------------------------------------------------------
    float masterTune = 0.0f;               // cents (-100..+100)
    float glide      = 0.0f;               // secondes (déjà nul si l'interrupteur GLIDE est éteint)
    float modMix     = 0.0f;               // 0 = OSC 4 / LFO 1, 1 = bruit (bus de modulation)
    bool  oscMod     = false;              // le bus de modulation attaque la hauteur des oscillateurs
    bool  osc4Ctrl   = false;              // OSC 4 devient la source périodique (à la place du LFO 1)
    float bendRange  = 2.0f;               // demi-tons (molette de hauteur)
    int   transpose  = 0;                  // octaves, -2..+2 (décale le clavier)
    LfoWave lfoWave   = LfoWave::Triangle;
    float   lfoRateHz = 4.0f;              // fréquence effective (après synchro tempo)
    float   lfoDelay  = 0.0f;              // secondes
    // LFO 2 : LFO général (la modulation de SHAPE / PWM passe par la matrice)
    LfoWave lfo2Wave   = LfoWave::Triangle;
    float   lfo2RateHz = 0.8f;             // fréquence effective (après synchro tempo)
    float   lfo2Delay  = 0.0f;

    // ---- MIXER ---------------------------------------------------------------
    float noiseLevel  = 0.0f;              // 0..1
    float noiseColor  = 0.0f;              // 0 = blanc, 1 = rose
    bool  noiseOn     = true;
    // (pas de rétroaction dans le mélangeur : retirée pour toute la lignée)

    // ---- MODIFIERS -----------------------------------------------------------
    FilterType filterType    = FilterType::LP24;
    float      cutoff        = 8000.0f;    // Hz
    float      resonance     = 0.0f;       // 0..1 (EMPHASIS, ≈1 = auto-oscillation)
    float      contourAmount = 0.0f;       // 0..1 -> 0..8 octaves (AMOUNT OF CONTOUR)
    float      keyTrack      = 0.0f;       // KEY TRACK 0..1 : suivi de clavier continu (1 = 1 octave de coupure par octave)
    bool       filter1On     = true;       // FILTER 1 ON (éteint : le filtre 1 est contourné)
    float      drive1        = 0.0f;       // DRIVE 0..1 : saturation à l'entrée du filtre 1
    float      drive2        = 0.0f;       // idem filtre 2
    float      balance       = 0.0f;       // BALANCE F1/F2 -1..+1 (PARALLÈLE seulement ; 0 = moitié-moitié)
    float      feedback      = 0.0f;       // FILTER FEEDBACK 0..1 : sortie (après VCA) -> entrée du filtre 1
    bool       filterMod     = false;      // le bus de modulation attaque la coupure du filtre
    // FILTRE 2 (désactivé par défaut) : mêmes réglages que le filtre 1 ci-dessus ;
    // routage SÉRIE (F1 -> F2) ou PARALLÈLE (moyenne de F1 et F2)
    bool       filter2On = false;
    bool       filterSerial = true;
    FilterType filter2Type    = FilterType::LP24;
    float      cutoff2        = 8000.0f;
    float      resonance2     = 0.0f;
    float      contourAmount2 = 0.0f;      // ENV 2 -> coupure du filtre 2
    float      keyTrack2      = 0.0f;      // KEY TRACK du filtre 2
    AdsrSettings filterEnv, loudEnv;       // ENV 2 (contour de filtre par défaut) / AMP (enveloppe de volume, fixe)
    float filterVel = 0.0f, loudVel = 0.0f;
    AdsrSettings env3;                     // ENV 3 : enveloppe générale (matrice de modulation)
    float env3Vel = 0.0f;
    bool  releaseOn = true;                // interrupteur RELEASE (éteint : relâchement quasi nul)

    // ---- MATRICE DE MODULATION (LFO 1, LFO 2, ENV 2, ENV 3) ------------------------
    ModBank mod;

    // ---- VOICES --------------------------------------------------------------
    VoiceMode voiceMode = VoiceMode::Poly;
    bool  legato       = false;            // MONO seulement : true = legato, false = redéclenchement
    int   polyphony    = 8;                // 1..12 (mode POLY)
    int   unisonVoices = 1;                // 1..7
    float unisonDetune = 0.2f;             // 0..1
    float spread       = 0.5f;             // largeur stéréo 0..1
    float drift        = 0.0f;             // 0..1 (dérive analogique : 0 = accord parfaitement stable)
    float velAmp       = 0.0f;             // sensibilité de la vélocité au niveau du mélangeur
    bool  autoDamp     = true;             // voix volée / redéclenchée : amortie en 4 ms avant la nouvelle note

    // ---- EFFECTS -------------------------------------------------------------
    bool  distOn    = false;
    float distAmount = 0.0f;               // DIST 0..1
    float distTone   = 0.5f;               // TONE 0..1
    float distLevel  = 0.5f;               // LEVEL 0..1 (0,5 = gain unitaire, +12 dB à fond)
    bool  chorus1   = false;               // CHORUS I
    bool  chorus2   = false;               // CHORUS II (les deux = I+II)
    float chorusRate = 0.5f;               // Hz (mode I ; II et I+II en sont des multiples)
    float chorusMix  = 0.5f;               // 0..1

    // ---- OUTPUT --------------------------------------------------------------
    float volume  = 0.5f;                  // gain linéaire
    bool  a440    = false;                 // tonalité de référence 440 Hz
    bool  limiter = true;
};
} // namespace plexis
