// =============================================================================
//  PLEXIS Labs — Wolfy Wave II
//  FilterResponse.h : réponse en fréquence théorique (petit signal) des filtres de Filters.h
//    Sert au graphe de la page FILTERS ; validée par les tests contre la mesure du vrai filtre.
//    Le filtre numérique ZDF (TPT) est la transformée bilinéaire exacte du prototype analogique,
//    avec la coupure pré-déformée : Omega = tan(pi f / fs) / tan(pi fc / fs).
//    Ne tient pas compte des saturations (DRIVE, tanh), ni de la modulation, ni du FEEDBACK.
// =============================================================================
#pragma once
#include <complex>
#include "Filters.h"

namespace plexis
{
inline std::complex<double> filterResponse (FilterType t, double f, double fc, double res, double fs)
{
    using C = std::complex<double>;
    const double kPiD = 3.14159265358979323846;
    fc = std::min (std::max (fc, 10.0), 0.45 * fs);
    f  = std::min (std::max (f, 1.0), 0.4999 * fs);
    const double om = std::tan (kPiD * f / fs) / std::tan (kPiD * fc / fs);
    const C jo (0.0, om);
    switch (t)
    {
        case FilterType::LP24:
        {
            const double k = 4.1 * std::min (std::max (res, 0.0), 1.0);
            const C h1 = 1.0 / (1.0 + jo), h4 = h1 * h1 * h1 * h1;
            return (1.0 + 0.5 * k) * h4 / (1.0 + k * h4);
        }
        default:
        {
            const double kd = 2.0 - 1.97 * std::min (std::max (res, 0.0), 1.0);
            const C den = 1.0 - om * om + jo * kd;
            if (t == FilterType::BP)   return jo * kd / den;
            if (t == FilterType::HP12) return (om * om) / den;
            return 1.0 / den;                                   // LP12
        }
    }
}

// Réponse du couple F1 / F2 selon le routage (série ou parallèle + BALANCE) ; on1/on2 : filtres actifs
inline double filterChainDb (bool on1, FilterType t1, double fc1, double res1, bool on2, FilterType t2, double fc2, double res2,
                             bool serial, double balance, double f, double fs)
{
    std::complex<double> h1 (1.0, 0.0), h2 (1.0, 0.0);
    if (on1) h1 = filterResponse (t1, f, fc1, res1, fs);
    std::complex<double> h;
    if (! on2) h = h1;
    else
    {
        h2 = filterResponse (t2, f, fc2, res2, fs);
        if (serial) h = h1 * h2;
        else
        {
            const double t = 0.5 + 0.5 * std::min (std::max (balance, -1.0), 1.0);
            h = (1.0 - t) * h1 + t * (on1 ? h2 : h2);
        }
    }
    return 20.0 * std::log10 (std::max (std::abs (h), 1.0e-6));
}
} // namespace plexis
