// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  AnalogSource.h : source « Virtual Analog » (moteur PolyBLEP de Monty) derrière ISource.
//  P1 = forme d'onde (0..5), P2 = SHAPE (0..1). Comportement identique à Monty v1.0.0.
// =============================================================================
#pragma once
#include "ISource.h"

namespace plexis
{
class AnalogSource final : public ISource
{
public:
    SourceType getType() const override { return SourceType::Analog; }
    void prepare (double) override {}
    void reset (double phase) override { osc.reset (phase); }

    // La phase est tirée au hasard par la voix (épaisseur naturelle) ; un redéclenchement la conserve.
    void noteOn (const NoteOnInfo& info) override { if (info.resetPhase) osc.reset (info.startPhase); }
    void noteOff() override {}

    void render (const SourceRenderIO& io) override
    {
        const int wi = std::max (0, std::min ((int) Waveform::NumWaves - 1, (int) std::lround (io.paramConst[AnalogParam::Waveform])));
        const Waveform w = (Waveform) wi;
        const float* shapeArr = io.params[AnalogParam::Shape];
        const float  shapeK   = io.paramConst[AnalogParam::Shape];

        for (int i = 0; i < io.n; ++i)
        {
            if (io.syncIn != nullptr && io.syncIn[i]) osc.hardSync (io.syncFrac[i], io.incr[i]);
            bool wrapped = false; double frac = 0.0;
            io.out[i] = osc.process (w, shapeArr ? shapeArr[i] : shapeK, io.incr[i], wrapped, frac);
            if (io.wrapOut != nullptr)     io.wrapOut[i] = wrapped ? 1 : 0;
            if (io.wrapFracOut != nullptr) io.wrapFracOut[i] = frac;
        }
    }

private:
    Oscillator osc;
};
} // namespace plexis
