// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  Voice.h : une voix = 4 oscillateurs × U unissons -> MIXER (niveaux par rangée, bruit)
//            -> filtre 1 (+ filtre 2 : série ou parallèle) stéréo -> VCA (enveloppe AMP).
//
//  Rendu par blocs en trois passes :
//    A) contrôle, par échantillon : lissages, LFO, enveloppes, hauteurs, SHAPE/PWM, bruit
//    B) sources, par unisson, dans l'ordre de dépendance : OSC 4, OSC 1 (maître), OSC 2
//       (X-MOD, SYNC, RING), OSC 3 (SYNC, RING) ; chaque rangée est rendue par son ISource
//    C) mélangeur, filtres et VCA, par échantillon
//
//  Bus de modulation (à la Model D) :
//    source périodique = LFO 1, ou OSC 4 si « OSC 4 CTRL » est actif
//    MOD MIX mélange cette source (0) et le bruit blanc (1)
//    la profondeur vient de la molette MOD (courbe quadratique) :
//      OSC MOD    -> hauteur des oscillateurs (jusqu'à 12 demi-tons)
//      FILTER MOD -> coupure du filtre (jusqu'à 5 octaves)
//    Quand OSC 4 est la source, il ne module pas sa propre hauteur.
//
//  Matrice de modulation (ModMatrix.h) : LFO 1, LFO 2, ENV 2, ENV 3 -> destinations (hauteur,
//    coupures et résonances des filtres, niveau et paramètres de chaque source). Évaluée à chaque
//    échantillon, par voix, uniquement pour les emplacements actifs (aucun coût si la matrice est vide).
//    La modulation de SHAPE (PWM) d'une source VA passe par la matrice : destination « OSC n SHAPE ».
//
//  AUTO DAMP : une voix volée ou redéclenchée est amortie en 4 ms (rampe linéaire) à sa
//    hauteur d'origine, puis la nouvelle note démarre à enveloppe nulle : pas de clic.
// =============================================================================
#pragma once
#include "SynthParams.h"
#include "OscSource.h"

namespace plexis
{
// Phases libres des 4 LFO au moment du déclenchement
struct LfoPhases { double v[4] = { 0, 0, 0, 0 }; };

struct GlobalMods
{
    float pitchBend = 0.0f;   // -1..+1
    float modWheel  = 0.0f;   // 0..1
    float aftertouch = 0.0f;  // 0..1
};

// Bruit rose (filtre à 7 pôles de Paul Kellet, version économique)
struct PinkFilter
{
    float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    void reset() { b0 = b1 = b2 = b3 = b4 = b5 = b6 = 0.0f; }
    inline float process (float white)
    {
        b0 = 0.99886f * b0 + white * 0.0555179f;
        b1 = 0.99332f * b1 + white * 0.0750759f;
        b2 = 0.96900f * b2 + white * 0.1538520f;
        b3 = 0.86650f * b3 + white * 0.3104856f;
        b4 = 0.55000f * b4 + white * 0.5329522f;
        b5 = -0.7616f * b5 - white * 0.0168980f;
        const float pink = b0 + b1 + b2 + b3 + b4 + b5 + b6 + white * 0.5362f;
        b6 = white * 0.115926f;
        return pink;
    }
};

// Tampons de travail du rendu par blocs : un seul jeu, partagé par toutes les voix du moteur
// (les voix sont rendues l'une après l'autre). Alloué une fois, hors du fil audio.
struct VoiceScratch
{
    static constexpr int kBlock = 512;       // taille maximale d'un bloc (= kMaxChunk × suréchantillonnage)
    // passe A
    double baseIncr[kNumOscillators][kBlock];
    float  vol[kNumOscillators][kBlock];
    float  busShared[kBlock], factorShared[kBlock], modNoise[kBlock], env[4][kBlock], kbdOct[kNumFilters][kBlock];
    float  fb[kBlock], logCut[kNumFilters][kBlock], res[kNumFilters][kBlock], noiseGain[kBlock], noiseW1[kBlock], noiseW2[kBlock], mixVel[kBlock], gain[kBlock];
    float  modCut[kNumFilters][kBlock], modRes[kNumFilters][kBlock];                 // matrice : octaves / unités de résonance, par filtre
    float  pmod[kNumOscillators][kMaxModTargets][kBlock];        // matrice : valeur effective du paramètre modulé
    // passe B
    double incr[kNumOscillators][kBlock], fac[kBlock], wrapFrac[kBlock];
    float  out[kNumOscillators][kBlock], osc4Src[kBlock], oscSumL[kNumOscillators][kBlock], oscSumR[kNumOscillators][kBlock];
    uint8_t wrap1[kBlock], syncIn[kBlock];
};

class Voice
{
public:
    static constexpr int   kCtlStep = 8;            // rythme de contrôle des coupures (échantillons internes)
    static constexpr float kQuickRelease = 0.004f;   // RELEASE éteint : 4 ms (évite le clic)
    static constexpr float kPinkGain     = 0.14f;    // égalise le niveau efficace rose / blanc
    static constexpr float kNoiseGain    = 0.7f;
    static constexpr float kDampTime     = 0.004f;   // AUTO DAMP : durée de l'amortissement
    static constexpr float kXmodSpan     = 2.0f;     // X-MOD à 100 % : facteur de fréquence 1 ± 2 × OSC 1 (borné à 0..3)

