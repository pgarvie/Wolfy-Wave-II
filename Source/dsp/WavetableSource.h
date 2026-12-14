// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  WavetableSource.h : source Wavetable derrière ISource.
//
//  P1 POSITION (0..1 : trame 0..63) · P2 WARP MODE · P3 WARP AMT (0..1)
//  P4 PHASE (degrés) · P5 SMOOTH (interpolation entre trames) · P6 CHARACTER (0 = SMOOTH, 1 = PPG)
//  P7 TABLE (choix de la table : lu par le plugin, pas par le moteur ; la table arrive par SourceData).
//
//  SMOOTH : fraction f entre deux trames voisines -> mélange t = clamp (0,5 + (f - 0,5) / SMOOTH) :
//           SMOOTH = 100 % = fondu linéaire ; SMOOTH -> 0 = saut net à mi-chemin entre deux trames.
//  PPG    : trame la plus proche (aucune interpolation entre trames), phase tenue par paliers de 1/128 de
//           cycle, amplitude arrondie à 8 bits : le crénelage vient de cette quantification (rendu « PPG Wave »).
//  Anti-repliement : mipmaps limités en bande (voir Wavetable.h), niveau choisi par l'incrément de phase ;
//           lecture dans la trame par interpolation cubique (Hermite).
//
//  WARP (a = WARP AMT ; neutre si mode = OFF ou a = 0 : sortie strictement identique à sans WARP).
//  Les modes de phase déforment la phase p du cycle avant la lecture de la trame :
//     BEND +  p' = p^(1+3a)                    BEND -  p' = 1 - (1-p)^(1+3a)
//     SYNC    p' = frac (p (1+7a))             (esclave virtuel : rapport 1 à 8)
//     PWM     p' = p/(2w) pour p < w, sinon 1/2 + (p-w)/(2(1-w)),  w = 0,5 - 0,45 a
//  Les deux autres mélangent la trame lue avec sa version transformée :
//     MIRROR  y = (1-a) y(p) + a y(m(p)),  m(p) = p si p < 1/2 sinon 1-p   (demi-cycle aller-retour)
//     FLIP    y = (1-a) y(p) + a y(1-p)                                    (renversement horizontal)
//  BEND ±, PWM et MIRROR ont des coudes (pente discontinue, non limités en bande par la table) : ces modes sont
//  évalués 4 fois par échantillon (moyenne en boîte d'un échantillon, zéros aux multiples de la fréquence
//  d'échantillonnage) ; coût supplémentaire seulement quand ces modes sont actifs.
//  Anti-repliement du WARP : le niveau de mipmap est choisi pour l'incrément multiplié par la pente maximale
//  de la déformation de phase (1+3a, 1+7a, 1/(2w)). La table étant limitée en bande et lue continûment, le
//  SYNC virtuel n'a donc besoin d'aucune correction de saut (le « saut » est la frontière de cycle de la table,
//  déjà limitée en bande).
//
//  SYNC (source esclave, vraie remise de phase par la source maître) : la remise de phase crée un saut D =
//  y(0) - y(phase au moment de la remise) ; il est corrigé par PolyBLEP (demi-impulsion après le saut, et
//  avant le saut quand la remise suivante est connue dans le même bloc). Pas de correction en mode PPG
//  (le crénelage fait partie du caractère) ni pour une remise au tout premier échantillon d'un bloc (la
//  partie « avant » appartient au bloc précédent). La source peut aussi être MAÎTRE (bouclages signalés).
// =============================================================================
#pragma once
#include "ISource.h"
#include "wavetable/Wavetable.h"

namespace plexis
{
class WavetableSource final : public ISource
{
public:
    SourceType getType() const override { return SourceType::Wavetable; }
    void prepare (double) override {}
    void reset (double p) override { phase = p - std::floor (p); }
    void noteOn (const NoteOnInfo& info) override { if (info.resetPhase) reset (info.startPhase); }
    void noteOff() override {}

    // Pour les tests : désactive la correction PolyBLEP de la remise de phase esclave
    bool syncCorrection = true;

