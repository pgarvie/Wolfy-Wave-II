// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  Fft.h : FFT complexe radix-2 (taille puissance de 2), hors fil audio uniquement
//  (construction des tables : mipmaps, import). Aucune dépendance JUCE.
// =============================================================================
#pragma once
#include <complex>
#include <vector>
#include <cmath>
#include <cstddef>

namespace plexis
{
using Cx = std::complex<double>;

inline bool isPowerOfTwo (size_t n) { return n >= 2 && (n & (n - 1)) == 0; }

// Transformée en place. inverse = true : exposant positif, SANS division par n.
inline void fftInPlace (Cx* a, size_t n, bool inverse)
{
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * 3.14159265358979323846 / (double) len * (inverse ? 1.0 : -1.0);
        const Cx wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            Cx w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const Cx u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}
} // namespace plexis