    void prepare (float sr, uint32_t seed)
    {
        sampleRate = sr;
        rng = Rng (seed);
        filterEnv.setSampleRate (sr); for (auto& e : envX) e.setSampleRate (sr);
        loudEnv.setSampleRate (sr);
        env3.setSampleRate (sr);
        smoothCoef = onePoleCoef (0.008f, sr);
        fbHpCoef = std::exp (-kTwoPi * 10.0f / sr);   // passe-haut 10 Hz sur la rétroaction
        dampStep = 1.0f / (kDampTime * sr);
        for (auto& row : osc) for (auto& o : row) o.prepare (sr);
        reset();
    }

    void reset()
    {
        filterEnv.kill(); loudEnv.kill(); env3.kill(); for (auto& e : envX) e.kill();
        for (int f = 0; f < kNumFilters; ++f) { filtL[f].reset(); filtR[f].reset(); }
        note = -1; kbdNote = -1; gate = false;
        for (int u = 0; u < kMaxUnison; ++u)
            for (int o = 0; o < kNumOscillators; ++o) { driftRatio[u][o] = 1.0f; driftCurrent[u][o] = 0.0f; driftTarget[u][o] = 0.0f; }
        pinkL.reset(); pinkR.reset();
        lastOutL = lastOutR = 0.0f; fbXL = fbYL = fbXR = fbYR = 0.0f; sFb = 0.0f;
        mixPeak = 0.0f;
        primed = false;
        damping = false; pendingCancel = false; dampGain = 1.0f;
    }

    bool  isActive() const   { return loudEnv.isActive(); }
    bool  isGateOn() const   { return gate; }
    int   getNote() const    { return note; }
    uint64_t getAge() const  { return age; }
    float getLevel() const   { return loudEnv.getValue(); }

    // Crête du mélangeur depuis le dernier appel (voyant OVERLOAD)
    float consumeMixPeak() { const float p = mixPeak; mixPeak = 0.0f; return p; }

    // fromPitch < 0 : pas de portamento (départ direct sur la note)
    void start (int midiNote, float vel, float fromPitch, bool retrigger, uint64_t stamp,
                const SynthParams& p, const LfoPhases& lfoPh)
    {
        const bool wasActive = isActive();
        note = midiNote; gate = true; age = stamp;

        if (wasActive && retrigger && p.autoDamp)
        {
            // AUTO DAMP : on mémorise la nouvelle note ; elle démarre quand la rampe atteint zéro
            pendNote = midiNote; pendVel = vel; pendFrom = fromPitch;
            pendLfo = lfoPh;
            pendingCancel = false;
            damping = true;
            return;
        }
        damping = false; dampGain = 1.0f;
        beginNote (midiNote, vel, fromPitch, retrigger, wasActive, false, p, lfoPh);
    }

    // Changement de note sans redéclenchement (mono legato / retour de pile)
    void glideTo (int midiNote, float vel, bool retrigger, bool instant)
    {
        note = midiNote; gate = true;
        if (damping) { pendNote = midiNote; pendVel = vel; pendingCancel = false; return; }
        kbdNote = midiNote; targetPitch = (float) midiNote; velocity = vel;
        if (instant) currentPitch = targetPitch;
        if (retrigger)
        {
            loudEnv.noteOn (true); filterEnv.noteOn (true); env3.noteOn (true); for (auto& e : envX) e.noteOn (true);
            sourcesNoteOn (velocity, targetPitch, false);
        }
    }

    void release()
    {
        gate = false;
        if (damping) { pendingCancel = true; return; }   // la note en attente n'aura jamais sonné : elle est annulée
        loudEnv.noteOff(); filterEnv.noteOff(); env3.noteOff(); for (auto& e : envX) e.noteOff();
        for (auto& row : osc) for (auto& o : row) o.noteOff();
    }
    void kill()    { reset(); }

