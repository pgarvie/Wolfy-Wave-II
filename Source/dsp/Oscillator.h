// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  Oscillator.h : oscillateur anti-repliement (PolyBLEP) à forme modulable
//
//  Six formes périodiques (plus quatre bruits : blanc, rose, rouge, violet), comme le sélecteur d'un Model D :
//    Triangle    : SHAPE = repliement (wavefolding) progressif
//    TriSaw      : triangle asymétrique (80 % montée / 20 % descente), SHAPE = repliement
//    Saw         : SHAPE = ajout d'une 2e dent de scie déphasée (vers l'octave sup.)
//    Square      : impulsion 50 %      } SHAPE = modulation de largeur (PWM) :
//    WidePulse   : impulsion large 30 %}   la largeur tend vers 4 % quand SHAPE -> 100 %
//    NarrowPulse : impulsion étroite 12 %}
//  Toutes les formes sont à moyenne nulle (pas de composante continue).
// =============================================================================
#pragma once
#include "DspCommon.h"

namespace plexis
{
// Les quatre derniers « timbres » sont des bruits (sans hauteur), comme dans Reality : ils passent par la même
// chaîne (niveau, filtres, unisson, panoramique) ; chaque instance (rangée × unisson) a son propre tirage.
enum class Waveform : int { Triangle = 0, TriSaw, Saw, Square, WidePulse, NarrowPulse, WhiteNoise, PinkNoise, RedNoise, VioletNoise, NumWaves };

constexpr float kTriSawSkew  = 0.80f;   // position du sommet du tri-scie
constexpr float kWidePulseW  = 0.30f;
constexpr float kNarrowPulseW = 0.12f;
constexpr float kPulseMinW   = 0.04f;   // largeur atteinte à SHAPE = 100 %

class Oscillator
{
public:
    void reset (double startPhase = 0.0) { phase = startPhase - std::floor (startPhase); }
    double getPhase() const { return phase; }

    // Remise à zéro (synchro dure) à une position fractionnaire dans l'échantillon
    void hardSync (double fractionAfterWrap, double incr)
    {
        phase = fractionAfterWrap * incr;
    }

    // Calcule un échantillon et avance la phase.
    // 'wrapped' indique si la phase a bouclé ; 'wrapFrac' = fraction de l'échantillon
    // écoulée après le bouclage (utile pour la synchro dure de l'oscillateur esclave).
    inline float process (Waveform w, float shape, double incr, bool& wrapped, double& wrapFrac)
    {
        const double dt = std::min (incr, 0.5);
        const float  p  = (float) phase;
        float out = 0.0f;

        switch (w)
        {
            case Waveform::Triangle:
                out = fold (skewTriangle (p, 0.5f), shape);
                break;
            case Waveform::TriSaw:
                out = fold (skewTriangle (p, kTriSawSkew), shape);
                break;
            case Waveform::Saw:
            {
                const float s1 = saw (phase, dt);
                double p2 = phase + 0.5; if (p2 >= 1.0) p2 -= 1.0;
                const float s2 = saw (p2, dt);
                out = (s1 + shape * s2) / (1.0f + 0.6f * shape);
                break;
            }
            case Waveform::Square:      out = pulse (0.5f,          shape, dt); break;
            case Waveform::WidePulse:   out = pulse (kWidePulseW,   shape, dt); break;
            case Waveform::NarrowPulse: out = pulse (kNarrowPulseW, shape, dt); break;
            case Waveform::WhiteNoise:  out = noise (0); break;
            case Waveform::PinkNoise:   out = noise (1); break;
            case Waveform::RedNoise:    out = noise (2); break;
            case Waveform::VioletNoise: out = noise (3); break;
            default: break;
        }

        phase += incr;
        wrapped = false;
        if (phase >= 1.0)
        {
            phase -= 1.0;
            wrapped  = true;
            wrapFrac = (incr > 0.0) ? phase / incr : 0.0;
        }
        return out;
    }

private:
    // Bruits de niveau comparable aux formes périodiques (RMS ≈ 0,4)
    //   0 blanc : tirage uniforme            1 rose : filtre de Paul Kellet (-3 dB/octave)
    //   2 rouge : intégrateur à fuite (-6 dB/octave)   3 violet : différence première (+6 dB/octave)
    inline float noise (int kind)
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;                       // xorshift32
        const float w = (float) (int32_t) rng * (1.0f / 2147483648.0f);            // [-1, 1[
        switch (kind)
        {
            case 0:  return 0.7f * w;
            case 1:
            {
                b0 = 0.99886f * b0 + w * 0.0555179f; b1 = 0.99332f * b1 + w * 0.0750759f; b2 = 0.96900f * b2 + w * 0.1538520f;
                b3 = 0.86650f * b3 + w * 0.3104856f;  b4 = 0.55000f * b4 + w * 0.5329522f; b5 = -0.7616f * b5 - w * 0.0168980f;
                const float pink = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f;
                b6 = w * 0.115926f;
                return kPinkOsc * pink;
            }
            case 2:  red = 0.995f * red + kRedIn * w; return clampf (red, -1.0f, 1.0f);
            default: { const float v = (w - wPrev) * kVioletGain; wPrev = w; return v; }
        }
    }
    static constexpr float kPinkOsc = 0.20f, kRedIn = 0.065f, kVioletGain = 0.5f;

    // triangle de sommet 'skew' (0.5 = symétrique), valeurs dans [-1, 1], moyenne nulle
    static inline float skewTriangle (float p, float skew)
    {
        return (p < skew) ? (-1.0f + 2.0f * p / skew) : (1.0f - 2.0f * (p - skew) / (1.0f - skew));
    }

    // repliement triangulaire dans [-1, 1] : shape = 0 -> signal inchangé
    static inline float fold (float tri, float shape)
    {
        float x = tri * (1.0f + 3.0f * shape);
        x = 0.25f * x + 0.25f;
        x = x - std::floor (x);
        return (x < 0.5f) ? (4.0f * x - 1.0f) : (3.0f - 4.0f * x);
    }

    // impulsion = différence de deux dents de scie (moyenne nulle par construction).
    // Les niveaux sont -(2-2w) et +2w ; le gain ≈ (2-2w)^-0.6 (approximation polynomiale,
    // erreur < 5 %) compense en partie la baisse d'énergie des impulsions étroites sans
    // faire exploser la crête.
    inline float pulse (float baseWidth, float shape, double dt) const
    {
        const float pw = baseWidth + (kPulseMinW - baseWidth) * shape;
        double p2 = phase + (1.0 - pw); if (p2 >= 1.0) p2 -= 1.0;
        const float d = 1.0f - 2.0f * pw;                       // 0 (carré) .. 0.92
        const float g = 1.0f - 0.55f * d + 0.18f * d * d;
        return (saw (phase, dt) - saw (p2, dt)) * g;
    }

    static inline float polyBlep (double t, double dt)
    {
        if (t < dt)       { t /= dt;         return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }
    static inline float saw (double p, double dt) { return (float) (2.0 * p - 1.0) - polyBlep (p, dt); }

    double phase = 0.0;
    uint32_t rng = seedFor();
    float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, red = 0, wPrev = 0;
    static uint32_t seedFor() { static uint32_t counter = 0x2545F491u; counter = counter * 1664525u + 1013904223u; return counter | 1u; }
};
} // namespace plexis
