// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  WavImport.h : import d'un fichier .wav en table (64 trames × 2048 échantillons). Hors fil audio.
//
//  Règles (documentées dans le README) :
//   Format : RIFF/WAVE, PCM 8 / 16 / 24 / 32 bits ou flottant 32 / 64 bits ; mono ou multicanal
//            (mélange moyen en mono) ; toute fréquence d'échantillonnage (la table est indexée par cycle).
//   Taille de trame :
//     1. chunk « clm » (Serum / Xfer) : « <!>2048 … » -> taille de trame indiquée (puissance de 2, 64..8192) ;
//     2. sinon, fichier de 4096 échantillons ou plus -> trames de 2048 (le reste final < 2048 est ignoré) ;
//     3. sinon (moins de 4096 échantillons) -> UN seul cycle, rééchantillonné à 2048.
//   Chaque trame est ramenée à 2048 échantillons : par FFT (bande limitée, exact) si sa longueur est
//   une puissance de 2, par interpolation cubique périodique sinon.
//   Nombre de trames : N trames sources -> 64 par interpolation linéaire entre trames voisines
//   (N = 1 : 64 copies ; N > 64 : sous-échantillonnage de l'axe des trames).
//   Chaque trame perd sa composante continue ; la table entière est normalisée à une crête de 0,9
//   (la dynamique relative entre trames est conservée).
// =============================================================================
#pragma once
#include "Wavetable.h"
#include <cstdint>
#include <cstring>

namespace plexis
{
struct WavImportResult
{
    bool ok = false;
    std::string error;                 // si !ok
    std::string info;                  // « 12 trames de 2048 -> 64 »
    std::vector<float> frames;         // kWtFrames × kWtFrameSize si ok
    int sourceFrames = 0, sourceFrameSize = 0;
};

namespace wavimport
{
inline uint32_t rd32 (const uint8_t* p) { return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24); }
inline uint16_t rd16 (const uint8_t* p) { return (uint16_t) (p[0] | (p[1] << 8)); }

// Une trame de n échantillons -> kWtFrameSize
inline void resampleFrame (const float* src, int n, float* dst)
{
    if (n == kWtFrameSize) { std::copy (src, src + n, dst); return; }
    if (isPowerOfTwo ((size_t) n))
    {
        std::vector<Cx> sp ((size_t) n), out ((size_t) kWtFrameSize, Cx (0, 0));
        for (int i = 0; i < n; ++i) sp[(size_t) i] = Cx ((double) src[i], 0.0);
        fftInPlace (sp.data(), (size_t) n, false);
        const int hMax = std::min (n, kWtFrameSize) / 2 - 1;
        for (int h = 1; h <= hMax; ++h) { out[(size_t) h] = sp[(size_t) h]; out[(size_t) (kWtFrameSize - h)] = std::conj (sp[(size_t) h]); }
        fftInPlace (out.data(), (size_t) kWtFrameSize, true);
        const double g = 1.0 / (double) n;
        for (int i = 0; i < kWtFrameSize; ++i) dst[i] = (float) (out[(size_t) i].real() * g);
        return;
    }
    for (int i = 0; i < kWtFrameSize; ++i)           // interpolation cubique périodique
    {
        const double x = (double) i * n / kWtFrameSize; const int i1 = (int) x; const double f = x - i1;
        const double y0 = src[(i1 + n - 1) % n], y1 = src[i1 % n], y2 = src[(i1 + 1) % n], y3 = src[(i1 + 2) % n];
        dst[i] = (float) (y1 + 0.5 * f * (y2 - y0 + f * (2 * y0 - 5 * y1 + 4 * y2 - y3 + f * (3 * (y1 - y2) + y3 - y0))));
    }
}
} // namespace wavimport