    // Ajoute la sortie de la voix aux tampons L/R (découpe en blocs de VoiceScratch::kBlock au plus)
    void render (float* outL, float* outR, int numSamples, const SynthParams& p, const GlobalMods& gm, VoiceScratch& sc)
    {
        while (numSamples > 0)
        {
            const int n = std::min (numSamples, VoiceScratch::kBlock);
            renderChunk (outL, outR, n, p, gm, sc);
            outL += n; outR += n; numSamples -= n;
        }
    }

private:
    void renderChunk (float* outL, float* outR, int numSamples, const SynthParams& p, const GlobalMods& gm, VoiceScratch& s)
    {
        if (! isActive()) return;

        AdsrSettings fe = p.filterEnv, le = p.loudEnv, e3 = p.env3, ex[1] = { p.envX[0] };
        if (! p.releaseOn)
        {
            fe.release = std::min (fe.release, kQuickRelease);
            le.release = std::min (le.release, kQuickRelease);
            e3.release = std::min (e3.release, kQuickRelease);
            for (auto& x : ex) x.release = std::min (x.release, kQuickRelease);
        }
        filterEnv.setSettings (fe);
        loudEnv.setSettings (le);
        env3.setSettings (e3);
        for (int k = 0; k < 1; ++k) envX[k].setSettings (ex[k]);

        const int   U       = std::max (1, std::min (kMaxUnison, p.unisonVoices));
        const float uniNorm = 1.0f / std::sqrt ((float) U);
        const float glideCoef = (p.glide > 0.0005f) ? onePoleCoef (p.glide * 0.4f, sampleRate) : 1.0f;
        const double lfoIncr  = (double) p.lfoRateHz / sampleRate;
        const double lfo2Incr = (double) p.lfo2RateHz / sampleRate;
        const float lfoDelaySamples = p.lfoDelay * sampleRate;
        const float lfo2DelaySamples = p.lfo2Delay * sampleRate;
        double lfoXIncr[2]; float lfoXDelaySamples[2];
        for (int k = 0; k < 2; ++k) { lfoXIncr[k] = (double) p.lfoXRateHz[k] / sampleRate; lfoXDelaySamples[k] = p.lfoXDelay[k] * sampleRate; }
        const float bendSemis     = gm.pitchBend * p.bendRange;
        const float tuneSemis     = p.masterTune * 0.01f;
        const float transSemis    = 12.0f * (float) std::max (-2, std::min (2, p.transpose));
        float kbdAmount[kNumFilters], contourOct[kNumFilters];
        for (int f = 0; f < kNumFilters; ++f) { kbdAmount[f] = clampf (p.flt[f].keyTrack, 0.0f, 1.0f); contourOct[f] = 8.0f * p.flt[f].contour; }
        const bool  xmodOn        = p.xmod > 0.0005f;
        const float xmodDepth     = p.xmod * kXmodSpan;

        // grandeurs qui dépendent de la note / vélocité (recalculées si une note en attente démarre)
        float filterVelGain = 1.0f, loudVelGain = 1.0f, mixVelGain = 1.0f, env3VelGain = 1.0f, envXVelGain[1] = { 1.0f };
        auto refreshVelocity = [&]
        {
            env3VelGain   = 1.0f - p.env3Vel   * (1.0f - velocity);
            for (int k = 0; k < 1; ++k) envXVelGain[k] = 1.0f - p.envXVel[k] * (1.0f - velocity);
            filterVelGain = 1.0f - p.filterVel * (1.0f - velocity);
            loudVelGain   = 1.0f - p.loudVel   * (1.0f - velocity);
            mixVelGain    = 1.0f - p.velAmp    * (1.0f - velocity);
        };
        refreshVelocity();

        // profondeur du bus de modulation (molette MOD, courbe quadratique)
        const float wheel         = clampf (gm.modWheel, 0.0f, 1.0f);
        const float pitchDepth    = 12.0f * wheel * wheel;       // demi-tons
        const float filterDepth   = 5.0f * wheel * wheel;        // octaves
        const bool  pitchModOn    = p.oscMod && pitchDepth > 1.0e-4f;
        const bool  filterModOn   = p.filterMod && filterDepth > 1.0e-4f;

        // décalage fixe par oscillateur : plage + fréquence
        float oscOffset[kNumOscillators];
        SourceType types[kNumOscillators];
        for (int o = 0; o < kNumOscillators; ++o)
        {
            int r = p.osc[o].range;
            if (o == 3 && p.osc4Lo) r = 0;
            oscOffset[o] = rangeSemitones (r) + p.osc[o].freq + p.osc[o].fine * 0.01f;
            types[o] = p.osc[o].src.type;
        }

        // panoramique par oscillateur (constant sur le bloc ; pan = 0 -> gains exactement 1)
        float oscPanL[kNumOscillators], oscPanR[kNumOscillators];
        for (int o = 0; o < kNumOscillators; ++o)
        {
            const float pn = clampf (p.osc[o].pan, -1.0f, 1.0f);
            if (std::abs (pn) < 1.0e-6f) { oscPanL[o] = oscPanR[o] = 1.0f; continue; }
            const float a = (0.5f + 0.5f * pn) * 0.5f * kPi;
            oscPanL[o] = std::cos (a) * 1.41421356f; oscPanR[o] = std::sin (a) * 1.41421356f;
        }

        // ---- matrice de modulation : emplacements actifs (quantité mise à l'échelle de la destination) ----
        struct Act { int src; int dest; float amt; };
        Act act[kNumModSlots]; int nAct = 0;
        bool destUsed[kNumModDest] = {};
        for (int k = 0; k < kNumModSlots; ++k)
        {
            const ModSlot& sl = p.mod.slot[k];
            if (std::abs (sl.amount) < 1.0e-4f || sl.src < 0 || sl.src >= kNumModSources || ! modDestValid (sl.dest, types)) continue;
            act[nAct++] = { sl.src, sl.dest, clampf (sl.amount, -1.0f, 1.0f) * modDestSpan (sl.dest, types) };
            destUsed[sl.dest] = true;
        }
        // sources constantes sur le bloc (vélocité, aftertouch, molette, pitch bend, touche, macros)
        float sv[kNumModSources] = {};
        sv[kModSrcVelocity] = velocity; sv[kModSrcAftertouch] = gm.aftertouch; sv[kModSrcModWheel] = gm.modWheel; sv[kModSrcPitchBend] = gm.pitchBend;
        sv[kModSrcKey] = clampf (((float) kbdNote - 60.0f) / 36.0f, -1.0f, 1.0f);
        for (int k = 0; k < kNumMacros; ++k) sv[kModSrcMacro1 + k] = p.macro[k];
        // destinations dérivées
        bool pitchUsed[kNumOscillators], levelUsed[kNumOscillators], paramUsed[kNumOscillators][kMaxModTargets] = {};
        ModTargets mt[kNumOscillators];
        for (int o = 0; o < kNumOscillators; ++o)
        {
            mt[o] = sourceModTargets (types[o]);
            pitchUsed[o] = destUsed[kModDestPitch] || destUsed[modDestOsc (o, 0)];
            levelUsed[o] = destUsed[modDestOsc (o, 1)];
            for (int k = 0; k < mt[o].n; ++k) paramUsed[o][k] = destUsed[modDestOsc (o, 2 + k)];
        }
        bool cutModOn[kNumFilters], resModOn[kNumFilters];
        for (int f = 0; f < kNumFilters; ++f) { cutModOn[f] = destUsed[modDestFiltCut (f)]; resModOn[f] = destUsed[modDestFiltRes (f)]; }

        // routage des filtres : oscillateurs reliés à aucun filtre (à sec), sorties finales
        bool oscDry[kNumOscillators], noiseDry = true, leaf[kNumFilters];
        for (int o = 0; o < kNumOscillators; ++o) { oscDry[o] = true; for (int f = 0; f < kNumFilters; ++f) if (p.flt[f].inOsc[o]) oscDry[o] = false; }
        for (int f = 0; f < kNumFilters; ++f)
        {
            if (p.flt[f].inNoise) noiseDry = false;
            leaf[f] = (f == kNumFilters - 1) || ! p.flt[f + 1].fromPrev;
        }

        // ---- rapports d'unisson et panoramique (constants sur le bloc) --------
        float uniRatio[kMaxUnison], panL[kMaxUnison], panR[kMaxUnison];
        const float maxCents = 50.0f * p.unisonDetune * p.unisonDetune + 6.0f * p.unisonDetune;
        for (int u = 0; u < U; ++u)
        {
            const float pos = (U == 1) ? 0.0f : (2.0f * (float) u / (float) (U - 1) - 1.0f); // -1..+1
            uniRatio[u] = std::exp2 (pos * maxCents / 1200.0f);
            const float pan = 0.5f + 0.5f * pos * p.spread;     // 0..1
            panL[u] = std::cos (pan * 0.5f * kPi) * 1.41421356f;
            panR[u] = std::sin (pan * 0.5f * kPi) * 1.41421356f;
        }

        // ---- cibles de lissage ---------------------------------------------------
        float tgtLogCut[kNumFilters], tgtRes[kNumFilters];
        for (int f = 0; f < kNumFilters; ++f) { tgtLogCut[f] = std::log2 (std::max (20.0f, p.flt[f].cutoff)); tgtRes[f] = p.flt[f].res; }
        float tgtVol[kNumOscillators];
        for (int o = 0; o < kNumOscillators; ++o) tgtVol[o] = p.osc[o].on ? p.osc[o].level * p.osc[o].level : 0.0f;
        const float tgtNoise = p.noiseOn ? p.noiseLevel * p.noiseLevel : 0.0f;
        const float tgtFb    = 1.2f * p.feedback * p.feedback;

        // type de source de chaque rangée (sans effet si inchangé)
        for (int u = 0; u < U; ++u)
            for (int o = 0; o < kNumOscillators; ++o) osc[u][o].select (p.osc[o].src.type);

        // dérive analogique (DRIFT = 0 : désactivée)
        updateDrift (p.drift, U, numSamples);

        // =============== PASSE A : contrôle, par échantillon ===============
        int n = numSamples;            // nombre d'échantillons rendus (réduit si la note en attente est annulée)
        bool cancelled = false;
        for (int i = 0; i < numSamples; ++i)
        {
            // AUTO DAMP : rampe vers zéro, puis démarrage de la note en attente
            if (damping)
            {
                dampGain -= dampStep;
                if (dampGain <= 0.0f)
                {
                    if (pendingCancel) { cancelled = true; n = i; break; }
                    damping = false; dampGain = 1.0f;
                    beginNote (pendNote, pendVel, pendFrom, true, true, true, p, pendLfo);
                    refreshVelocity();
                }
            }

            // lissages
            for (int f = 0; f < kNumFilters; ++f)
            {
                sLogCut[f] += (tgtLogCut[f] - sLogCut[f]) * smoothCoef;
                sRes[f]    += (tgtRes[f] - sRes[f]) * smoothCoef;
                s.logCut[f][i] = sLogCut[f]; s.res[f][i] = sRes[f];
            }
            for (int o = 0; o < kNumOscillators; ++o) { sVol[o] += (tgtVol[o] - sVol[o]) * smoothCoef; s.vol[o][i] = sVol[o]; }
            sNoise  += (tgtNoise - sNoise) * smoothCoef;
            sFb     += (tgtFb - sFb) * smoothCoef;
            s.noiseGain[i] = sNoise; s.fb[i] = sFb;

            currentPitch += (targetPitch - currentPitch) * glideCoef;

            const float lfoVal = lfo.process (p.lfoWave, lfoIncr, lfoDelaySamples);
            const float lfo2Val = lfo2.process (p.lfo2Wave, lfo2Incr, lfo2DelaySamples);
            const float lfo3Val = lfoX[0].process (p.lfoXWave[0], lfoXIncr[0], lfoXDelaySamples[0]);
            const float lfo4Val = lfoX[1].process (p.lfoXWave[1], lfoXIncr[1], lfoXDelaySamples[1]);
            const float fenv   = filterEnv.process() * filterVelGain;
            const float lenv   = loudEnv.process();
            const float lenvV  = lenv * loudVelGain;
            const float e3val  = env3.process() * env3VelGain;
            const float e4val  = envX[0].process() * envXVelGain[0];
            const float modNoise = rng.bipolar();
            s.env[0][i] = lenvV; s.env[1][i] = fenv; s.env[2][i] = e3val; s.env[3][i] = e4val; s.modNoise[i] = modNoise;

            // ---- matrice de modulation : somme par destination ----
            float acc[kNumModDest];
            if (nAct > 0)
            {
                for (int d = 0; d < kNumModDest; ++d) acc[d] = 0.0f;
                sv[kModSrcLfo1] = lfoVal; sv[kModSrcLfo2] = lfo2Val; sv[kModSrcLfo3] = lfo3Val; sv[kModSrcLfo4] = lfo4Val;
                sv[kModSrcEnv1] = lenvV; sv[kModSrcEnv2] = fenv; sv[kModSrcEnv3] = e3val; sv[kModSrcEnv4] = e4val;
                for (int a = 0; a < nAct; ++a) acc[act[a].dest] += act[a].amt * sv[act[a].src];
                for (int f = 0; f < kNumFilters; ++f)
                {
                    if (cutModOn[f]) s.modCut[f][i] = acc[modDestFiltCut (f)];
                    if (resModOn[f]) s.modRes[f][i] = acc[modDestFiltRes (f)];
                }
                for (int o = 0; o < kNumOscillators; ++o)
                {
                    if (levelUsed[o])
                    {
                        const float lv = clampf (std::sqrt (std::max (sVol[o], 0.0f)) + acc[modDestOsc (o, 1)], 0.0f, 1.0f);
                        s.vol[o][i] = lv * lv;
                    }
                    for (int k = 0; k < mt[o].n; ++k)
                        if (paramUsed[o][k])
                        {
                            const int pi = mt[o].idx[k];
                            const auto& d = sourceTypeInfo (types[o]).params[pi];
                            s.pmod[o][k][i] = clampf (p.osc[o].src.p[pi] + acc[modDestOsc (o, 2 + k)], d.minValue, d.maxValue);
                        }
                }
            }

            // incréments de base (sans modulation de la matrice) de chaque oscillateur
            const float kbdPitch = currentPitch + transSemis;
            const float common = kbdPitch + bendSemis + tuneSemis;
            for (int o = 0; o < 3; ++o) s.baseIncr[o][i] = (double) midiToHz (common + oscOffset[o]) / (double) sampleRate;
            const float pitch4 = (p.osc4Kbd ? kbdPitch : 60.0f) + bendSemis + tuneSemis + oscOffset[3];
            s.baseIncr[3][i] = (double) midiToHz (pitch4) / (double) sampleRate;
            if (nAct > 0)
                for (int o = 0; o < kNumOscillators; ++o)
                    if (pitchUsed[o])
                        s.baseIncr[o][i] *= (double) std::exp2 ((acc[kModDestPitch] + acc[modDestOsc (o, 0)]) * (1.0f / 12.0f));

            // suivi de clavier des filtres : suit la note jouée (transposition comprise)
            for (int f = 0; f < kNumFilters; ++f) s.kbdOct[f][i] = kbdAmount[f] * ((float) kbdNote + transSemis - 60.0f) / 12.0f;

            // bus de modulation partagé (source = LFO 1) et son effet sur la hauteur
            const float busShared = lerp (lfoVal, modNoise, p.modMix);
            float factorShared = 1.0f;
            if (pitchModOn && ! p.osc4Ctrl) factorShared = std::exp2 (busShared * pitchDepth * (1.0f / 12.0f));
            s.busShared[i] = busShared; s.factorShared[i] = factorShared;

            // bruit : tirages dans l'ordre d'origine (la séquence pseudo-aléatoire reste identique à Monty)
            if (sNoise > 1.0e-6f) { s.noiseW1[i] = rng.bipolar(); s.noiseW2[i] = rng.bipolar(); }

            s.mixVel[i] = mixVelGain;
            s.gain[i]   = lenv * loudVelGain * dampGain;
        }

        // =============== PASSE B : sources, par unisson, dans l'ordre de dépendance ===============
        if (n > 0)
        {
            for (int o = 0; o < kNumOscillators; ++o) { std::fill (s.oscSumL[o], s.oscSumL[o] + n, 0.0f); std::fill (s.oscSumR[o], s.oscSumR[o] + n, 0.0f); }

            // rend la rangée o de l'unisson u ; maître = OSC 1 (bouclages dans wrap1 / wrapFrac), esclave = SYNC
            auto renderRow = [&] (int u, int o, bool master, bool slaveSync)
            {
                SourceRenderIO io;
                io.n = n; io.incr = s.incr[o]; io.out = s.out[o];
                const SourceSettings& src = p.osc[o].src;
                for (int k = 0; k < kNumSourceParams; ++k) io.paramConst[k] = src.p[k];
                io.data = src.data;
                for (int k = 0; k < mt[o].n; ++k)
                    if (paramUsed[o][k]) io.params[mt[o].idx[k]] = s.pmod[o][k];
                if (slaveSync) { io.syncIn = s.syncIn; io.syncFrac = s.wrapFrac; }
                if (master)    { io.wrapOut = s.wrap1;  io.wrapFracOut = s.wrapFrac; }
                osc[u][o].render (io);
            };

            for (int u = 0; u < U; ++u)
            {
                const double uni = (double) uniRatio[u];

                // OSC 4 d'abord : il peut être la source de modulation de OSC 1-3 (pas d'auto-modulation)
                for (int i = 0; i < n; ++i)
                {
                    double inc = s.baseIncr[3][i] * uni * (double) driftRatio[u][3];
                    if (! p.osc4Ctrl) inc *= (double) s.factorShared[i];
                    s.incr[3][i] = inc;
                }
                renderRow (u, 3, false, false);
                if (u == 0) std::copy (s.out[3], s.out[3] + n, s.osc4Src);

                // facteur de hauteur du bus de modulation (OSC 4 CTRL : propre à chaque unisson)
                const bool modByOsc4 = p.osc4Ctrl && pitchModOn;
                for (int i = 0; i < n; ++i)
                {
                    float factor = s.factorShared[i];
                    if (modByOsc4) factor = std::exp2 (lerp (s.out[3][i], s.modNoise[i], p.modMix) * pitchDepth * (1.0f / 12.0f));
                    s.fac[i] = (double) factor;
                }

                // OSC 1 : maître (référence d'accord, SYNC / RING / X-MOD)
                for (int i = 0; i < n; ++i) s.incr[0][i] = s.baseIncr[0][i] * uni * (double) driftRatio[u][0] * s.fac[i];
                renderRow (u, 0, true, false);

                // OSC 2 : X-MOD (FM par OSC 1), synchro dure et/ou modulation en anneau
                for (int i = 0; i < n; ++i)
                {
                    double inc1 = s.baseIncr[1][i] * uni * (double) driftRatio[u][1] * s.fac[i];
                    if (xmodOn) inc1 *= (double) clampf (1.0f + xmodDepth * s.out[0][i], 0.0f, 3.0f);
                    s.incr[1][i] = inc1;
                    s.syncIn[i] = (p.sync[1] && s.wrap1[i]) ? 1 : 0;
                }
                renderRow (u, 1, false, p.sync[1]);
                if (p.ring[1]) for (int i = 0; i < n; ++i) s.out[1][i] *= s.out[0][i];

                // OSC 3 : synchro dure et/ou modulation en anneau sur OSC 1
                for (int i = 0; i < n; ++i)
                {
                    s.incr[2][i] = s.baseIncr[2][i] * uni * (double) driftRatio[u][2] * s.fac[i];
                    s.syncIn[i] = (p.sync[2] && s.wrap1[i]) ? 1 : 0;
                }
                renderRow (u, 2, false, p.sync[2]);
                if (p.ring[2]) for (int i = 0; i < n; ++i) s.out[2][i] *= s.out[0][i];

                // mélangeur des oscillateurs et panoramique d'unisson
                for (int i = 0; i < n; ++i)
                {
                    for (int o = 0; o < kNumOscillators; ++o)
                    {
                        const float v = s.out[o][i] * s.vol[o][i];
                        s.oscSumL[o][i] += v * oscPanL[o] * panL[u];
                        s.oscSumR[o][i] += v * oscPanR[o] * panR[u];
                    }
                }
            }
        }

        // =============== PASSE C : mélangeur, rétroaction, filtre, VCA ===============
        auto busAt = [&] (int k)
        {
            if (! filterModOn) return 0.0f;
            const float busVal = p.osc4Ctrl ? lerp (s.osc4Src[k], s.modNoise[k], p.modMix) : s.busShared[k];
            return busVal * filterDepth;
        };
        float gCur[kNumFilters] = {}, gStep[kNumFilters] = {};
        for (int i = 0; i < n; ++i)
        {
            // entrées des filtres : oscillateurs (x niveau d'unisson, vélocité), bruit
            float oL[kNumOscillators], oR[kNumOscillators];
            for (int o = 0; o < kNumOscillators; ++o) { oL[o] = s.oscSumL[o][i] * uniNorm * s.mixVel[i]; oR[o] = s.oscSumR[o][i] * uniNorm * s.mixVel[i]; }
            float nzL = 0.0f, nzR = 0.0f;

            // bruit stéréo : blanc (0) -> rose (1)
            if (s.noiseGain[i] > 1.0e-6f)
            {
                const float wl = s.noiseW1[i];
                const float wr = lerp (wl, s.noiseW2[i], p.spread);
                float nl = wl, nr = wr;
                if (p.noiseColor > 0.001f)
                {
                    nl = lerp (wl, pinkL.process (wl) * kPinkGain, p.noiseColor);
                    nr = lerp (wr, pinkR.process (wr) * kPinkGain, p.noiseColor);
                }
                nzL = nl * s.noiseGain[i] * kNoiseGain * s.mixVel[i];
                nzR = nr * s.noiseGain[i] * kNoiseGain * s.mixVel[i];
            }

            // FILTER FEEDBACK : sortie (après VCA) -> entrée du filtre 1, passe-haut 10 Hz + saturation douce
            float fbL = 0.0f, fbR = 0.0f;
            if (s.fb[i] > 1.0e-5f)
            {
                const float hl = lastOutL - fbXL + fbHpCoef * fbYL; fbXL = lastOutL; fbYL = hl;
                const float hr = lastOutR - fbXR + fbHpCoef * fbYR; fbXR = lastOutR; fbYR = hr;
                fbL = fastTanh (hl) * s.fb[i];
                fbR = fastTanh (hr) * s.fb[i];
            }
            else { fbXL = fbYL = fbXR = fbYR = 0.0f; }

            // voyant OVERLOAD : crête du mélangeur (tout le signal avant les filtres)
            {
                float tl = nzL + fbL, tr = nzR + fbR;
                for (int o = 0; o < kNumOscillators; ++o) { tl += oL[o]; tr += oR[o]; }
                mixPeak = std::max (mixPeak, std::max (std::abs (tl), std::abs (tr)));
            }

            // signal à sec (oscillateurs / bruit reliés à aucun filtre)
            float yl = 0.0f, yr = 0.0f;
            for (int o = 0; o < kNumOscillators; ++o) if (oscDry[o]) { yl += oL[o]; yr += oR[o]; }
            if (noiseDry) { yl += nzL; yr += nzR; }

            // bus de modulation -> coupure des filtres
            const float busFilter = busAt (i);

            // les 4 filtres : entrées choisies, série éventuelle depuis le filtre précédent
            float prevL = 0.0f, prevR = 0.0f;
            const bool ctlPoint = (i % kCtlStep) == 0;
            for (int f = 0; f < kNumFilters; ++f)
            {
                const auto& fs = p.flt[f];
                float inL = 0.0f, inR = 0.0f;
                for (int o = 0; o < kNumOscillators; ++o) if (fs.inOsc[o]) { inL += oL[o]; inR += oR[o]; }
                if (fs.inNoise) { inL += nzL; inR += nzR; }
                if (f == 0) { inL += fbL; inR += fbR; }
                if (f > 0 && fs.fromPrev) { inL += prevL; inR += prevR; }
                float outFL = inL, outFR = inR;
                if (fs.on)
                {
                    // coefficient g au rythme de contrôle (tous les kCtlStep échantillons), interpolé linéairement entre deux points
                    if (ctlPoint)
                    {
                        if (i == 0) gCur[f] = cutoffG (f, 0, fs, contourOct[f], busFilter, cutModOn[f], s);
                        const int j = std::min (i + kCtlStep, n - 1);
                        const float gT = cutoffG (f, j, fs, contourOct[f], busAt (j), cutModOn[f], s);
                        gStep[f] = (gT - gCur[f]) * (1.0f / (float) kCtlStep);
                    }
                    const float rs = resModOn[f] ? clampf (s.res[f][i] + s.modRes[f][i], 0.0f, 1.0f) : s.res[f][i];
                    outFL = filtL[f].processG (fs.type, filterDrive (inL, fs.drive), gCur[f], rs);
                    outFR = filtR[f].processG (fs.type, filterDrive (inR, fs.drive), gCur[f], rs);
                    gCur[f] += gStep[f];
                }
                prevL = outFL; prevR = outFR;
                if (leaf[f]) { yl += outFL * fs.level; yr += outFR * fs.level; }
            }

            lastOutL = yl * s.gain[i];
            lastOutR = yr * s.gain[i];
            outL[i] += lastOutL;
            outR[i] += lastOutR;
        }

        // note en attente annulée (relâchée avant la fin de l'amortissement) : la voix s'éteint
        if (cancelled) { const bool g = gate; reset(); gate = g; }
    }

