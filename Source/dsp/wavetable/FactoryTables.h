// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  FactoryTables.h : 30 tables d'usine générées par code (64 trames × 2048 échantillons).
//
//  Chaque table est définie soit par son SPECTRE (coefficients complexes des harmoniques 1..1023,
//  trame par trame), soit par une fonction du TEMPS. Position de la trame x = f / 63 dans [0, 1].
//  Chaque trame est normalisée à une crête de 0,9 (niveau homogène quand POSITION varie).
//  Familles : BASIC (formes classiques), PWM, VOICE (formants), HARM (harmoniques),
//             FILTER (balayages), FM/BELL (cloches), DIGITAL (distorsions numériques), PPG (paliers 8 bits).
// =============================================================================
#pragma once
#include "Wavetable.h"
#include <functional>

namespace plexis
{
constexpr int kNumFactoryTables = 30;

namespace factory
{
constexpr int kH = 1023;
using Spec = std::vector<Cx>;                                   // indices 1..kH utilisés (0 inutilisé)
using SpecFn = std::function<void (double x, Spec& c)>;
using TimeFn = std::function<double (double x, double th)>;     // th = phase dans [0, 1[

struct Def { const char* name; const char* family; SpecFn spec; TimeFn time; };

inline Cx sinC (double a) { return Cx (0.0, -a); }              // a·sin(hθ)
inline Cx cosC (double a) { return Cx (a, 0.0); }               // a·cos(hθ)
inline double mixd (double a, double b, double t) { return a + (b - a) * t; }
inline double tri (double th) { return th < 0.25 ? 4 * th : (th < 0.75 ? 2 - 4 * th : 4 * th - 4); }
inline double sawT (double th) { return 2.0 * th - 1.0; }
inline double gauss (double v, double mu, double sd) { const double z = (v - mu) / sd; return std::exp (-0.5 * z * z); }
inline double det (uint32_t& s) { s = s * 1664525u + 1013904223u; return (double) (s >> 8) / 16777216.0; }   // [0, 1[

// Formants (Hz) des voyelles A E I O U (F1, F2, F3) et gains relatifs
inline void vowel (int v, double& f1, double& f2, double& f3)
{
    static const double F[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 270, 2140, 2950 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
    f1 = F[v][0]; f2 = F[v][1]; f3 = F[v][2];
}
inline void vowelMorph (double x, int order[5], double& f1, double& f2, double& f3)
{
    const double p = x * 4.0; int i = std::min (3, (int) p); const double t = p - i;
    double a1, a2, a3, b1, b2, b3; vowel (order[i], a1, a2, a3); vowel (order[i + 1], b1, b2, b3);
    f1 = mixd (a1, b1, t); f2 = mixd (a2, b2, t); f3 = mixd (a3, b3, t);
}

inline const std::vector<Def>& defs()
{
    static const std::vector<Def> d = []
    {
        std::vector<Def> t;
        auto S = [&] (const char* n, const char* fam, SpecFn f) { t.push_back ({ n, fam, std::move (f), nullptr }); };
        auto T = [&] (const char* n, const char* fam, TimeFn f) { t.push_back ({ n, fam, nullptr, std::move (f) }); };

        // ---------------------------------------------------------------- BASIC
        S ("SINE > SAW", "BASIC", [] (double x, Spec& c) { const double nH = std::exp2 (10.0 * x);
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = sinC (std::clamp (nH - h + 1, 0.0, 1.0) / h); });
        S ("SINE > SQUARE", "BASIC", [] (double x, Spec& c) { const double nH = std::exp2 (10.0 * x);
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = (h & 1) ? sinC (std::clamp (nH - h + 1, 0.0, 1.0) / h) : Cx (0, 0); });
        S ("SAW > SQUARE", "BASIC", [] (double x, Spec& c) {
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = sinC (((h & 1) ? 1.0 : 1.0 - x) / h); });
        S ("TRIANGLE > SAW", "BASIC", [] (double x, Spec& c) {
            for (int h = 1; h <= kH; ++h) { const double triA = (h & 1) ? ((((h - 1) / 2) & 1) ? -1.0 : 1.0) / ((double) h * h) : 0.0;
                c[(size_t) h] = sinC (mixd (triA, 1.0 / h, x)); } });
        S ("ODD > EVEN", "BASIC", [] (double x, Spec& c) {
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = sinC (((h & 1) ? 1.0 - x : x) / h); });

        // ---------------------------------------------------------------- PWM
        S ("PULSE WIDTH", "PWM", [] (double x, Spec& c) { const double w = 0.5 - 0.47 * x;
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = cosC (2.0 * std::sin (kPiD * h * w) / (kPiD * h)); });
        S ("PWM SAW", "PWM", [] (double x, Spec& c) { const double w = 0.5 * x;
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = sinC (1.0 / h) * (Cx (1.0, 0.0) + std::polar (1.0, -2.0 * kPiD * h * w)); });

        // ---------------------------------------------------------------- VOICE
        S ("VOWELS AEIOU", "VOICE", [] (double x, Spec& c) { int o[5] = { 0, 1, 2, 3, 4 }; double f1, f2, f3; vowelMorph (x, o, f1, f2, f3);
            for (int h = 1; h <= kH; ++h) { const double hz = h * 110.0;
                c[(size_t) h] = sinC ((1.0 / std::sqrt ((double) h)) * (1.0 * gauss (hz, f1, 90) + 0.6 * gauss (hz, f2, 140) + 0.35 * gauss (hz, f3, 200) + 0.01)); } });
        S ("CHOIR", "VOICE", [] (double x, Spec& c) { int o[5] = { 4, 3, 0, 1, 2 }; double f1, f2, f3; vowelMorph (x, o, f1, f2, f3);
            for (int h = 1; h <= kH; ++h) { const double hz = h * 220.0;
                c[(size_t) h] = sinC ((1.0 / h) * (1.0 * gauss (hz, f1, 120) + 0.5 * gauss (hz, f2, 180) + 0.3 * gauss (hz, f3, 260) + 0.02)); } });

        // ---------------------------------------------------------------- HARM
        S ("OVERTONE SWEEP", "HARM", [] (double x, Spec& c) { const double mu = 1.0 + x * 31.0;
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = sinC (gauss ((double) h, mu, 0.7) + (h == 1 ? 0.25 : 0.0)); });
        S ("ORGAN", "HARM", [] (double x, Spec& c) {
            static const double B[8][6] = { { 8, 0, 0, 0, 0, 0 }, { 8, 8, 0, 0, 0, 0 }, { 8, 4, 8, 0, 0, 0 }, { 6, 8, 6, 8, 0, 0 },
                                            { 8, 0, 8, 0, 6, 0 }, { 8, 8, 8, 8, 8, 8 }, { 4, 8, 0, 8, 0, 6 }, { 8, 3, 8, 3, 8, 3 } };
            static const int Hn[6] = { 1, 2, 3, 4, 6, 8 };
            const double p = x * 7.0; const int i = std::min (6, (int) p); const double tt = p - i;
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = Cx (0, 0);
            for (int k = 0; k < 6; ++k) c[(size_t) Hn[k]] = sinC (mixd (B[i][k], B[i + 1][k], tt) / 8.0); });
        S ("SPECTRAL TILT", "HARM", [] (double x, Spec& c) {
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = sinC (std::pow ((double) h, -(0.2 + 2.8 * x))); });

        // ---------------------------------------------------------------- FILTER (balayages de saw filtrée)
        S ("LOWPASS SWEEP", "FILTER", [] (double x, Spec& c) { const double r = std::exp2 (1.0 + 7.0 * x);
            for (int h = 1; h <= kH; ++h) { const double u = h / r; c[(size_t) h] = sinC ((1.0 / h) * (1.0 + 2.5 * gauss (u, 1.0, 0.12)) / std::sqrt (1.0 + std::pow (u, 4.0))); } });
        S ("BANDPASS SWEEP", "FILTER", [] (double x, Spec& c) { const double r = std::exp2 (1.0 + 7.0 * x);
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = sinC ((1.0 / h) * (gauss (std::log2 ((double) h), std::log2 (r), 0.35) + 0.02)); });
        S ("FORMANT PEAK", "FILTER", [] (double x, Spec& c) { const double r = 2.0 + 30.0 * x;
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = sinC ((1.0 / std::sqrt ((double) h)) * (gauss ((double) h, r, 1.5 + 0.1 * r) + 0.04)); });

        // ---------------------------------------------------------------- FM / BELL
        T ("FM 1:2", "FM", [] (double x, double th) { return std::sin (2 * kPiD * th + x * 8.0 * std::sin (2 * kPiD * th * 2.0)); });
        T ("FM 1:3", "FM", [] (double x, double th) { return std::sin (2 * kPiD * th + x * 8.0 * std::sin (2 * kPiD * th * 3.0)); });
        T ("FM 2:3", "FM", [] (double x, double th) { return std::sin (2 * kPiD * th * 2.0 + x * 6.0 * std::sin (2 * kPiD * th * 3.0)); });
        S ("BELL", "FM", [] (double x, Spec& c) { static const int P[10] = { 1, 2, 3, 4, 5, 6, 8, 9, 11, 13 };
            for (int h = 1; h <= kH; ++h) c[(size_t) h] = Cx (0, 0);
            for (int k = 0; k < 10; ++k) c[(size_t) P[k]] = sinC (std::pow (1.0 - x * 0.9, k * 0.8) / (1.0 + 0.4 * k)); });
        S ("METAL", "FM", [] (double x, Spec& c) { uint32_t s = 7u;
            for (int h = 1; h <= kH; ++h) { const double r = det (s), keep = (h < 40) ? 1.0 : 0.0;
                c[(size_t) h] = sinC (keep * r * r * (0.3 + x) / std::sqrt ((double) h) * (((h * 7) % 5) < 3 ? 1.0 : 0.15)); } });

        // ---------------------------------------------------------------- DIGITAL
        T ("FOLD SINE", "DIGITAL", [] (double x, double th) { return std::sin ((1.0 + 9.0 * x) * std::sin (2 * kPiD * th)); });
        T ("FOLD TRIANGLE", "DIGITAL", [] (double x, double th) { const double g = (1.0 + 6.0 * x) * tri (th);
            double y = 0.25 * g + 0.25; y -= std::floor (y); return y < 0.5 ? 4 * y - 1 : 3 - 4 * y; });
        T ("TANH DRIVE", "DIGITAL", [] (double x, double th) { return std::tanh ((1.0 + 19.0 * x) * sawT (th)); });
        T ("BITCRUSH", "DIGITAL", [] (double x, double th) { const double lv = std::exp2 (8.0 - 7.0 * x); return std::floor (sawT (th) * lv) / lv; });
        T ("DECIMATE", "DIGITAL", [] (double x, double th) { const double st = std::max (6.0, 256.0 * std::pow (0.04, x)); return std::sin (2 * kPiD * std::floor (th * st) / st) * 0.7 + 0.3 * sawT (std::floor (th * st) / st); });
        T ("PHASE WARP", "DIGITAL", [] (double x, double th) { return std::sin (2 * kPiD * std::pow (th, 1.0 + 3.0 * x)); });
        T ("SYNC SAW", "DIGITAL", [] (double x, double th) { const double p = th * (1.0 + 7.0 * x); return sawT (p - std::floor (p)); });
        T ("RING SINE", "DIGITAL", [] (double x, double th) { return std::sin (2 * kPiD * th) * std::sin (2 * kPiD * th * (1.0 + 11.0 * x)); });

        // ---------------------------------------------------------------- PPG (paliers 8 bits, ancres interpolées)
        S ("RANDOM SPECTRA", "PPG", [] (double x, Spec& c) { const double p = x * 7.0; const int i = std::min (6, (int) p); const double tt = p - i;
            for (int h = 1; h <= kH; ++h) { double a[2];
                for (int k = 0; k < 2; ++k) { uint32_t s = (uint32_t) ((i + k) * 7919 + h * 104729 + 11); det (s); det (s); a[k] = (h <= 48) ? det (s) / std::pow ((double) h, 0.6) : 0.0; }
                c[(size_t) h] = sinC (mixd (a[0], a[1], tt)); } });
        T ("PPG ANCHORS", "PPG", [] (double x, double th) { const double p = x * 7.0; const int i = std::min (6, (int) p); const double tt = p - i;
            auto wave = [&] (int k) { const int step = (int) (th * 128.0); uint32_t s = (uint32_t) (k * 2654435761u + 99); double v = 0;
                for (int n = 0; n <= step; ++n)
                    v = 0.55 * v + 0.9 * (det (s) * 2.0 - 1.0);
                return std::round (v * 127.0) / 127.0; };   // 128 pas, 8 bits
            return mixd (wave (i), wave (i + 1), tt); });
        return t;
    }();
    return d;
}
} // namespace factory

inline const char* factoryTableName (int i)   { return factory::defs()[(size_t) std::clamp (i, 0, kNumFactoryTables - 1)].name; }
inline const char* factoryTableFamily (int i) { return factory::defs()[(size_t) std::clamp (i, 0, kNumFactoryTables - 1)].family; }

// Trames (kWtFrames × kWtFrameSize) de la table d'usine i
inline std::vector<float> generateFactoryFrames (int index)
{
    const auto& d = factory::defs()[(size_t) std::clamp (index, 0, kNumFactoryTables - 1)];
    std::vector<float> out ((size_t) kWtFrames * kWtFrameSize);
    factory::Spec c ((size_t) factory::kH + 1);
    std::vector<Cx> y (kWtFrameSize);
    for (int f = 0; f < kWtFrames; ++f)
    {
        const double x = (double) f / (double) (kWtFrames - 1);
        float* fr = out.data() + (size_t) f * kWtFrameSize;
        if (d.spec)
        {
            d.spec (x, c);
            std::fill (y.begin(), y.end(), Cx (0, 0));
            for (int h = 1; h <= factory::kH; ++h) { y[(size_t) h] = c[(size_t) h] * (double) (kWtFrameSize / 2); y[(size_t) (kWtFrameSize - h)] = std::conj (y[(size_t) h]); }
            fftInPlace (y.data(), kWtFrameSize, true);
            for (int i = 0; i < kWtFrameSize; ++i) fr[i] = (float) (y[(size_t) i].real() / (double) kWtFrameSize);
        }
        else
            for (int i = 0; i < kWtFrameSize; ++i) fr[i] = (float) d.time (x, (double) i / kWtFrameSize);

        double mean = 0, peak = 0;
        for (int i = 0; i < kWtFrameSize; ++i) mean += fr[i];
        mean /= kWtFrameSize;
        for (int i = 0; i < kWtFrameSize; ++i) { fr[i] -= (float) mean; peak = std::max (peak, (double) std::abs (fr[i])); }
        const float g = peak > 1.0e-9 ? (float) (0.9 / peak) : 0.0f;
        for (int i = 0; i < kWtFrameSize; ++i) fr[i] *= g;
    }
    return out;
}
} // namespace plexis