inline WavImportResult importWavetableFromWav (const uint8_t* d, size_t size)
{
    using namespace wavimport;
    WavImportResult r;
    auto fail = [&] (const char* m) { r.ok = false; r.error = m; return r; };
    if (d == nullptr || size < 44 || std::memcmp (d, "RIFF", 4) != 0 || std::memcmp (d + 8, "WAVE", 4) != 0) return fail ("Fichier .wav invalide (en-tete RIFF/WAVE absent).");

    int fmtTag = 0, channels = 0, bits = 0, clmFrame = 0;
    const uint8_t* data = nullptr; size_t dataBytes = 0;
    for (size_t pos = 12; pos + 8 <= size;)
    {
        const uint8_t* ck = d + pos; size_t len = rd32 (ck + 4);
        const size_t body = pos + 8; if (body + len > size) len = size - body;       // fichier tronqué : on lit ce qui existe
        if (std::memcmp (ck, "fmt ", 4) == 0 && len >= 16)
        {
            fmtTag = rd16 (d + body); channels = rd16 (d + body + 2); bits = rd16 (d + body + 14);
            if (fmtTag == 0xFFFE && len >= 26) fmtTag = rd16 (d + body + 24);       // WAVE_FORMAT_EXTENSIBLE
        }
        else if (std::memcmp (ck, "data", 4) == 0) { data = d + body; dataBytes = len; }
        else if (std::memcmp (ck, "clm ", 4) == 0)
        {
            for (size_t i = 0; i + 4 < len; ++i)
                if (d[body + i] == '<' && d[body + i + 1] == '!' && d[body + i + 2] == '>')
                { int v = 0; for (size_t j = i + 3; j < len && d[body + j] >= '0' && d[body + j] <= '9'; ++j) v = v * 10 + (d[body + j] - '0'); clmFrame = v; break; }
        }
        pos = body + len + (len & 1);
    }
    if (data == nullptr || channels < 1) return fail ("Fichier .wav sans donnees audio.");
    const bool isInt = (fmtTag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32));
    const bool isFlt = (fmtTag == 3 && (bits == 32 || bits == 64));
    if (! isInt && ! isFlt) return fail ("Format .wav non pris en charge (PCM 8/16/24/32 bits ou flottant 32/64 bits).");

    const size_t bytesPer = (size_t) bits / 8, N = dataBytes / (bytesPer * (size_t) channels);
    if (N < 32) return fail ("Fichier .wav trop court.");
    std::vector<float> x (N);
    for (size_t i = 0; i < N; ++i)
    {
        double acc = 0;
        for (int c = 0; c < channels; ++c)
        {
            const uint8_t* p = data + (i * (size_t) channels + (size_t) c) * bytesPer; double v = 0;
            if (isFlt) { if (bits == 32) { float f; std::memcpy (&f, p, 4); v = f; } else { double f; std::memcpy (&f, p, 8); v = f; } }
            else if (bits == 8)  v = ((int) p[0] - 128) / 128.0;
            else if (bits == 16) v = (int16_t) rd16 (p) / 32768.0;
            else if (bits == 24) { int32_t s = (int32_t) ((uint32_t) p[0] << 8 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 24); v = s / 2147483648.0; }
            else                 v = (int32_t) rd32 (p) / 2147483648.0;
            acc += v;
        }
        x[i] = std::isfinite (acc) ? (float) (acc / channels) : 0.0f;
    }

    int S = 0, F = 0;
    if (clmFrame >= 64 && clmFrame <= 8192 && isPowerOfTwo ((size_t) clmFrame) && N >= (size_t) clmFrame) { S = clmFrame; F = (int) (N / (size_t) S); }
    else if (N >= 4096) { S = kWtFrameSize; F = (int) (N / (size_t) S); }
    else { S = (int) N; F = 1; }
    F = std::min (F, 4096);

    std::vector<float> src ((size_t) F * kWtFrameSize);
    for (int f = 0; f < F; ++f) resampleFrame (x.data() + (size_t) f * (size_t) S, S, src.data() + (size_t) f * kWtFrameSize);

    r.frames.assign ((size_t) kWtFrames * kWtFrameSize, 0.0f);
    for (int f = 0; f < kWtFrames; ++f)
    {
        const double pos = (F == 1) ? 0.0 : (double) f * (F - 1) / (kWtFrames - 1);
        const int a = std::min (F - 1, (int) pos); const int b = std::min (F - 1, a + 1); const float t = (float) (pos - a);
        float* dst = r.frames.data() + (size_t) f * kWtFrameSize;
        for (int i = 0; i < kWtFrameSize; ++i) dst[i] = lerp (src[(size_t) a * kWtFrameSize + (size_t) i], src[(size_t) b * kWtFrameSize + (size_t) i], t);
        double mean = 0; for (int i = 0; i < kWtFrameSize; ++i) mean += dst[i];
        mean /= kWtFrameSize; for (int i = 0; i < kWtFrameSize; ++i) dst[i] -= (float) mean;
    }
    double peak = 0; for (float v : r.frames) peak = std::max (peak, (double) std::abs (v));
    if (peak < 1.0e-6) { r.frames.clear(); return fail ("Fichier .wav silencieux."); }
    const float g = (float) (0.9 / peak); for (float& v : r.frames) v *= g;

    r.sourceFrames = F; r.sourceFrameSize = S; r.ok = true;
    r.info = (F == 1) ? "1 cycle de " + std::to_string (S) + " -> 64 trames identiques"
                      : std::to_string (F) + " trames de " + std::to_string (S) + " -> 64";
    return r;
}
} // namespace plexis