    // g = tan(pi fc / fs) du filtre f à l'échantillon k (enveloppe, bus de modulation, suivi de clavier, matrice)
    inline float cutoffG (int f, int k, const SynthParams::FilterSettings& fs, float contourOct, float bus, bool cutMod, const VoiceScratch& s) const
    {
        float cutOct = s.logCut[f][k] + s.env[fs.envSrc][k] * contourOct + bus + s.kbdOct[f][k];
        if (cutMod) cutOct += s.modCut[f][k];
        return VoiceFilter::coeff (std::exp2 (clampf (cutOct, 3.3f, 14.6f)), sampleRate);
    }

    // Déclenchement des sources (toutes les rangées, tous les unissons) sans remise de phase
    void sourcesNoteOn (float vel, float pitch, bool resetPhase)
    {
        for (auto& row : osc) for (auto& o : row) o.noteOn ({ vel, pitch, 0.0, resetPhase });
    }

    // Démarrage effectif d'une note (immédiat, ou différé par AUTO DAMP)
    void beginNote (int midiNote, float vel, float fromPitch, bool retrigger, bool wasActive, bool fresh,
                    const SynthParams& p, const LfoPhases& lfoPh)
    {
        kbdNote = midiNote; velocity = vel;
        targetPitch  = (float) midiNote;
        currentPitch = (fromPitch >= 0.0f) ? fromPitch : targetPitch;

        if (! wasActive)
        {
            // phases d'oscillateur aléatoires : épaisseur naturelle (sauf DRIFT = 0 : accord déterministe)
            for (int u = 0; u < kMaxUnison; ++u)
                for (int o = 0; o < kNumOscillators; ++o)
                {
                    osc[u][o].select (p.osc[o].src.type);
                    {
                    const double ph = (p.drift <= 0.0005f && u == 0) ? 0.0 : (double) rng.unipolar();   // même tirage qu'avant
                    osc[u][o].noteOn ({ vel, (float) midiNote, p.osc[o].rndPhase ? ph : 0.0, true });
                }
                }
            for (int f = 0; f < kNumFilters; ++f) { filtL[f].reset(); filtR[f].reset(); }
        }
        else sourcesNoteOn (vel, (float) midiNote, false);   // redéclenchement : la phase est conservée

        if (fresh) { loudEnv.kill(); filterEnv.kill(); env3.kill(); for (auto& e : envX) e.kill(); }   // après AUTO DAMP : la nouvelle note part de zéro

        if (retrigger || ! wasActive)
        {
            lfo.start (lfoPh.v[0], rng.next());
            lfo2.start (lfoPh.v[1], rng.next());
            lfoX[0].start (lfoPh.v[2], rng.next());
            lfoX[1].start (lfoPh.v[3], rng.next());
        }
        loudEnv.noteOn (retrigger);
        filterEnv.noteOn (retrigger);
        env3.noteOn (retrigger);
        for (auto& e : envX) e.noteOn (retrigger);

        if (! primed) { primeSmoothers (p); primed = true; }
    }

