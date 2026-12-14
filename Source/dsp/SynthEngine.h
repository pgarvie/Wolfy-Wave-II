// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  SynthEngine.h : allocation des voix (POLY 1–12 voix, MONO avec ou sans LEGATO),
//                  portamento, pédale de maintien, effets (DISTORTION ×2, CHORUS),
//                  étage de sortie (A-440, VOLUME, LIMITER), rendu stéréo.
//  Chaîne : voix -> somme -> DISTORTION (domaine ×2) -> décimation -> CHORUS ->
//           A-440 -> VOLUME -> LIMITER
// =============================================================================
#pragma once
#include "Voice.h"
#include "Decimator.h"
#include "Effects.h"
#include <array>
#include <vector>
#include <memory>

namespace plexis
{
class SynthEngine
{
public:
    static constexpr int   kOversample   = 2;
    static constexpr int   kMaxChunk     = 256;    // taille de sous-bloc à la fréquence de l'hôte
    static_assert (kMaxChunk * kOversample <= VoiceScratch::kBlock, "VoiceScratch trop petit pour un sous-bloc");
    static constexpr float kInternalGain = 0.5f;   // marge avant l'étage de sortie
    static constexpr float kLimiterCeiling = 0.98f;
    static constexpr float kTuneToneLevel  = 0.35f;

    void prepare (float sr)
    {
        sampleRate = sr;
        // les voix tournent à 2× la fréquence de l'hôte (anti-repliement osc + filtre saturé)
        for (int v = 0; v < kMaxPolyphony; ++v) voices[v].prepare (sr * kOversample, 0x9E3779B9u * (uint32_t) (v + 1));
        osL.assign (kMaxChunk * kOversample, 0.0f);
        osR.assign (kMaxChunk * kOversample, 0.0f);
        decL.reset(); decR.reset();
        dist.prepare (sr * kOversample);
        chorus.prepare (sr);
        limiterGain = 1.0f;
        limiterRelease = onePoleCoef (0.12f, sr);
        tonePhase = 0.0;
        allNotesOff (true);
    }

    static constexpr int getLatencySamples() { return HalfbandDecimator::latencyBaseSamples(); }

    void setParams (const SynthParams& p)
    {
        if (p.voiceMode != params.voiceMode) allNotesOff (false); // évite les notes bloquées au changement de mode
        params = p;
        dist.setParams (p.distOn, p.distAmount, p.distTone, p.distLevel);
        chorus.setParams (p.chorus1, p.chorus2, p.chorusRate, p.chorusMix);
    }
    const SynthParams& getParams() const { return params; }

    // ---- MIDI --------------------------------------------------------------
    void noteOn (int note, float vel)
    {
        note = std::max (0, std::min (127, note));
        removeFromStack (note);
        if (stackSize < (int) noteStack.size()) noteStack[stackSize++] = { note, vel };
        sustained[note] = false;

        if (params.voiceMode == VoiceMode::Poly) polyNoteOn (note, vel);
        else                                     monoNoteOn (note, vel);
        lastPitch = (float) note;
    }

    void noteOff (int note)
    {
        note = std::max (0, std::min (127, note));
        if (sustainPedal) { sustained[note] = true; removeFromStack (note); if (params.voiceMode != VoiceMode::Poly) monoAfterRemove (note); return; }
        removeFromStack (note);

        if (params.voiceMode == VoiceMode::Poly)
        {
            for (auto& v : voices) if (v.isGateOn() && v.getNote() == note) v.release();
        }
        else monoAfterRemove (note);
    }

    void setSustain (bool down)
    {
        sustainPedal = down;
        if (! down)
        {
            for (int n = 0; n < 128; ++n)
                if (sustained[n])
                {
                    sustained[n] = false;
                    if (! isInStack (n))
                        for (auto& v : voices) if (v.isGateOn() && v.getNote() == n) v.release();
                }
        }
    }

