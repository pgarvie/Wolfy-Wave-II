// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  Wavetable.h : table d'ondes (64 trames × 2048 échantillons) et ses mipmaps limités en bande.
//
//  Chaque trame est analysée par FFT, puis resynthétisée à 11 niveaux de plus en plus
//  pauvres en harmoniques (aucun repliement lorsque la source monte en fréquence) :
//      niveau k   :   0     1    2    3    4     5    6    7    8   9   10
//      harmoniques: 1023  512  256  128   64    32   16    8    4   2    1
//      longueur   : 2048  2048 2048 2048 1024  512  256  128   64  32   16
//  La composante continue est supprimée. Une table est immuable une fois construite
//  (le fil audio ne fait que la lire) ; elle se construit hors du fil audio.
// =============================================================================
#pragma once
#include "Fft.h"
#include "../DspCommon.h"
#include <memory>
#include <string>

namespace plexis
{
constexpr int kWtFrames    = 64;
constexpr int kWtFrameSize = 2048;
constexpr int kWtNumMips   = 11;
constexpr int kWtMipLen[kWtNumMips]  = { 2048, 2048, 2048, 2048, 1024, 512, 256, 128, 64, 32, 16 };
constexpr int kWtMipHarm[kWtNumMips] = { 1023, 512, 256, 128, 64, 32, 16, 8, 4, 2, 1 };

struct WaveTable
{
    std::string name;
    std::vector<float> mip[kWtNumMips];       // mip[k] : kWtFrames × kWtMipLen[k] échantillons

    const float* frame (int level, int f) const { return mip[level].data() + (size_t) f * (size_t) kWtMipLen[level]; }

    // Niveau le plus riche dont toutes les harmoniques restent sous Nyquist pour un incrément de phase donné
    static inline int levelForIncrement (double incr)
    {
        const double maxHarm = 0.5 / std::max (incr, 1.0e-9);
        for (int k = 0; k < kWtNumMips; ++k) if ((double) kWtMipHarm[k] <= maxHarm) return k;
        return kWtNumMips - 1;
    }
};

// frames : kWtFrames × kWtFrameSize échantillons (domaine temporel). Retourne nullptr si la taille est incorrecte.
inline std::shared_ptr<const WaveTable> buildWaveTable (const std::string& name, const std::vector<float>& frames)
{
    if (frames.size() != (size_t) kWtFrames * kWtFrameSize) return nullptr;
    auto t = std::make_shared<WaveTable>();
    t->name = name;
    for (int k = 0; k < kWtNumMips; ++k) t->mip[k].assign ((size_t) kWtFrames * (size_t) kWtMipLen[k], 0.0f);

    std::vector<Cx> spec (kWtFrameSize), buf;
    for (int f = 0; f < kWtFrames; ++f)
    {
        for (int i = 0; i < kWtFrameSize; ++i) spec[(size_t) i] = Cx ((double) frames[(size_t) f * kWtFrameSize + (size_t) i], 0.0);
        fftInPlace (spec.data(), kWtFrameSize, false);
        for (int k = 0; k < kWtNumMips; ++k)
        {
            const int n = kWtMipLen[k], H = kWtMipHarm[k];
            buf.assign ((size_t) n, Cx (0.0, 0.0));
            for (int h = 1; h <= H; ++h) { buf[(size_t) h] = spec[(size_t) h]; buf[(size_t) (n - h)] = std::conj (spec[(size_t) h]); }
            fftInPlace (buf.data(), (size_t) n, true);
            float* dst = t->mip[k].data() + (size_t) f * (size_t) n;
            for (int i = 0; i < n; ++i) dst[i] = (float) (buf[(size_t) i].real() / (double) kWtFrameSize);
        }
    }
    return t;
}
} // namespace plexis