    void primeSmoothers (const SynthParams& p)
    {
        for (int f = 0; f < kNumFilters; ++f) { sLogCut[f] = std::log2 (std::max (20.0f, p.flt[f].cutoff)); sRes[f] = p.flt[f].res; }
        for (int o = 0; o < kNumOscillators; ++o) sVol[o] = p.osc[o].on ? p.osc[o].level * p.osc[o].level : 0.0f;
        sNoise = p.noiseOn ? p.noiseLevel * p.noiseLevel : 0.0f;
        sFb = 1.2f * p.feedback * p.feedback;
    }

    // Dérive analogique : chaque oscillateur de chaque unisson dérive lentement (± 8 cents × DRIFT)
    void updateDrift (float drift, int U, int numSamples)
    {
        driftCounter += numSamples;
        const bool newTarget = driftCounter > (int) (sampleRate * 0.25f);
        if (newTarget) driftCounter = 0;
        const float k = std::min (1.0f, (float) numSamples / (sampleRate * 0.4f));
        const float maxCents = 8.0f * drift;
        for (int u = 0; u < U; ++u)
            for (int o = 0; o < kNumOscillators; ++o)
            {
                if (drift <= 0.0005f) { driftCurrent[u][o] = 0.0f; driftTarget[u][o] = 0.0f; driftRatio[u][o] = 1.0f; continue; }
                if (newTarget) driftTarget[u][o] = rng.bipolar() * maxCents;
                driftCurrent[u][o] += (driftTarget[u][o] - driftCurrent[u][o]) * k;
                driftRatio[u][o] = std::exp2 (driftCurrent[u][o] / 1200.0f);
            }
    }