    void allNotesOff (bool hardKill)
    {
        stackSize = 0;
        for (auto& s : sustained) s = false;
        for (auto& v : voices) { if (hardKill) v.kill(); else v.release(); }
    }

    void setPitchBend (float bipolar) { mods.pitchBend = clampf (bipolar, -1.0f, 1.0f); }
    void setModWheel  (float unipolar) { mods.modWheel = clampf (unipolar, 0.0f, 1.0f); }
    void setAftertouch (float unipolar) { mods.aftertouch = clampf (unipolar, 0.0f, 1.0f); }

    // ---- Rendu ---------------------------------------------------------------
    void render (float* outL, float* outR, int numSamples)
    {
        for (int start = 0; start < numSamples; start += kMaxChunk)
        {
            const int n  = std::min (kMaxChunk, numSamples - start);
            const int n2 = n * kOversample;
            std::fill (osL.begin(), osL.begin() + n2, 0.0f);
            std::fill (osR.begin(), osR.begin() + n2, 0.0f);
            for (auto& v : voices)
            {
                v.render (osL.data(), osR.data(), n2, params, mods, *scratch);
                mixerPeak = std::max (mixerPeak, v.consumeMixPeak());
            }
            // marge interne puis DISTORTION, dans le domaine suréchantillonné
            for (int i = 0; i < n2; ++i)
            {
                float l = osL[(size_t) i] * kInternalGain, r = osR[(size_t) i] * kInternalGain;
                dist.process (l, r);
                osL[(size_t) i] = l; osR[(size_t) i] = r;
            }
            decL.process (osL.data(), outL + start, n);
            decR.process (osR.data(), outR + start, n);
        }

        // LFO global (phase "libre" partagée au déclenchement)
        globalLfoPhase += (double) params.lfoRateHz / sampleRate * numSamples;
        globalLfoPhase -= std::floor (globalLfoPhase);
        globalLfo2Phase += (double) params.lfo2RateHz / sampleRate * numSamples;
        globalLfo2Phase -= std::floor (globalLfo2Phase);
        for (int k = 0; k < 2; ++k)
        {
            globalLfoXPhase[k] += (double) params.lfoXRateHz[k] / sampleRate * numSamples;
            globalLfoXPhase[k] -= std::floor (globalLfoXPhase[k]);
        }

        processOutput (outL, outR, numSamples);
    }

    int getNumActiveVoices() const
    {
        int n = 0; for (auto& v : voices) n += v.isActive() ? 1 : 0; return n;
    }

    // Crête du mélangeur depuis le dernier appel (voyant OVERLOAD de l'interface)
    float consumeMixerPeak() { const float p = mixerPeak; mixerPeak = 0.0f; return p; }

private:
    struct HeldNote { int note; float vel; };

    // CHORUS -> A-440 -> VOLUME -> LIMITER
    void processOutput (float* L, float* R, int n)
    {
        const double toneInc = 440.0 / (double) sampleRate;

        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            chorus.process (l, r);
            if (params.a440)
            {
                const float tone = kTuneToneLevel * std::sin (kTwoPi * (float) tonePhase);
                l += tone; r += tone;
            }
            tonePhase += toneInc; if (tonePhase >= 1.0) tonePhase -= 1.0;

            l *= params.volume; r *= params.volume;

            if (params.limiter)
            {
                const float peak = std::max (std::abs (l), std::abs (r));
                const float target = (peak > kLimiterCeiling) ? kLimiterCeiling / peak : 1.0f;
                if (target < limiterGain) limiterGain = target;                    // attaque instantanée
                else                      limiterGain += (1.0f - limiterGain) * limiterRelease;
                limiterGain = std::min (limiterGain, target);                      // jamais au-dessus de la cible de cet échantillon
                l *= limiterGain; r *= limiterGain;
            }
            else limiterGain = 1.0f;

            L[i] = l; R[i] = r;
        }
    }

