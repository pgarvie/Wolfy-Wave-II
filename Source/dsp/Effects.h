// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  Effects.h : DISTORTION (DIST, TONE, LEVEL, ON) et CHORUS I / II (RATE, MIX).
//  C++ pur, stéréo. La distorsion tourne dans le domaine suréchantillonné ×2 du
//  moteur (avant le décimateur) pour limiter le repliement ; le chorus tourne à la
//  fréquence de l'hôte.
// =============================================================================
#pragma once
#include "DspCommon.h"
#include <vector>

namespace plexis
{
// ---- DISTORTION : gain -> saturation douce (tanh) -> filtre TONE -> LEVEL ---------------
class Distortion
{
public:
    static constexpr float kMaxPreGain = 31.0f;    // gain avant saturation à DIST = 100 % (1 + 30)
    static constexpr float kLevelUnity = 0.5f;     // LEVEL = 0,5 (mi-course) -> gain unitaire, +12 dB à fond

    void prepare (float sr)
    {
        sampleRate = sr;
        smoothCoef = onePoleCoef (0.005f, sr);
        lpL = lpR = 0.0f;
        onSm = on ? 1.0f : 0.0f;
        snap = true;
    }

    void setParams (bool isOn, float amount, float tone, float level)
    {
        on = isOn;
        const float d = clampf (amount, 0.0f, 1.0f);
        tgtA = 1.0f + (kMaxPreGain - 1.0f) * d * d;
        const float fc = 600.0f * std::pow (30.0f, clampf (tone, 0.0f, 1.0f));     // 600 Hz .. 18 kHz
        tgtLp = 1.0f - std::exp (-kTwoPi * std::min (fc, 0.45f * sampleRate) / sampleRate);
        const float l = clampf (level, 0.0f, 1.0f) / kLevelUnity;
        tgtGain = l * l;
        if (snap) { a = tgtA; lpCoef = tgtLp; gain = tgtGain; snap = false; }
    }

    inline void process (float& l, float& r)
    {
        onSm += ((on ? 1.0f : 0.0f) - onSm) * smoothCoef;
        if (! on && onSm < 1.0e-5f) { onSm = 0.0f; return; }       // contournement exact
        a += (tgtA - a) * smoothCoef; lpCoef += (tgtLp - lpCoef) * smoothCoef; gain += (tgtGain - gain) * smoothCoef;
        const float comp = 1.0f / std::sqrt (a);                    // gain petit signal = sqrt(a)
        lpL += (fastTanh (l * a) * comp - lpL) * lpCoef;
        lpR += (fastTanh (r * a) * comp - lpR) * lpCoef;
        l += (lpL * gain - l) * onSm;
        r += (lpR * gain - r) * onSm;
    }

private:
    float sampleRate = 48000.0f, smoothCoef = 0.01f;
    bool on = false, snap = true;
    float onSm = 0.0f, a = 1.0f, lpCoef = 1.0f, gain = 1.0f, tgtA = 1.0f, tgtLp = 1.0f, tgtGain = 1.0f, lpL = 0.0f, lpR = 0.0f;
};

// ---- CHORUS : deux lignes à retard modulées en opposition de phase (L / R) ---------------
//  Modes (comme les Juno / Poly D) :  I   : lent, profondeur moyenne
//                                     II  : un peu plus rapide et plus profond
//                                     I+II: rapide et très peu profond (effet vibrato / ensemble)
//  RATE règle la fréquence du mode I ; II et I+II en sont des multiples.
class Chorus
{
public:
    static constexpr float kCenterMs[3] = { 3.4f, 3.6f, 3.5f };     // I, II, I+II
    static constexpr float kDepthMs[3]  = { 1.0f, 1.6f, 0.25f };
    static constexpr float kRateMul[3]  = { 1.0f, 1.7f, 19.5f };

    void prepare (float sr)
    {
        sampleRate = sr;
        size = (int) (sr * 0.03f) + 8;
        bufL.assign ((size_t) size, 0.0f); bufR.assign ((size_t) size, 0.0f);
        write = 0; phase = 0.0;
        smoothCoef = onePoleCoef (0.010f, sr);
        wetSm = 0.0f; snap = true;
    }

    void setParams (bool mode1, bool mode2, float rateHz, float mix)
    {
        enabled = mode1 || mode2;
        const int m = (mode1 && mode2) ? 2 : (mode2 ? 1 : 0);
        if (enabled) { tgtCenter = kCenterMs[m]; tgtDepth = kDepthMs[m]; rate = rateHz * kRateMul[m]; }
        const float x = clampf (mix, 0.0f, 1.0f) * 0.5f * kPi;
        dryGain = std::cos (x); wetGain = std::sin (x);
        if (snap && enabled) { center = tgtCenter; depth = tgtDepth; snap = false; }
    }

    inline void process (float& l, float& r)
    {
        bufL[(size_t) write] = l; bufR[(size_t) write] = r;
        wetSm += ((enabled ? 1.0f : 0.0f) - wetSm) * smoothCoef;
        if (! enabled && wetSm < 1.0e-5f) { wetSm = 0.0f; advanceWrite(); return; }     // contournement exact

        center += (tgtCenter - center) * smoothCoef; depth += (tgtDepth - depth) * smoothCoef;
        phase += (double) rate / (double) sampleRate; phase -= std::floor (phase);
        const float p = (float) phase;
        const float triL = tri (p), triR = tri (p + 0.5f - std::floor (p + 0.5f));
        const float wl = tap (bufL, (center + depth * triL) * 0.001f * sampleRate);
        const float wr = tap (bufR, (center + depth * triR) * 0.001f * sampleRate);
        l += ((l * dryGain + wl * wetGain) - l) * wetSm;
        r += ((r * dryGain + wr * wetGain) - r) * wetSm;
        advanceWrite();
    }

private:
    static float tri (float p) { return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; }
    void advanceWrite() { if (++write >= size) write = 0; }
    inline float tap (const std::vector<float>& b, float delaySamples) const
    {
        float pos = (float) write - delaySamples;
        if (pos < 0.0f) pos += (float) size;
        const int i0 = (int) pos; const float fr = pos - (float) i0;
        const int i1 = (i0 + 1 >= size) ? 0 : i0 + 1;
        return b[(size_t) i0] * (1.0f - fr) + b[(size_t) i1] * fr;
    }

    float sampleRate = 48000.0f, smoothCoef = 0.01f;
    int size = 1024, write = 0;
    std::vector<float> bufL, bufR;
    double phase = 0.0;
    bool enabled = false, snap = true;
    float rate = 0.5f, center = 3.4f, depth = 1.0f, tgtCenter = 3.4f, tgtDepth = 1.0f, wetSm = 0.0f, dryGain = 0.7f, wetGain = 0.7f;
};
} // namespace plexis