    float sampleRate = 44100.0f;
    Rng rng;
    int note = -1, kbdNote = -1; float velocity = 1.0f; bool gate = false; uint64_t age = 0;
    float currentPitch = 60.0f, targetPitch = 60.0f;

    // AUTO DAMP
    bool damping = false, pendingCancel = false;
    float dampGain = 1.0f, dampStep = 0.05f;
    int pendNote = -1; float pendVel = 1.0f, pendFrom = -1.0f; LfoPhases pendLfo;

    OscSource osc[kMaxUnison][kNumOscillators];
    float driftRatio[kMaxUnison][kNumOscillators] {}, driftCurrent[kMaxUnison][kNumOscillators] {}, driftTarget[kMaxUnison][kNumOscillators] {};
    int driftCounter = 0;

    VoiceFilter filtL[kNumFilters], filtR[kNumFilters];
    Envelope filterEnv, loudEnv, env3, envX[1];
    Lfo lfo, lfo2, lfoX[2];
    PinkFilter pinkL, pinkR;
    float mixPeak = 0.0f;
    float lastOutL = 0.0f, lastOutR = 0.0f, fbXL = 0.0f, fbYL = 0.0f, fbXR = 0.0f, fbYR = 0.0f, fbHpCoef = 0.9993f, sFb = 0.0f;

    float smoothCoef = 0.01f, sLogCut[kNumFilters] = { 13.0f, 13.0f, 13.0f, 13.0f }, sRes[kNumFilters] = {}, sVol[kNumOscillators] {}, sNoise = 0.0f;
    bool primed = false;
};
} // namespace plexis
