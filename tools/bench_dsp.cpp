// Benchmark DSP de Wolfy Wave II : accord de 8 voix + unison 7 + WARP, temps moyen et pics par bloc.
// g++ -std=c++17 -O2 -ISource tools/bench_dsp.cpp -o bench_dsp && ./bench_dsp [ref.bin]
// Écrit la sortie dans le fichier (sinon bench_ref.bin) pour comparaison A/B avec un autre build.
#include "dsp/SynthEngine.h"
#include "dsp/wavetable/WavetableLibrary.h"
#include <chrono>
#include <cstdio>
#include <vector>
#include <algorithm>
using namespace plexis;
int main (int argc, char** argv)
{
    const float SR = 48000.0f; const int B = 256;
    SynthEngine e; e.prepare (SR);
    SynthParams p;
    SourceData sd; sd.wavetable.store (WavetableLibrary::instance().factory (0));
    for (int o = 0; o < 4; ++o)
    {
        p.osc[o].on = true; p.osc[o].level = 0.7f;
        p.osc[o].src.type = SourceType::Wavetable; p.osc[o].src.resetParams(); p.osc[o].src.data = &sd;
        p.osc[o].src.p[WavetableParam::Position] = 0.4f;
        p.osc[o].src.p[WavetableParam::WarpMode] = (float) (o == 0 ? kWarpBendPlus : o == 1 ? kWarpPwm : o == 2 ? kWarpMirror : kWarpSync);
        p.osc[o].src.p[WavetableParam::WarpAmt] = 0.5f;
        p.osc[o].freq = (o == 3) ? 12.0f : 0.0f;
    }
    p.polyphony = 12; p.unisonVoices = 7; p.unisonDetune = 0.5f; p.spread = 0.8f;
    for (int f = 0; f < kNumFilters; ++f) { p.flt[f].on = true; p.flt[f].cutoff = 2500.0f; p.flt[f].res = 0.3f; p.flt[f].contour = 0.4f; }
    p.lfoRateHz = 3.0f; p.lfo2RateHz = 0.7f;
    p.mod.slot[0] = { 0, modDestFiltCut (0), 0.3f };
    p.mod.slot[1] = { 1, modDestFiltCut (1), 0.3f };
    p.mod.slot[2] = { 2, modDestOsc (0, 2), 0.3f };
    p.chorus1 = true; p.distOn = true; p.distAmount = 0.3f;
    e.setParams (p);
    const int notes[8] = { 36, 48, 55, 60, 64, 67, 71, 74 };
    for (int n : notes) e.noteOn (n, 0.9f);
    std::vector<float> L (B), R (B), all;
    std::vector<double> t;
    const int blocks = 48000 * 8 / B;
    for (int b = 0; b < blocks + 40; ++b)
    {
        auto a = std::chrono::steady_clock::now();
        e.render (L.data(), R.data(), B);
        auto c = std::chrono::steady_clock::now();
        if (b >= 40) t.push_back (std::chrono::duration<double, std::micro> (c - a).count());
        if (b < 400) { all.insert (all.end(), L.begin(), L.end()); all.insert (all.end(), R.begin(), R.end()); }
    }
    std::sort (t.begin(), t.end());
    double mean = 0; for (double x : t) mean += x; mean /= (double) t.size();
    const double budget = B / SR * 1e6;
    std::printf ("blocs %zu | budget %.0f us/bloc | moyenne %.0f us (%.1f %%) | p50 %.0f | p99 %.0f | max %.0f us (%.1f %%)\n",
        t.size(), budget, mean, 100 * mean / budget, t[t.size() / 2], t[(size_t) (t.size() * 0.99)], t.back(), 100 * t.back() / budget);
    FILE* f = std::fopen (argc > 1 ? argv[1] : "bench_ref.bin", "wb"); std::fwrite (all.data(), 4, all.size(), f); std::fclose (f);
}