    // nombre de voix utilisables en POLY : tronque l'allocation sans couper les voix en cours
    int polyLimit() const { return std::max (1, std::min (kMaxPolyphony, params.polyphony)); }

    void polyNoteOn (int note, float vel)
    {
        const float from = (params.glide > 0.0005f && lastPitch >= 0.0f) ? lastPitch : -1.0f;
        const int N = polyLimit();

        // 1) même note déjà en jeu -> on la redéclenche
        for (auto& v : voices)
            if (v.isActive() && v.getNote() == note) { v.start (note, vel, from, true, ++stamp, params, lfoPhases()); return; }

        // 2) voix libre (parmi les N premières)
        for (int i = 0; i < N; ++i)
            if (! voices[i].isActive()) { voices[i].start (note, vel, from, true, ++stamp, params, lfoPhases()); return; }

        // 3) vol de voix : la plus ancienne relâchée, sinon la plus ancienne
        Voice* best = nullptr;
        for (int i = 0; i < N; ++i) if (! voices[i].isGateOn() && (! best || voices[i].getAge() < best->getAge())) best = &voices[i];
        if (! best) for (int i = 0; i < N; ++i) if (! best || voices[i].getAge() < best->getAge()) best = &voices[i];
        best->start (note, vel, from, true, ++stamp, params, lfoPhases());
    }

    void monoNoteOn (int note, float vel)
    {
        Voice& v = voices[0];
        const bool legato = params.legato;
        if (v.isGateOn())
        {
            // note chevauchante : sans LEGATO on redéclenche, avec LEGATO on glisse sans redéclencher
            v.glideTo (note, vel, ! legato, params.glide <= 0.0005f);
        }
        else
        {
            const float from = (params.glide > 0.0005f && v.isActive() && lastPitch >= 0.0f) ? lastPitch : -1.0f;
            v.start (note, vel, from, true, ++stamp, params, lfoPhases());
        }
    }

    void monoAfterRemove (int removedNote)
    {
        Voice& v = voices[0];
        if (! v.isGateOn() || v.getNote() != removedNote) return;
        if (stackSize > 0)
        {
            const HeldNote prev = noteStack[stackSize - 1];
            const bool legato = params.legato;
            v.glideTo (prev.note, prev.vel, ! legato, params.glide <= 0.0005f);
            lastPitch = (float) prev.note;
        }
        else if (! sustainPedal) v.release();
    }

    void removeFromStack (int note)
    {
        int w = 0;
        for (int r = 0; r < stackSize; ++r) if (noteStack[r].note != note) noteStack[w++] = noteStack[r];
        stackSize = w;
    }
    bool isInStack (int note) const
    {
        for (int r = 0; r < stackSize; ++r) if (noteStack[r].note == note) return true;
        return false;
    }

    float sampleRate = 44100.0f;
    SynthParams params;
    GlobalMods mods;
    std::array<Voice, kMaxPolyphony> voices;
    std::array<HeldNote, 128> noteStack {};
    int stackSize = 0;
    std::array<bool, 128> sustained {};
    bool sustainPedal = false;
    float lastPitch = -1.0f;
    uint64_t stamp = 0;
    double globalLfoPhase = 0.0, globalLfo2Phase = 0.0, globalLfoXPhase[2] = { 0.0, 0.0 };
    LfoPhases lfoPhases() const { LfoPhases l; l.v[0] = globalLfoPhase; l.v[1] = globalLfo2Phase; l.v[2] = globalLfoXPhase[0]; l.v[3] = globalLfoXPhase[1]; return l; }
    std::vector<float> osL, osR;
    std::unique_ptr<VoiceScratch> scratch = std::make_unique<VoiceScratch>();   // tampons du rendu par blocs (partagés par les voix)
    HalfbandDecimator decL, decR;
    Distortion dist;
    Chorus chorus;

    // étage de sortie
    float limiterGain = 1.0f, limiterRelease = 0.001f;
    double tonePhase = 0.0;
    float mixerPeak = 0.0f;
};
} // namespace plexis