    void render (const SourceRenderIO& io) override
    {
        const WaveTable* tab = io.data != nullptr ? io.data->wavetable.load (std::memory_order_acquire) : nullptr;
        const bool ppg = io.paramConst[WavetableParam::Character] >= 0.5f;
        const int mode = std::max (0, std::min (kNumWarpModes - 1, (int) std::lround (io.paramConst[WavetableParam::WarpMode])));
        const bool correct = syncCorrection && ! ppg && tab != nullptr && io.syncIn != nullptr;

        // POSITION, SMOOTH, PHASE et WARP AMT constants sur le bloc : le contexte est construit une seule fois
        // (seul le niveau de mipmap suit l'incrément de phase, échantillon par échantillon)
        const bool constCtx = io.params[WavetableParam::Position] == nullptr && io.params[WavetableParam::Smooth] == nullptr
                           && io.params[WavetableParam::Phase] == nullptr && io.params[WavetableParam::WarpAmt] == nullptr;
        Ctx c;
        if (tab != nullptr && constCtx) c = makeCtx (*tab, io, 0, io.n > 0 ? io.incr[0] : 0.0, mode, ppg);

        for (int i = 0; i < io.n; ++i)
        {
            const double incr = io.incr[i];
            if (tab != nullptr)
            {
                if (! constCtx) c = makeCtx (*tab, io, i, incr, mode, ppg);
                else
                {
                    const int lv = WaveTable::levelForIncrement (incr * c.slope);
                    if (lv != c.level) { c.level = lv; c.bind(); }
                }
            }

            float corrAfter = 0.0f;
            if (io.syncIn != nullptr && io.syncIn[i])
            {
                const double frac = io.syncFrac[i];
                if (correct)
                {
                    const double pOld = phase - frac * incr;                     // phase esclave à l'instant de la remise
                    const float D = eval (c, 0.0) - eval (c, pOld);
                    corrAfter = -0.5f * D * (float) ((1.0 - frac) * (1.0 - frac));   // (D/2) P(t), P(t) = -(1-t)^2
                }
                phase = frac * incr;
            }

            float y = 0.0f;
            if (tab != nullptr)
            {
                y = (needsAA (c.mode) ? evalAA (c, phase, incr) : eval (c, phase)) + corrAfter;
                // remise de phase suivante connue dans le bloc : correction « avant le saut »
                if (correct && i + 1 < io.n && io.syncIn[i + 1])
                {
                    const double f2 = io.syncFrac[i + 1];
                    const double pOld = phase + incr - f2 * incr;
                    const float D = eval (c, 0.0) - eval (c, pOld);
                    y += 0.5f * D * (float) (f2 * f2);
                }
            }
            io.out[i] = y;

            phase += incr;
            bool wrapped = false; double frac = 0.0;
            if (phase >= 1.0) { phase -= 1.0; wrapped = true; frac = (incr > 0.0) ? phase / incr : 0.0; }
            if (io.wrapOut != nullptr)     io.wrapOut[i] = wrapped ? 1 : 0;
            if (io.wrapFracOut != nullptr) io.wrapFracOut[i] = frac;
        }
    }

private:
    // Lecture cubique (Hermite) d'une trame de n échantillons (puissance de 2), phase dans [0, 1[
    static inline float read (const float* t, int n, double ph)
    {
        const double x = ph * n; const int i = (int) x; const float f = (float) (x - i); const int m = n - 1;
        const float y0 = t[(i - 1) & m], y1 = t[i & m], y2 = t[(i + 1) & m], y3 = t[(i + 2) & m];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    // Réglages d'un échantillon (constants le temps de l'évaluation)
    struct Ctx
    {
        const WaveTable* tab = nullptr;
        int level = 0, f0 = 0, mode = 0; bool ppg = false;
        float amt = 0.0f, t = 0.0f; double phaseOff = 0.0;
        double slope = 1.0, expo = 1.0;                    // pente de la déformation de phase ; exposant des modes BEND
        const float* fA = nullptr; const float* fB = nullptr; int len = 2048;   // trames lues (niveau courant)
        void bind()
        {
            len = kWtMipLen[level];
            fA = tab->frame (level, f0 + (ppg ? (int) t : 0));
            fB = (! ppg && t > 0.0f) ? tab->frame (level, f0 + 1) : nullptr;
        }
    };

    static inline Ctx makeCtx (const WaveTable& tab, const SourceRenderIO& io, int i, double incr, int mode, bool ppg)
    {
        Ctx c; c.tab = &tab; c.ppg = ppg;
        const float pos = clampf (io.param (WavetableParam::Position, i), 0.0f, 1.0f);
        const float smooth = clampf (io.param (WavetableParam::Smooth, i), 0.0f, 1.0f);
        c.phaseOff = (double) io.param (WavetableParam::Phase, i) * (1.0 / 360.0);
        const float fp = pos * (float) (kWtFrames - 1);
        c.f0 = std::min (kWtFrames - 2, (int) fp);
        const float fr = fp - (float) c.f0;
        c.amt = clampf (io.param (WavetableParam::WarpAmt, i), 0.0f, 1.0f);
        c.mode = (c.amt > 0.0f) ? mode : 0;                                   // neutre : aucun calcul de WARP
        if (ppg) c.t = (fr < 0.5f) ? 0.0f : 1.0f;                             // PPG : trame la plus proche
        else     c.t = clampf (0.5f + (fr - 0.5f) / std::max (smooth, 0.001f), 0.0f, 1.0f);
        double slope = 1.0;
        switch (c.mode)
        {
            case kWarpBendPlus: case kWarpBendMinus: slope = 1.0 + 3.0 * (double) c.amt; break;
            case kWarpSync:                          slope = 1.0 + 7.0 * (double) c.amt; break;
            case kWarpPwm:                           slope = 0.5 / (0.5 - 0.45 * (double) c.amt); break;
            default: break;
        }
        c.slope = slope; c.expo = 1.0 + 3.0 * (double) c.amt;
        c.level = WaveTable::levelForIncrement (incr * slope);
        c.bind();
        return c;
    }

    // Valeur de la source pour une phase de cycle 'raw' (PHASE ajouté ici, WARP appliqué ensuite)
    static inline float eval (const Ctx& c, double raw)
    {
        double ph = raw + c.phaseOff; ph -= std::floor (ph);
        double p = ph;
        const double a = (double) c.amt;
        switch (c.mode)
        {
            case kWarpBendPlus:  p = std::pow (ph, c.expo); break;
            case kWarpBendMinus: p = 1.0 - std::pow (1.0 - ph, c.expo); break;
            case kWarpSync:      { const double x = ph * (1.0 + 7.0 * a); p = x - std::floor (x); break; }
            case kWarpPwm:
            {
                const double w = 0.5 - 0.45 * a;
                p = (ph < w) ? ph * (0.5 / w) : 0.5 + (ph - w) * (0.5 / (1.0 - w));
                break;
            }
            default: break;
        }
        float y = readMix (c, p);
        if (c.mode == kWarpMirror)    y = y + ((readMix (c, ph < 0.5 ? ph : 1.0 - ph)) - y) * c.amt;
        else if (c.mode == kWarpFlip) y = y + ((readMix (c, (ph > 0.0 ? 1.0 - ph : 0.0))) - y) * c.amt;
        return y;
    }

    // Modes dont la déformation de phase a des coudes (pente discontinue) : BEND ±, PWM, MIRROR
    static constexpr double kAaFourTapsAbove = 0.008;   // cycles / échantillon (96 kHz interne) : ~770 Hz
    static inline bool needsAA (int mode) { return mode == kWarpBendPlus || mode == kWarpBendMinus || mode == kWarpPwm || mode == kWarpMirror; }

    // Anti-repliement des coudes : moyenne de 4 évaluations réparties sur l'échantillon (filtre en boîte d'un
    // échantillon : zéros aux multiples de la fréquence d'échantillonnage, là où repliement des coudes tombe dans la bande audio)
    static inline float evalAA (const Ctx& c, double raw, double incr)
    {
// Suréchantillonnage de l'anti-repliement adapté à la hauteur : le moteur tourne déjà à 2× ; en dessous de
        // ~770 Hz, 2 évaluations suffisent (plancher de repliement mesuré à moins de 2 dB du rendu à 4 évaluations),
        // au-dessus on garde les 4 évaluations d'origine.
        float s = eval (c, raw);
        if (incr < kAaFourTapsAbove) return 0.5f * (s + eval (c, raw - 0.5 * incr));
        s += eval (c, raw - 0.25 * incr); s += eval (c, raw - 0.5 * incr); s += eval (c, raw - 0.75 * incr);
        return 0.25f * s;
    }

    // Lecture de la trame (mélange entre trames, ou trame la plus proche + quantification en mode PPG)
    static inline float readMix (const Ctx& c, double p)
    {
        const int len = c.len;
        if (c.ppg)
        {
            const double held = std::floor (p * 128.0) * (1.0 / 128.0);
            float y = read (c.fA, len, held);
            y = std::floor (y * 128.0f + 0.5f) * (1.0f / 128.0f);                  // 8 bits
            return std::min (y, 127.0f / 128.0f);
        }
        const float a = read (c.fA, len, p);
        return (c.fB == nullptr) ? a : lerp (a, read (c.fB, len, p), c.t);
    }

    double phase = 0.0;
};
} // namespace plexis
