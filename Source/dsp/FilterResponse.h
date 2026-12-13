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

// Réseau des 4 filtres (entrée plate : toutes les entrées d'oscillateur à gain 1).
// h[f] = réponse propre du filtre f ; out[f] = réponse de sa sortie (entrées + série) ; retour = somme des feuilles x LEVEL
struct FilterNet
{
    bool on[kNumFilters] {}, fromPrev[kNumFilters] {}, hasIn[kNumFilters] {};
    FilterType type[kNumFilters] {};
    double cut[kNumFilters] {}, res[kNumFilters] {}, level[kNumFilters] {};
};
inline std::complex<double> filterNetResponse (const FilterNet& n, double f, double fs, std::complex<double>* own = nullptr)
{
    using C = std::complex<double>;
    C prev (0.0, 0.0), total (0.0, 0.0);
    for (int k = 0; k < kNumFilters; ++k)
    {
        C in (n.hasIn[k] ? 1.0 : 0.0, 0.0);
        if (k > 0 && n.fromPrev[k]) in += prev;
        const C hf = filterResponse (n.type[k], f, n.cut[k], n.res[k], fs);
        const C h = n.on[k] ? hf : C (1.0, 0.0);
        if (own) own[k] = hf;                       // courbe propre : toujours le filtre réglé, même éteint (le graphe l'atténue)
        const C out = in * h;
        prev = out;
        const bool leaf = (k == kNumFilters - 1) || ! n.fromPrev[k + 1];
        if (leaf) total += out * n.level[k];
    }
    return total;
}
} // namespace plexis
