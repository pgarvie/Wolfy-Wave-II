// Rend une démo audio des tables d'usine (balayage de POSITION, puis mode PPG) -> .wav 16 bits stéréo
//   g++ -O2 -std=c++17 -ISource tools/render_wavetable_demo.cpp -o render_demo && ./render_demo demo.wav
#include "dsp/SynthEngine.h"
#include "dsp/wavetable/WavetableLibrary.h"
#include <cstdio>
using namespace plexis;

static void wr32 (FILE* f, uint32_t v) { std::fwrite (&v, 4, 1, f); }
static void wr16 (FILE* f, uint16_t v) { std::fwrite (&v, 2, 1, f); }

int main (int argc, char** argv)
{
    const float sr = 48000.0f; const int blk = 64;
    SynthEngine e; e.prepare (sr);
    SourceData sd[2];
    struct Sec { int table; bool ppg; };
    const Sec secs[] = { { 0, false }, { 7, false }, { 14, false }, { 19, false }, { 21, false }, { 22, false }, { 29, false }, { 7, true }, { 29, true } };
    std::vector<float> L, R;
    for (const Sec& s : secs)
    {
        for (auto& d : sd) d.wavetable.store (WavetableLibrary::instance().factory (s.table));
        SynthParams p;
        for (int o = 0; o < 2; ++o)
        {
            p.osc[o].src.type = SourceType::Wavetable; p.osc[o].src.resetParams(); p.osc[o].src.data = &sd[o];
            p.osc[o].src.p[WavetableParam::Character] = s.ppg ? 1.0f : 0.0f; p.osc[o].level = 0.8f; p.osc[o].on = true; p.osc[o].range = kRange8;
        }
        p.osc[1].freq = 0.12f; p.osc[2].on = false; p.osc[3].on = false;
        p.noiseOn = false; p.cutoff = 16000.0f; p.resonance = 0.0f; p.contourAmount = 0.0f;
        p.loudEnv = { 0.01f, 0.2f, 1.0f, 0.3f }; p.polyphony = 4; p.unisonVoices = 3; p.unisonDetune = 0.25f; p.spread = 0.6f; p.drift = 0.1f;
        p.chorus1 = true; p.volume = 0.8f; p.limiter = true;
        e.setParams (p);
        e.noteOn (45, 0.9f); e.noteOn (52, 0.8f);
        const int total = (int) (3.2f * sr), nBlocks = total / blk;
        for (int b = 0; b < nBlocks; ++b)
        {
            const float pos = std::min (1.0f, (float) b / (float) (nBlocks - (int) (0.4f * sr / blk)));      // balayage 0 -> 1 puis tenue
            for (int o = 0; o < 2; ++o) p.osc[o].src.p[WavetableParam::Position] = pos;
            e.setParams (p);
            std::vector<float> l ((size_t) blk), r ((size_t) blk); e.render (l.data(), r.data(), blk);
            L.insert (L.end(), l.begin(), l.end()); R.insert (R.end(), r.begin(), r.end());
        }
        e.noteOff (45); e.noteOff (52);
        for (int b = 0; b < (int) (0.5f * sr / blk); ++b) { std::vector<float> l ((size_t) blk), r ((size_t) blk); e.render (l.data(), r.data(), blk); L.insert (L.end(), l.begin(), l.end()); R.insert (R.end(), r.begin(), r.end()); }
    }
    float pk = 0; for (size_t i = 0; i < L.size(); ++i) pk = std::max ({ pk, std::abs (L[i]), std::abs (R[i]) });
    const float g = pk > 0 ? 0.7f / pk : 1.0f;
    FILE* f = std::fopen (argc > 1 ? argv[1] : "demo.wav", "wb"); const uint32_t n = (uint32_t) L.size(), bytes = n * 4;
    std::fwrite ("RIFF", 1, 4, f); wr32 (f, 36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f); wr32 (f, 16); wr16 (f, 1); wr16 (f, 2); wr32 (f, 48000); wr32 (f, 48000 * 4); wr16 (f, 4); wr16 (f, 16);
    std::fwrite ("data", 1, 4, f); wr32 (f, bytes);
    for (size_t i = 0; i < L.size(); ++i) { wr16 (f, (uint16_t) (int16_t) std::lround (std::clamp (L[i] * g, -1.0f, 1.0f) * 32767.0f)); wr16 (f, (uint16_t) (int16_t) std::lround (std::clamp (R[i] * g, -1.0f, 1.0f) * 32767.0f)); }
    std::fclose (f); std::printf ("%.1f s, crete avant normalisation %.3f\n", (double) n / 48000.0, (double) pk); return 0;
}
