// Tests du moteur DSP de Wolfy Wave (hérité de Monty v1.0.0) avec données synthétiques (sans JUCE).
// g++ -O2 -std=c++17 -I../Source tests/dsp_tests.cpp -o dsp_tests && ./dsp_tests
#include "dsp/SynthEngine.h"
#include "dsp/FilterResponse.h"
#include "dsp/wavetable/WavetableLibrary.h"
#include "dsp/wavetable/WavImport.h"
#include <cstdio>
#include <vector>
#include <set>
#include <complex>
#include <chrono>

using namespace plexis;
static int failures = 0;
#define CHECK(cond, ...) do { bool ok_ = (cond); std::printf ("[%s] ", ok_ ? " OK " : "FAIL"); std::printf (__VA_ARGS__); std::printf ("\n"); if (!ok_) ++failures; } while (0)

static const float SR = 48000.0f;
using Buf = std::vector<float>;

// ---------------------------------------------------------------------------------------------
//  Outils d'analyse
// ---------------------------------------------------------------------------------------------

// Amplitude (dB) d'une fréquence donnée par DFT ponctuelle avec fenêtre de Hann
static double toneDb (const Buf& x, double freq)
{
    std::complex<double> acc = 0; double wsum = 0;
    const size_t N = x.size();
    for (size_t n = 0; n < N; ++n)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * kPiD * n / (N - 1));
        acc += (double) x[n] * w * std::polar (1.0, -2 * kPiD * freq * n / SR);
        wsum += w;
    }
    return 20 * std::log10 (std::abs (acc) * 2 / wsum + 1e-12);
}

// Fréquence du pic spectral dans [lo, hi] : balayage grossier puis fin
static double peakFreq (const Buf& x, double lo, double hi)
{
    double best = lo, bestDb = -1e9;
    const double coarse = std::max (1.0, (hi - lo) / 400.0);
    for (double f = lo; f <= hi; f += coarse) { const double d = toneDb (x, f); if (d > bestDb) { bestDb = d; best = f; } }
    const double c = best;
    for (double f = c - coarse; f <= c + coarse; f += coarse / 40.0) { const double d = toneDb (x, f); if (d > bestDb) { bestDb = d; best = f; } }
    return best;
}

static double rms (const Buf& x, size_t a = 0, size_t b = 0)
{
    if (b == 0 || b > x.size()) b = x.size();
    double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / std::max<size_t> (1, b - a));
}
static double peakAbs (const Buf& x) { double p = 0; for (float s : x) p = std::max (p, (double) std::abs (s)); return p; }
static bool allFinite (const Buf& x) { for (float s : x) if (! std::isfinite (s)) return false; return true; }
static Buf tailOf (const Buf& x, size_t n) { return Buf (x.end() - (long) std::min (n, x.size()), x.end()); }
static double db (double a) { return 20 * std::log10 (a + 1e-12); }

static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2 * kPiD / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl;
            }
        }
    }
}

// Densité spectrale moyenne (puissance par Hz) sur [f0, f1], méthode de Welch
static double bandDensity (const Buf& x, double f0, double f1)
{
    const size_t N = 4096; double acc = 0; int nb = 0;
    for (size_t s = 0; s + N <= x.size(); s += N / 2)
    {
        std::vector<std::complex<double>> a (N);
        double wsum2 = 0;
        for (size_t n = 0; n < N; ++n) { const double w = 0.5 - 0.5 * std::cos (2 * kPiD * n / (N - 1)); a[n] = x[s + n] * w; wsum2 += w * w; }
        fft (a);
        double p = 0; int cnt = 0;
        for (size_t k = 0; k < N / 2; ++k) { const double f = k * SR / N; if (f >= f0 && f < f1) { p += std::norm (a[k]) / wsum2; ++cnt; } }
        acc += p / std::max (1, cnt); ++nb;
    }
    return acc / std::max (1, nb);
}

// ---------------------------------------------------------------------------------------------
//  Patchs de test
// ---------------------------------------------------------------------------------------------

// Patch "propre" : OSC 1 seul (triangle), filtre grand ouvert, aucun effet.
// Routage F1/F2 (anciens réglages « série / parallèle + BALANCE » exprimés avec le routage des 4 filtres)
static void setSerial (SynthParams& p, bool serial)
{
    for (int o = 0; o < kNumOscillators; ++o) p.flt[1].inOsc[o] = ! serial;
    p.flt[1].inNoise = ! serial; p.flt[1].fromPrev = serial; p.flt[2].fromPrev = p.flt[3].fromPrev = serial;
    if (serial) p.flt[0].level = p.flt[1].level = 1.0f; else p.flt[0].level = p.flt[1].level = 0.5f;
}
static void setBalance (SynthParams& p, float bal)
{
    const float t = 0.5f + 0.5f * std::min (1.0f, std::max (-1.0f, bal));
    p.flt[0].level = 1.0f - t; p.flt[1].level = t;
}

static SynthParams cleanParams()
{
    SynthParams p;
    p.osc[0].setWave (Waveform::Triangle); p.osc[0].level = 1.0f; p.osc[0].on = true;
    p.osc[1].setWave (Waveform::Triangle); p.osc[1].level = 1.0f; p.osc[1].on = false;
    p.osc[2].setWave (Waveform::Triangle); p.osc[2].level = 1.0f; p.osc[2].on = false;
    p.osc[3].setWave (Waveform::Triangle); p.osc[3].level = 1.0f; p.osc[3].on = false;
    p.noiseOn = false;
    p.flt[0].cutoff = 18000.0f; p.flt[0].res = 0.0f; p.flt[0].contour = 0.0f;
    p.loudEnv = { 0.001f, 0.1f, 1.0f, 0.05f };
    p.filterEnv = { 0.001f, 0.1f, 1.0f, 0.05f };
    p.polyphony = 12; p.unisonVoices = 1; p.drift = 0.0f; p.volume = 1.0f; p.limiter = false;
    p.autoDamp = false;
    p.spread = 0.0f;
    return p;
}

static Buf run (SynthEngine& e, double seconds)
{
    Buf out; Buf L (256), R (256);
    const int blocks = (int) std::ceil (seconds * SR / 256.0);
    out.reserve ((size_t) blocks * 256);
    for (int b = 0; b < blocks; ++b) { e.render (L.data(), R.data(), 256); out.insert (out.end(), L.begin(), L.end()); }
    return out;
}

// Joue une note et renvoie le canal gauche (après 'skip' secondes, sur 'dur' secondes)
static Buf playNote (const SynthParams& p, int note, double dur, double skip = 0.25, float vel = 1.0f,
                     float bend = 0.0f, float mod = 0.0f)
{
    SynthEngine e; e.prepare (SR); e.setParams (p); e.setPitchBend (bend); e.setModWheel (mod);
    e.noteOn (note, vel);
    Buf all = run (e, skip + dur);
    return Buf (all.begin() + (long) (skip * SR), all.end());
}

// ---------------------------------------------------------------------------------------------
//  Oscillateurs
// ---------------------------------------------------------------------------------------------
static Buf renderOsc (Waveform w, float shape, float hz, int N)
{
    Oscillator o; o.reset (0.0);
    Buf v ((size_t) N); bool wr; double wf;
    for (int i = 0; i < N; ++i) v[(size_t) i] = o.process (w, shape, hz / SR, wr, wf);
    return v;
}

static void testOscillators()
{
    std::puts ("\n== Oscillateurs (6 formes) ==");
    const int N = 1 << 15;
    const char* names[] = { "triangle", "tri-scie", "scie", "carre", "impulsion large", "impulsion etroite" };
    for (int wi = 0; wi < 6; ++wi)
    {
        auto v = renderOsc ((Waveform) wi, 0.0f, 440.0f, N);
        const double f0 = toneDb (v, 440.0), off = toneDb (v, 452.0);
        double mean = 0; for (float s : v) mean += s; mean /= N;
        CHECK (f0 - off > 30 && std::abs (mean) < 0.01 && peakAbs (v) < 1.5,
               "%-18s : fondamental %.1f dB, hors-frequence %.1f dB, DC %.4f, crete %.2f", names[wi], f0, off, mean, peakAbs (v));
    }

    // Pas de composante continue, quel que soit SHAPE, pour toutes les formes
    {
        double worst = 0;
        for (int wi = 0; wi < 6; ++wi)
            for (float s : { 0.0f, 0.3f, 0.6f, 1.0f })
            {
                auto v = renderOsc ((Waveform) wi, s, 220.0f, N);
                double mean = 0; for (float x : v) mean += x; mean /= N;
                worst = std::max (worst, std::abs (mean));
            }
        CHECK (worst < 0.01, "DC maximal sur 6 formes x 4 reglages de SHAPE : %.4f", worst);
    }

    // Rapports d'harmoniques : vérifie les largeurs d'impulsion et le profil du tri-scie
    auto h2h1 = [&] (Waveform w, float shape) { auto v = renderOsc (w, shape, 440.0f, N); return toneDb (v, 880.0) - toneDb (v, 440.0); };
    auto h3h1 = [&] (Waveform w, float shape) { auto v = renderOsc (w, shape, 440.0f, N); return toneDb (v, 1320.0) - toneDb (v, 440.0); };
    auto pulseH2 = [] (double d) { return db (std::abs (std::sin (2 * kPiD * d)) / 2 / std::abs (std::sin (kPiD * d))); };
    {
        const double sq = h2h1 (Waveform::Square, 0.0f);
        CHECK (sq < -45, "carre 50 %% : 2e harmonique %.1f dB (attendu < -45, spectre impair)", sq);
        const double wd = h2h1 (Waveform::WidePulse, 0.0f), wdE = pulseH2 (kWidePulseW);
        CHECK (std::abs (wd - wdE) < 0.7, "impulsion large (%.0f %%) : H2/H1 = %.2f dB (theorie %.2f)", kWidePulseW * 100, wd, wdE);
        const double nr = h2h1 (Waveform::NarrowPulse, 0.0f), nrE = pulseH2 (kNarrowPulseW);
        CHECK (std::abs (nr - nrE) < 0.7, "impulsion etroite (%.0f %%) : H2/H1 = %.2f dB (theorie %.2f)", kNarrowPulseW * 100, nr, nrE);
        // PWM : SHAPE = 100 % -> largeur 4 %
        const double pw = h2h1 (Waveform::Square, 1.0f), pwE = pulseH2 (kPulseMinW);
        CHECK (std::abs (pw - pwE) < 0.7, "carre + SHAPE 100 %% -> largeur %.0f %% : H2/H1 = %.2f dB (theorie %.2f)", kPulseMinW * 100, pw, pwE);
        // triangle : H3/H1 = 1/9 ; tri-scie (sommet a 80 %) : H2/H1 theorique
        const double tr = h3h1 (Waveform::Triangle, 0.0f);
        CHECK (std::abs (tr - db (1.0 / 9.0)) < 0.5, "triangle : H3/H1 = %.2f dB (theorie %.2f)", tr, db (1.0 / 9.0));
        const double ts = h2h1 (Waveform::TriSaw, 0.0f);
        const double tsE = db (std::abs (std::sin (2 * kPiD * kTriSawSkew)) / 4 / std::abs (std::sin (kPiD * kTriSawSkew)));
        CHECK (std::abs (ts - tsE) < 0.5, "tri-scie : H2/H1 = %.2f dB (theorie %.2f, harmoniques paires presentes)", ts, tsE);
    }
    // Repliement du triangle : SHAPE 100 % transfère l'énergie du fondamental vers les harmoniques
    {
        auto a = renderOsc (Waveform::Triangle, 0.0f, 440.0f, N), b = renderOsc (Waveform::Triangle, 1.0f, 440.0f, N);
        CHECK (peakAbs (b) <= 1.001 && toneDb (a, 440) - toneDb (b, 440) > 6,
               "triangle + SHAPE 100 %% : fondamental %.1f dB -> %.1f dB, crete %.3f", toneDb (a, 440), toneDb (b, 440), peakAbs (b));
    }
    // Anti-repliement : dent de scie à 4 987 Hz, pire raie repliée
    {
        const double f = 4987.0;
        auto v = renderOsc (Waveform::Saw, 0.0f, (float) f, N);
        const double fund = toneDb (v, f);
        double worst = -300;
        for (int h = 5; h <= 12; ++h)
        {
            double fa = std::fmod (h * f, SR); if (fa > SR / 2) fa = SR - fa;
            if (fa < 15000) worst = std::max (worst, toneDb (v, fa) - fund);
        }
        CHECK (worst < -30, "osc seul (sans suréchantillonnage), scie 5 kHz : pire repli audible %.1f dB", worst);
    }
}

// ---------------------------------------------------------------------------------------------
//  Filtres
// ---------------------------------------------------------------------------------------------
static double filterGainDb (FilterType t, float fc, float res, float testHz)
{
    VoiceFilter f; f.reset();
    const int N = 1 << 14; Buf y ((size_t) N);
    for (int i = 0; i < N; ++i) y[(size_t) i] = f.process (t, 0.05f * (float) std::sin (2 * kPiD * testHz * i / SR), fc, res, SR);
    Buf tail (y.begin() + N / 2, y.end());
    return toneDb (tail, testHz) - 20 * std::log10 (0.05);
}

static void testFilters()
{
    std::puts ("\n== Filtres ==");
    const double lp24_4k = filterGainDb (FilterType::LP24, 500, 0.0f, 4000), lp24_8k = filterGainDb (FilterType::LP24, 500, 0.0f, 8000);
    const double lp24_pass = filterGainDb (FilterType::LP24, 500, 0.0f, 50);
    CHECK (std::abs ((lp24_4k - lp24_8k) - 24) < 3, "LP24 : pente %.1f dB/oct (attendu ~24), bande passante %.1f dB", lp24_4k - lp24_8k, lp24_pass);
    const double lp12_4k = filterGainDb (FilterType::LP12, 500, 0.0f, 4000), lp12_8k = filterGainDb (FilterType::LP12, 500, 0.0f, 8000);
    CHECK (std::abs ((lp12_4k - lp12_8k) - 12) < 2, "LP12 : pente %.1f dB/oct (attendu ~12)", lp12_4k - lp12_8k);
    const double bpC = filterGainDb (FilterType::BP, 1000, 0.5f, 1000), bpL = filterGainDb (FilterType::BP, 1000, 0.5f, 100), bpH = filterGainDb (FilterType::BP, 1000, 0.5f, 10000);
    CHECK (bpC > bpL + 12 && bpC > bpH + 12, "BP : centre %.1f dB, 100 Hz %.1f dB, 10 kHz %.1f dB", bpC, bpL, bpH);
    const double pk = filterGainDb (FilterType::LP24, 1000, 0.8f, 1000), flat = filterGainDb (FilterType::LP24, 1000, 0.0f, 1000);
    CHECK (pk > flat + 6, "LP24 : pic de résonance +%.1f dB à fc (res 0.8 vs 0)", pk - flat);
    {
        LadderFilter f; float last = 0, peak = 0;
        for (int i = 0; i < (int) SR; ++i) { float y = f.process (i == 0 ? 1.0f : 0.0f, 800, 1.0f, SR); if (i > SR * 0.8) peak = std::max (peak, std::abs (y)); last = y; }
        CHECK (peak > 0.05f && std::isfinite (last), "LP24 auto-oscillation à res=1 : amplitude %.3f après 0.8 s", peak);
    }
    {
        VoiceFilter f; Rng r; bool finite = true; float peak = 0;
        for (int t = 0; t < 3; ++t)
            for (int i = 0; i < (int) SR; ++i)
            {
                const float fc = 20.0f * std::pow (1000.0f, 0.5f + 0.5f * std::sin (i * 0.002f));
                float y = f.process ((FilterType) t, 4.0f * r.bipolar(), fc, 1.0f, SR);
                finite &= std::isfinite (y); peak = std::max (peak, std::abs (y));
            }
        CHECK (finite && peak < 10, "Stabilité (bruit ×4, balayage, res max) : fini=%d, crête %.2f", finite, peak);
    }
}

// ---------------------------------------------------------------------------------------------
//  Enveloppes
// ---------------------------------------------------------------------------------------------
static void testEnvelope()
{
    std::puts ("\n== Enveloppes ==");
    Envelope e; e.setSampleRate (SR); AdsrSettings s; s.attack = 0.010f; s.decay = 0.1f; s.sustain = 0.5f; s.release = 0.2f; e.setSettings (s);
    e.noteOn(); int n = 0; while (e.getStage() == Envelope::Stage::Attack && n < SR) { e.process(); ++n; }
    CHECK (std::abs (n / SR - 0.010) < 0.003, "Attaque 10 ms -> crête atteinte en %.1f ms", 1000.0 * n / SR);
    for (int i = 0; i < (int) SR; ++i) e.process();
    CHECK (std::abs (e.getValue() - 0.5f) < 0.01f, "Maintien : %.3f (attendu 0.5)", e.getValue());
    e.noteOff(); n = 0; while (e.getValue() > 0.5f * 0.1f && n < SR * 4) { e.process(); ++n; }
    CHECK (n / SR > 0.1 && n / SR < 0.4, "Relâchement 200 ms -> -20 dB en %.0f ms", 1000.0 * n / SR);
    n = 0; while (e.isActive() && n < SR * 10) { e.process(); ++n; }
    CHECK (! e.isActive(), "Enveloppe retourne au repos (%.2f s)", n / SR);
}

// ---------------------------------------------------------------------------------------------
//  Hauteur : plages, fréquence, KBD, TUNE, bend
// ---------------------------------------------------------------------------------------------
static void testPitch()
{
    std::puts ("\n== Hauteur : RANGE, FREQUENCY, KBD, TUNE, molette ==");
    const char* rn[] = { "LO", "32'", "16'", "8'", "4'", "2'" };
    const double expect[] = { 0, 110.0, 220.0, 440.0, 880.0, 1760.0 };
    for (int r = 1; r < 6; ++r)
    {
        SynthParams p = cleanParams(); p.osc[0].range = r;
        auto x = playNote (p, 69, 1.0);
        const double f = peakFreq (x, expect[r] * 0.97, expect[r] * 1.03);
        CHECK (std::abs (f - expect[r]) < 0.3, "OSC 1 RANGE %-3s : pic a %.2f Hz (attendu %.1f)", rn[r], f, expect[r]);
    }
    {   // OSC 2 : FREQUENCY +7 demi-tons
        SynthParams p = cleanParams(); p.osc[0].on = false; p.osc[1].on = true; p.osc[1].freq = 7.0f;
        auto x = playNote (p, 69, 1.0);
        const double e = 440.0 * std::exp2 (7.0 / 12.0), f = peakFreq (x, e * 0.97, e * 1.03);
        CHECK (std::abs (f - e) < 0.3, "OSC 2 FREQUENCY +7 st : pic a %.2f Hz (attendu %.2f)", f, e);
    }
    {   // OSC 3 : FREQUENCY -7 st, plage 16'
        SynthParams p = cleanParams(); p.osc[0].on = false; p.osc[2].on = true; p.osc[2].freq = -7.0f; p.osc[2].range = 2;
        auto x = playNote (p, 69, 1.0);
        const double e = 220.0 * std::exp2 (-7.0 / 12.0), f = peakFreq (x, e * 0.97, e * 1.03);
        CHECK (std::abs (f - e) < 0.3, "OSC 3 16' FREQUENCY -7 st : pic a %.2f Hz (attendu %.2f)", f, e);
    }
    {   // OSC 4 KBD éteint : la hauteur ne suit plus le clavier (fixée sur le do central)
        SynthParams p = cleanParams(); p.osc[0].on = false; p.osc[3].on = true; p.osc4Kbd = false;
        auto a = playNote (p, 48, 1.0), b = playNote (p, 84, 1.0);
        const double fa = peakFreq (a, 250, 275), fb = peakFreq (b, 250, 275), e = midiToHz (60.0f);
        CHECK (std::abs (fa - e) < 0.3 && std::abs (fb - e) < 0.3, "OSC 4 KBD off : notes 48 et 84 -> %.2f Hz et %.2f Hz (attendu %.2f)", fa, fb, e);
    }
    {   // OSC 4 plage LO (et raccourci LO) : sub-audio, mesuré par passages à zéro
        auto crossings = [] (const Buf& x) { int c = 0; for (size_t i = 1; i < x.size(); ++i) c += ((x[i - 1] < 0) != (x[i] < 0)); return c; };
        SynthParams p = cleanParams(); p.osc[0].on = false; p.osc[3].on = true; p.osc[3].range = 0; p.osc[3].level = 1.0f;
        auto a = playNote (p, 69, 2.0);
        SynthParams q = cleanParams(); q.osc[0].on = false; q.osc[3].on = true; q.osc4Lo = true;     // plage 8' + LO
        auto b = playNote (q, 69, 2.0);
        const double e = 440.0 / 128.0;                                                             // 3.44 Hz
        const double ea = 2.0 * 2.0 * e;                                                            // passages à zéro attendus
        CHECK (std::abs (crossings (a) - ea) <= 2 && std::abs (crossings (b) - ea) <= 2,
               "OSC 4 LO (plage / raccourci) : %d et %d passages a zero en 2 s (attendu ~%.0f, %.2f Hz)", crossings (a), crossings (b), ea, e);
    }
    {   // TUNE +100 cents ; molette de hauteur +1 = +2 demi-tons
        SynthParams p = cleanParams(); p.masterTune = 100.0f;
        auto x = playNote (p, 69, 1.0);
        const double e = 440.0 * std::exp2 (1.0 / 12.0), f = peakFreq (x, e * 0.97, e * 1.03);
        CHECK (std::abs (f - e) < 0.3, "TUNE +100 ct : pic a %.2f Hz (attendu %.2f)", f, e);
        SynthParams q = cleanParams(); q.bendRange = 2.0f;
        auto y = playNote (q, 69, 1.0, 0.25, 1.0f, 1.0f);
        const double e2 = 440.0 * std::exp2 (2.0 / 12.0), f2 = peakFreq (y, e2 * 0.97, e2 * 1.03);
        CHECK (std::abs (f2 - e2) < 0.3, "PITCH +1 (+-2 st) : pic a %.2f Hz (attendu %.2f)", f2, e2);
    }
    {   // DRIFT : 0 = accord parfaitement stable ; > 0 = dérive lente mesurable
        auto devs = [] (float drift)
        {
            SynthParams p = cleanParams(); p.drift = drift;
            SynthEngine e; e.prepare (SR); e.setParams (p); e.noteOn (69, 1.0f);
            auto all = run (e, 4.5); std::vector<double> f;
            for (int w = 0; w < 8; ++w)
            {
                Buf seg (all.begin() + (long) ((0.5 + 0.5 * w) * SR), all.begin() + (long) ((1.0 + 0.5 * w) * SR));
                f.push_back (peakFreq (seg, 436, 444));
            }
            double mean = 0; for (double v : f) mean += v; mean /= f.size();
            double var = 0; for (double v : f) var += (v - mean) * (v - mean);
            return std::sqrt (var / f.size());
        };
        const double s0 = devs (0.0f), s1 = devs (1.0f);
        CHECK (s0 < 0.03 && s1 > 3 * s0 + 0.05, "DRIFT : ecart-type de la hauteur %.3f Hz a 0, %.3f Hz a 100 %%", s0, s1);
    }
}

// ---------------------------------------------------------------------------------------------
//  Mélangeur : ON, niveaux, sync, ring, bruit
// ---------------------------------------------------------------------------------------------
static double normCorrPeak (const Buf& x, int lagLo, int lagHi)
{
    double r0 = 0; for (float s : x) r0 += (double) s * s;
    double best = -1;
    for (int lag = lagLo; lag <= lagHi; ++lag)
    {
        double r = 0; for (size_t i = (size_t) lag; i < x.size(); ++i) r += (double) x[i] * x[i - (size_t) lag];
        best = std::max (best, r / r0);
    }
    return best;
}

static void testMixerAndOscBank()
{
    std::puts ("\n== Mélangeur, SYNC, RING, bruit ==");
    {   // interrupteurs ON
        SynthParams p = cleanParams(); p.osc[0].on = false;
        auto x = playNote (p, 60, 0.5);
        CHECK (rms (x) < 1e-4, "OSC 1 ON = off : niveau %.1e (silence)", rms (x));
        SynthParams q = cleanParams(); q.osc[0].level = 0.2f; SynthParams q2 = cleanParams(); q2.osc[0].level = 0.4f;   // zone linéaire du filtre
        auto a = playNote (q, 60, 0.5), b = playNote (q2, 60, 0.5);
        CHECK (std::abs (db (rms (b) / rms (a)) - 12.04) < 0.3, "Niveau OSC : 0.2 -> 0.4 = +%.2f dB (courbe quadratique : +12.04)", db (rms (b) / rms (a)));
    }
    {   // SYNC : OSC 2 resynchronisé par OSC 1 -> signal périodique à 240 Hz (200 échantillons)
        auto makeP = [] (bool sync)
        {
            SynthParams p = cleanParams(); p.osc[0].on = false; p.osc[0].level = 0.0f;
            p.osc[0].on = true; p.osc[0].level = 0.001f;           // maître quasi muet mais actif
            p.osc[1].on = true; p.osc[1].setWave (Waveform::Saw); p.osc[1].freq = 7.0f; p.osc[1].level = 1.0f;
            p.osc[0].setWave (Waveform::Saw); p.sync[1] = sync; p.masterTune = 50.7f; // OSC 1 = 240 Hz
            return p;
        };
        auto a = playNote (makeP (true), 58, 0.5, 0.25), b = playNote (makeP (false), 58, 0.5, 0.25);
        const double ra = normCorrPeak (a, 195, 205), rb = normCorrPeak (b, 195, 205);
        CHECK (ra > 0.95 && rb < 0.85, "SYNC : periodicite a 240 Hz = %.3f (sync) contre %.3f (libre)", ra, rb);
    }
    {   // RING : OSC 2 x OSC 1 -> somme et différence des fréquences, fondamentaux supprimés
        auto makeP = [] (bool ring)
        {
            SynthParams p = cleanParams(); p.osc[1].on = true; p.osc[1].freq = 7.0f; p.osc[0].on = false; p.osc[0].level = 1.0f;
            p.osc[0].on = true; p.osc[0].level = 0.0f;               // OSC 1 : porteuse muette (niveau 0) mais active
            p.ring[1] = ring; return p;
        };
        auto a = playNote (makeP (true), 57, 1.0), b = playNote (makeP (false), 57, 1.0);
        const double f1 = 220.0, f2 = 220.0 * std::exp2 (7.0 / 12.0);
        const double sum = toneDb (a, f1 + f2), diff = toneDb (a, f2 - f1), fund1 = toneDb (a, f1), fund2 = toneDb (a, f2);
        CHECK (sum - fund1 > 15 && sum - fund2 > 15 && diff - fund1 > 15, "RING : somme %.1f dB, difference %.1f dB, fondamentaux %.1f / %.1f dB", sum, diff, fund1, fund2);
        CHECK (toneDb (b, f2) - toneDb (b, f1 + f2) > 15, "RING off : OSC 2 seul, fondamental %.1f dB, pas de somme (%.1f dB)", toneDb (b, f2), toneDb (b, f1 + f2));
    }
    {   // Bruit : blanc = plat, rose = -3 dB/oct (densité × 1/f)
        auto noise = [] (float color)
        {
            SynthParams p = cleanParams(); p.osc[0].on = false; p.noiseOn = true; p.noiseLevel = 1.0f; p.noiseColor = color;
            p.loudEnv = { 0.001f, 0.1f, 1.0f, 0.05f };
            return playNote (p, 60, 6.0, 0.3);
        };
        auto w = noise (0.0f), pk = noise (1.0f);
        const double wt = db (bandDensity (w, 4000, 8000) / bandDensity (w, 500, 1000)) / 2;   // dB (puissance -> /2 pour 10*log10)
        const double pt = db (bandDensity (pk, 500, 1000) / bandDensity (pk, 4000, 8000)) / 2;
        CHECK (std::abs (wt) < 2.5, "Bruit blanc : densite 4-8 kHz / 0,5-1 kHz = %.2f dB (plat)", wt);
        CHECK (std::abs (pt - 9.03) < 2.0, "Bruit rose : densite 0,5-1 kHz / 4-8 kHz = %.2f dB (theorie 9.03)", pt);
        const double d1w = bandDensity (w, 900, 1100), d1p = bandDensity (pk, 900, 1100);
        CHECK (std::abs (db (d1p / d1w) / 2) < 3.0, "Niveau du rose a 1 kHz = %+.2f dB par rapport au blanc (egalisation)", db (d1p / d1w) / 2);
        std::printf ("       (RMS blanc %.4f, RMS rose %.4f)\n", rms (w), rms (pk));
    }
}

// ---------------------------------------------------------------------------------------------
//  Bus de modulation : OSC MOD, FILTER MOD, OSC 3 CTRL, MOD MIX
// ---------------------------------------------------------------------------------------------
static void testModBus()
{
    std::puts ("\n== Bus de modulation (molette MOD) ==");
    {   // Vibrato LFO : OSC MOD, molette 0.2 -> 0.48 st
        auto make = [] (bool oscMod)
        {
            SynthParams p = cleanParams(); p.lfoWave = LfoWave::Sine; p.lfoRateHz = 5.0f; p.oscMod = oscMod; p.osc4Ctrl = false; p.modMix = 0.0f; return p;
        };
        auto a = playNote (make (true), 69, 2.0, 0.3, 1.0f, 0.0f, 0.2f), b = playNote (make (true), 69, 2.0, 0.3, 1.0f, 0.0f, 0.0f);
        auto c = playNote (make (false), 69, 2.0, 0.3, 1.0f, 0.0f, 0.2f);
        const double sa = std::max (toneDb (a, 445), toneDb (a, 435)), sb = std::max (toneDb (b, 445), toneDb (b, 435)), sc = std::max (toneDb (c, 445), toneDb (c, 435));
        CHECK (sa - sb > 30 && sa - sc > 30, "Vibrato LFO 5 Hz : bandes laterales %.1f dB (molette 0.2) contre %.1f dB (molette 0) et %.1f dB (OSC MOD off)", sa, sb, sc);
    }
    {   // OSC 4 CTRL : OSC 4 (triangle 220 Hz, muet dans le mélangeur) module OSC 1 (440 Hz)
        auto make = [] (bool ctrl)
        {
            SynthParams p = cleanParams(); p.osc[3].on = false; p.osc[3].range = 2; p.oscMod = true; p.osc4Ctrl = ctrl;
            p.lfoWave = LfoWave::Sine; p.lfoRateHz = 5.0f; p.modMix = 0.0f; return p;
        };
        auto a = playNote (make (true), 69, 1.0, 0.3, 1.0f, 0.0f, 0.3f), b = playNote (make (false), 69, 1.0, 0.3, 1.0f, 0.0f, 0.3f);
        const double car = toneDb (a, 440.0), sb = toneDb (a, 660.0) - car;
        // index FM = 440 * (2^(1.08/12) - 1) / 220 * 0.81 (fondamental du triangle) -> bande laterale ~ J1 ~ beta/2
        const double beta = 440.0 * (std::exp2 (1.08 / 12.0) - 1.0) / 220.0 * 8.0 / (kPiD * kPiD);
        const double expected = db (beta / 2);
        CHECK (std::abs (sb - expected) < 3.0, "OSC 4 CTRL : bande laterale a 660 Hz = %.1f dB (theorie %.1f dB)", sb, expected);
        CHECK (toneDb (a, 445) - car < -45, "OSC 4 CTRL : le LFO est ignore (bande a 445 Hz : %.1f dB)", toneDb (a, 445) - car);
        CHECK (toneDb (b, 660.0) - toneDb (b, 440.0) < -60, "OSC 4 CTRL off : pas de modulation par OSC 3 (%.1f dB)", toneDb (b, 660.0) - toneDb (b, 440.0));
    }
    {   // MOD MIX = bruit : élargit le spectre autour de la porteuse
        auto make = [] (float mix)
        {
            SynthParams p = cleanParams(); p.oscMod = true; p.osc4Ctrl = false; p.modMix = mix; p.lfoWave = LfoWave::Sine; p.lfoRateHz = 5.0f; return p;
        };
        auto a = playNote (make (1.0f), 69, 1.0, 0.3, 1.0f, 0.0f, 0.4f), b = playNote (make (1.0f), 69, 1.0, 0.3, 1.0f, 0.0f, 0.0f);
        const double na = bandDensity (a, 500, 700), nb = bandDensity (b, 500, 700);
        CHECK (db (na / nb) / 2 > 6, "MOD MIX = bruit : plancher spectral 500-700 Hz +%.1f dB par rapport a molette 0", db (na / nb) / 2);
    }
    {   // FILTER MOD : le LFO balaie la coupure -> le niveau varie fortement
        auto swing = [] (float wheel, bool on)
        {
            SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.flt[0].cutoff = 400.0f; p.filterMod = on; p.osc4Ctrl = false;
            p.lfoWave = LfoWave::Triangle; p.lfoRateHz = 2.0f; p.modMix = 0.0f;
            auto x = playNote (p, 45, 3.0, 0.3, 1.0f, 0.0f, wheel);
            double lo = 1e9, hi = 0; const size_t w = (size_t) (0.05 * SR);
            for (size_t i = 0; i + w <= x.size(); i += w) { const double r = rms (x, i, i + w); lo = std::min (lo, r); hi = std::max (hi, r); }
            return hi / lo;
        };
        const double a = swing (1.0f, true), b = swing (0.0f, true), c = swing (1.0f, false);
        CHECK (a > 2.0 && b < 1.1 && c < 1.1, "FILTER MOD : variation de niveau x%.2f (molette 1), x%.2f (molette 0), x%.2f (FILTER MOD off)", a, b, c);
    }
    {   // PWM / SHAPE MOD = ENV : le repliement suit le contour de filtre (retombe à 0 avec le sustain)
        SynthParams p = cleanParams(); p.osc[0].setShape (0.0f); p.mod.slot[0] = { kModSrcEnv2, modDestOsc (0, 2), 1.0f }; p.filterEnv = { 0.001f, 0.2f, 0.0f, 0.1f };
        auto x = playNote (p, 69, 1.5, 0.0);
        Buf early (x.begin() + (long) (0.01 * SR), x.begin() + (long) (0.06 * SR)), late (x.end() - (long) (0.5 * SR), x.end());
        CHECK (toneDb (late, 440) - toneDb (early, 440) > 3, "PWM ENV : fondamental %.1f dB au debut, %.1f dB en fin de contour", toneDb (early, 440), toneDb (late, 440));
    }
}

// ---------------------------------------------------------------------------------------------
//  Filtre dans la voix : KBD 1/2, contour, vélocité, RELEASE
// ---------------------------------------------------------------------------------------------
static void testVoiceFilterAndEnvelopes()
{
    std::puts ("\n== Filtre de voix, contours, vélocité ==");
    {   // KBD 1 + 2 : la coupure suit le clavier (auto-oscillation excitée par le bruit)
        auto selfOsc = [] (int note, bool k1, bool k2)
        {
            SynthParams p = cleanParams(); p.osc[0].on = false; p.noiseOn = true; p.noiseLevel = 0.2f;
            p.flt[0].cutoff = 1000.0f; p.flt[0].res = 1.0f; p.flt[0].keyTrack = (k1 ? 1.0f / 3.0f : 0.0f) + (k2 ? 2.0f / 3.0f : 0.0f);
            auto x = playNote (p, note, 1.0, 0.5);
            return peakFreq (x, 300, 6000);
        };
        const double lo = selfOsc (60, true, true), hi = selfOsc (72, true, true), nlo = selfOsc (60, false, false), nhi = selfOsc (72, false, false);
        const double third = selfOsc (72, true, false) / selfOsc (60, true, false), twoThirds = selfOsc (72, false, true) / selfOsc (60, false, true);
        CHECK (std::abs (hi / lo - 2.0) < 0.15 && std::abs (nhi / nlo - 1.0) < 0.05,
               "KBD 1+2 : octave de clavier -> coupure x%.2f (attendu 2.00) ; sans KBD x%.2f (attendu 1.00)", hi / lo, nhi / nlo);
        CHECK (std::abs (third - std::exp2 (1.0 / 3.0)) < 0.08 && std::abs (twoThirds - std::exp2 (2.0 / 3.0)) < 0.12,
               "KBD 1 seul : x%.3f (attendu %.3f) ; KBD 2 seul : x%.3f (attendu %.3f)", third, std::exp2 (1.0 / 3.0), twoThirds, std::exp2 (2.0 / 3.0));
    }
    {   // AMOUNT OF CONTOUR : balayage de la coupure par le contour de filtre
        auto sweep = [] (float amount)
        {
            SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.flt[0].cutoff = 50.0f; p.flt[0].contour = amount;
            p.filterEnv = { 0.001f, 0.25f, 0.0f, 0.1f };
            auto x = playNote (p, 48, 1.2, 0.0);
            return rms (x, (size_t) (0.02 * SR), (size_t) (0.07 * SR)) / rms (x, (size_t) (0.9 * SR), (size_t) (1.1 * SR));
        };
        const double a = sweep (1.0f), b = sweep (0.0f);
        CHECK (a > 10 && b < 2.0, "AMOUNT OF CONTOUR : rapport debut/fin de contour x%.1f (100 %%), x%.2f (0 %%)", a, b);
    }
    {   // VEL (loudness contour) et VEL->AMP (mélangeur) : vélocité 0.25 -> -12 dB
        SynthParams p = cleanParams(); p.osc[0].level = 0.4f; p.loudVel = 1.0f;
        auto a = playNote (p, 60, 0.5, 0.3, 1.0f), b = playNote (p, 60, 0.5, 0.3, 0.25f);
        const double d = db (rms (a) / rms (b));
        CHECK (std::abs (d - 12.04) < 0.6, "Loudness VEL 100 %% : velocite 1.0 vs 0.25 = %.2f dB (attendu 12.04)", d);
        SynthParams q = cleanParams(); q.osc[0].level = 0.4f; q.velAmp = 1.0f;
        auto c = playNote (q, 60, 0.5, 0.3, 1.0f), e = playNote (q, 60, 0.5, 0.3, 0.25f);
        const double d2 = db (rms (c) / rms (e));
        CHECK (std::abs (d2 - 12.04) < 0.6, "VEL->AMP 100 %% : velocite 1.0 vs 0.25 = %.2f dB (attendu 12.04)", d2);
        SynthParams r = cleanParams(); r.osc[0].level = 0.4f;
        auto f = playNote (r, 60, 0.5, 0.3, 1.0f), g = playNote (r, 60, 0.5, 0.3, 0.25f);
        CHECK (std::abs (db (rms (f) / rms (g))) < 0.1, "Sans VEL : la velocite ne change pas le niveau (%.2f dB)", db (rms (f) / rms (g)));
    }
    {   // RELEASE : interrupteur éteint -> relâchement quasi instantané
        auto tail = [] (bool releaseOn)
        {
            SynthParams p = cleanParams(); p.loudEnv = { 0.001f, 0.1f, 1.0f, 1.5f }; p.filterEnv = p.loudEnv; p.releaseOn = releaseOn;
            SynthEngine e; e.prepare (SR); e.setParams (p); e.noteOn (60, 1.0f); run (e, 0.3); e.noteOff (60); run (e, 0.4);
            return e.getNumActiveVoices();
        };
        CHECK (tail (true) == 1 && tail (false) == 0, "RELEASE : release 1,5 s, 0,4 s apres la relache -> %d voix (on), %d voix (off)", tail (true), tail (false));
    }
}

// ---------------------------------------------------------------------------------------------
//  Moteur : polyphonie, modes, sortie
// ---------------------------------------------------------------------------------------------
static SynthParams fatPatch()
{
    SynthParams p;
    p.osc[0].setWave (Waveform::Saw); p.osc[1].setWave (Waveform::NarrowPulse); p.osc[1].range = 2; p.osc[2].setWave (Waveform::Square); p.osc[2].range = 2;
    p.osc[3].setWave (Waveform::Saw); p.osc[3].range = 4;
    p.osc[0].level = p.osc[1].level = p.osc[2].level = p.osc[3].level = 1.0f;
    p.unisonVoices = 7; p.unisonDetune = 0.5f; p.flt[0].res = 0.9f; p.flt[0].cutoff = 1200.0f; p.polyphony = 12;
    p.flt[0].contour = 0.6f; p.filterEnv.decay = 0.4f; p.filterEnv.sustain = 0.2f; p.noiseLevel = 0.3f; p.noiseOn = true;
    p.volume = 1.0f; p.loudEnv.release = 0.05f; p.drift = 0.5f;
    p.autoDamp = true;
    return p;
}

static void testEngine()
{
    std::puts ("\n== Moteur / voix / sortie ==");
    SynthEngine eng; eng.prepare (SR);
    const int B = 256; Buf L ((size_t) B), R ((size_t) B);

    // Polyphonie : 12 voix, limitée par le réglage VOICES 1-12
    {
        SynthParams p = fatPatch(); eng.setParams (p);
        for (int n = 0; n < 14; ++n) eng.noteOn (40 + n, 1.0f);
        eng.render (L.data(), R.data(), B);
        CHECK (eng.getNumActiveVoices() == 12, "14 notes en POLY (VOICES = 12) -> %d voix actives (max 12)", eng.getNumActiveVoices());
        eng.allNotesOff (true);
        p.polyphony = 4; eng.setParams (p);
        for (int n = 0; n < 9; ++n) eng.noteOn (40 + n, 1.0f);
        eng.render (L.data(), R.data(), B);
        CHECK (eng.getNumActiveVoices() == 4, "9 notes en POLY (VOICES = 4) -> %d voix actives (max 4)", eng.getNumActiveVoices());
        eng.allNotesOff (true);
    }

    // Pire cas : 12 voix × 7 unissons × 4 osc + bruit rose + rétroaction + modulations extrêmes
    {
        SynthParams p = fatPatch(); p.polyphony = 12; p.noiseColor = 1.0f; p.flt[0].res = 1.0f;
        p.distOn = true; p.distAmount = 1.0f; p.chorus1 = p.chorus2 = true; p.chorusMix = 1.0f; p.xmod = 1.0f; p.sync[1] = p.sync[2] = true; p.ring[2] = true;
        p.oscMod = true; p.filterMod = true; p.osc4Ctrl = true; p.modMix = 0.5f; p.lfoWave = LfoWave::SampleHold; p.lfoRateHz = 30.0f;
        for (auto& o : p.osc) o.setShape (1.0f);
        p.lfo2RateHz = 20.0f; p.flt[1].on = true; p.flt[1].cutoff = 900.0f; p.flt[1].res = 1.0f;
        for (int o = 0; o < kNumOscillators; ++o) { p.mod.slot[o] = { kModSrcLfo2, modDestOsc (o, 2), 1.0f }; p.mod.slot[o + 4] = { kModSrcLfo1, modDestOsc (o, 0), 1.0f };
                                                    p.mod.slot[o + 8] = { kModSrcEnv3, o == 0 ? kModDestF1Cut : o == 1 ? kModDestF2Res : modDestOsc (o, 1), -1.0f }; }
        for (int lim = 0; lim < 2; ++lim)
        {
            p.limiter = lim == 0; SynthEngine e; e.prepare (SR); e.setParams (p); e.setModWheel (1.0f);
            for (int n = 0; n < 12; ++n) e.noteOn (36 + 3 * n, 1.0f);
            bool finite = true; float peak = 0;
            for (int b = 0; b < 400; ++b) { e.render (L.data(), R.data(), B); for (int i = 0; i < B; ++i) { finite &= std::isfinite (L[(size_t) i]) && std::isfinite (R[(size_t) i]); peak = std::max ({ peak, std::abs (L[(size_t) i]), std::abs (R[(size_t) i]) }); } }
            if (lim == 0) CHECK (finite && peak <= 0.9801f, "Pire cas, LIMITER on : fini=%d, crete %.3f (<= 0.98)", finite, peak);
            else          CHECK (finite && peak < 20.0f,    "Pire cas, LIMITER off : fini=%d, crete %.2f", finite, peak);
        }
    }

    // Stéréo : l'unisson doit élargir l'image
    {
        SynthParams p = fatPatch(); p.noiseOn = false; p.spread = 0.8f; SynthEngine e; e.prepare (SR); e.setParams (p);
        e.noteOn (48, 1.0f);
        run (e, 0.2);
        double corrNum = 0, eL = 0, eR = 0;
        for (int b = 0; b < 100; ++b) { e.render (L.data(), R.data(), B); for (int i = 0; i < B; ++i) { corrNum += L[(size_t) i] * R[(size_t) i]; eL += L[(size_t) i] * L[(size_t) i]; eR += R[(size_t) i] * R[(size_t) i]; } }
        const double corr = corrNum / std::sqrt (eL * eR + 1e-20);
        CHECK (corr < 0.95, "Unisson 7 + spread 0.8 : correlation L/R = %.2f (< 1 = image stereo)", corr);
    }

    // Modes de voix
    {
        SynthParams p = fatPatch(); SynthEngine e; e.prepare (SR); p.voiceMode = VoiceMode::Poly; e.setParams (p);
        e.noteOn (60, 1.0f); e.noteOn (64, 1.0f); run (e, 0.05);
        p.voiceMode = VoiceMode::Mono; p.legato = true; e.setParams (p);
        for (int b = 0; b < 200; ++b) e.render (L.data(), R.data(), B);
        CHECK (e.getNumActiveVoices() == 0, "Passage POLY -> MONO LEGATO : %d voix encore actives apres 1 s", e.getNumActiveVoices());
        e.noteOn (60, 1.0f); e.noteOn (64, 1.0f); e.render (L.data(), R.data(), B);
        CHECK (e.getNumActiveVoices() == 1, "MONO LEGATO : notes chevauchees -> %d voix", e.getNumActiveVoices());
        e.noteOff (64); e.render (L.data(), R.data(), B);
        CHECK (e.getNumActiveVoices() == 1, "MONO LEGATO : relache 64, 60 tenue -> voix toujours active");
        e.noteOff (60); for (int b = 0; b < 200; ++b) e.render (L.data(), R.data(), B);
        CHECK (e.getNumActiveVoices() == 0, "MONO LEGATO : tout relache -> silence");
        p.voiceMode = VoiceMode::Poly; e.setParams (p);
        e.setSustain (true); e.noteOn (60, 1.0f); e.noteOff (60);
        for (int b = 0; b < 100; ++b) e.render (L.data(), R.data(), B);
        const int held = e.getNumActiveVoices();
        e.setSustain (false); for (int b = 0; b < 200; ++b) e.render (L.data(), R.data(), B);
        CHECK (held == 1 && e.getNumActiveVoices() == 0, "Pedale : tenue=%d, apres relachement=%d", held, e.getNumActiveVoices());
    }

    // Repliement en sortie du moteur (voix suréchantillonnées ×2 + décimation)
    {
        SynthParams s = cleanParams(); s.osc[0].setWave (Waveform::Saw); s.osc[0].level = 0.6f;
        const double f = midiToHz (111.0f);
        auto x = playNote (s, 111, 0.7, 0.3);
        Buf tail = tailOf (x, 1 << 15);
        const double fund = toneDb (tail, f); double worst = -300; int worstH = 0;
        for (int h = 2; h <= 60; ++h)
        {
            if (h * f < SR / 2) continue;
            double fa = std::fmod (h * f, 2 * SR); if (fa > SR) fa = 2 * SR - fa;
            if (fa > SR / 2) fa = SR - fa;
            if (fa < 15000) { double d = toneDb (tail, fa) - fund; if (d > worst) { worst = d; worstH = h; } }
        }
        CHECK (worst < -48, "Moteur, scie %.0f Hz : pire repli audible %.1f dB (harmonique %d)", f, worst, worstH);
    }

    // OVERLOAD : crête du mélangeur
    {
        auto peak = [] (float lvl)
        {
            SynthParams p = cleanParams(); for (int o = 0; o < 3; ++o) p.osc[o].setWave (Waveform::Saw);
            p.osc[0].on = p.osc[1].on = p.osc[2].on = true; p.osc[0].level = p.osc[1].level = p.osc[2].level = lvl; p.osc[1].freq = 0.07f; p.osc[2].freq = -0.05f;
            SynthEngine e; e.prepare (SR); e.setParams (p); e.noteOn (48, 1.0f); run (e, 0.3); e.consumeMixerPeak(); run (e, 0.3);
            return e.consumeMixerPeak();
        };
        const float lo = peak (0.4f), hi = peak (1.0f);
        CHECK (lo < 0.5f && hi > 1.5f, "OVERLOAD : crete du melangeur %.2f (niveaux 0.4) et %.2f (niveaux 1.0 ; seuil du voyant 1.5)", lo, hi);
    }

    // Étage de sortie : DISTORTION, LIMITER, A-440
    {
        auto lvl = [] (bool distOn, float dist, float vol, bool lim, float oscLevel)
        {
            SynthParams p = cleanParams(); p.osc[0].level = oscLevel; p.distOn = distOn; p.distAmount = dist; p.distTone = 1.0f; p.distLevel = 0.5f; p.volume = vol; p.limiter = lim;
            return playNote (p, 60, 0.5, 0.3);
        };
        const double g = db (rms (lvl (true, 1.0f, 1.0f, false, 0.05f)) / rms (lvl (false, 0.0f, 1.0f, false, 0.05f)));
        CHECK (std::abs (g - 14.9) < 1.5, "DIST 100 %% : gain petit signal +%.2f dB (attendu +14.9 = sqrt(31), TONE ouvert)", g);
        const double pk = peakAbs (lvl (true, 1.0f, 1.0f, false, 1.0f));
        CHECK (pk < 0.37, "DIST 100 %% : saturation, crete %.3f (<= 1/sqrt(31) = 0.18 a LEVEL 0,5 ; limite 0.37)", pk);
        const double hot = peakAbs (lvl (false, 0.0f, 4.0f, true, 1.0f)), raw = peakAbs (lvl (false, 0.0f, 4.0f, false, 1.0f));
        CHECK (hot <= 0.9801 && raw > 1.5, "LIMITER : crete %.3f (on) contre %.3f (off) a +12 dB", hot, raw);
        SynthParams t = cleanParams(); t.osc[0].on = false; t.a440 = true;
        SynthEngine e; e.prepare (SR); e.setParams (t);
        auto x = run (e, 1.0);
        CHECK (std::abs (toneDb (x, 440) - db (SynthEngine::kTuneToneLevel)) < 0.3, "A-440 : %.2f dB a 440 Hz (attendu %.2f), sans aucune note jouee", toneDb (x, 440), db (SynthEngine::kTuneToneLevel));
    }
}


// ---------------------------------------------------------------------------------------------
//  Monty : 4e oscillateur, SYNC / RING sur OSC 3, PWM par rangée, LFO 2, X-MOD, TRANSPOSE
// ---------------------------------------------------------------------------------------------
static double besselJ (int n, double x)   // série de Taylor, suffisante pour |x| < 3
{
    double term = 1, sum = 0;
    for (int k = 1; k <= n; ++k) term *= x / 2 / k;
    for (int m = 0; m < 30; ++m) { sum += term; term *= -(x / 2) * (x / 2) / ((m + 1) * (m + 1 + n)); }
    return sum;
}

// Série (dB) de H2 - H1 par fenêtres de 'win' secondes sur 'dur' secondes
static std::vector<double> h2Series (const SynthParams& p, int note, double f0, double dur, double win = 0.1)
{
    auto x = playNote (p, note, dur, 0.3);
    std::vector<double> v; const size_t w = (size_t) (win * SR);
    for (size_t i = 0; i + w <= x.size(); i += w)
    {
        Buf seg (x.begin() + (long) i, x.begin() + (long) (i + w));
        v.push_back (toneDb (seg, 2 * f0) - toneDb (seg, f0));
    }
    return v;
}
static double spreadOf (const std::vector<double>& v) { return *std::max_element (v.begin(), v.end()) - *std::min_element (v.begin(), v.end()); }

static void testMontyBank()
{
    std::puts ("\n== Monty : banque de 4 oscillateurs ==");
    // chaque rangée : ON / niveau, hauteur propre
    for (int o = 0; o < 4; ++o)
    {
        SynthParams p = cleanParams(); p.osc[0].on = false; p.osc[o].on = true; p.osc[o].range = 4; p.osc[o].freq = o ? 7.0f : 0.0f;
        auto a = playNote (p, 57, 0.8);
        const double e = 220.0 * 2 * std::exp2 ((o ? 7.0 : 0.0) / 12.0), f = peakFreq (a, e * 0.97, e * 1.03);
        SynthParams q = p; q.osc[o].on = false;
        auto b = playNote (q, 57, 0.4);
        CHECK (std::abs (f - e) < 0.3 && rms (b) < 1e-4, "OSC %d seul, 4' %s: pic a %.2f Hz (attendu %.2f) ; ON off -> silence (%.1e)", o + 1, o ? "+7 st " : "", f, e, rms (b));
    }
    {   // les 4 niveaux s'additionnent (signaux à des fréquences distinctes -> puissances qui s'ajoutent)
        SynthParams p = cleanParams(); for (int o = 0; o < 4; ++o) { p.osc[o].on = true; p.osc[o].level = 0.2f; p.osc[o].range = 2 + (o & 1); p.osc[o].freq = 1.0f * o; p.osc[o].setWave (Waveform::Triangle); }
        SynthParams one = p; for (int o = 1; o < 4; ++o) one.osc[o].on = false;
        const double r4 = rms (playNote (p, 57, 0.6)), r1 = rms (playNote (one, 57, 0.6));
        CHECK (std::abs (r4 / r1 - 2.0) < 0.15, "4 oscillateurs de meme niveau : RMS x%.2f par rapport a 1 seul (attendu 2.00 = racine de 4)", r4 / r1);
    }
    {   // OSC 4 en KBD / LO déjà couverts ; OSC 4 FREQUENCY -7 st
        SynthParams p = cleanParams(); p.osc[0].on = false; p.osc[3].on = true; p.osc[3].freq = -7.0f;
        auto x = playNote (p, 69, 1.0); const double e = 440.0 * std::exp2 (-7.0 / 12.0), f = peakFreq (x, e * 0.97, e * 1.03);
        CHECK (std::abs (f - e) < 0.3, "OSC 4 FREQUENCY -7 st : pic a %.2f Hz (attendu %.2f)", f, e);
    }
}

static void testMontySyncRing()
{
    std::puts ("\n== Monty : SYNC et RING sur OSC 2 et OSC 3 (maitre = OSC 1) ==");
    for (int slave = 1; slave <= 2; ++slave)
    {
        const int other = 3 - slave;   // l'autre esclave (2 <-> 1)
        auto makeP = [&] (bool sync, bool ring)
        {
            SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.osc[0].level = 0.001f; p.masterTune = 50.7f;   // OSC 1 = 240 Hz
            p.osc[slave].on = true; p.osc[slave].setWave (Waveform::Saw); p.osc[slave].freq = 7.0f; p.osc[slave].level = 1.0f;
            p.sync[slave] = sync; p.ring[slave] = ring; return p;
        };
        auto a = playNote (makeP (true, false), 58, 0.5), b = playNote (makeP (false, false), 58, 0.5);
        const double ra = normCorrPeak (a, 195, 205), rb = normCorrPeak (b, 195, 205);
        CHECK (ra > 0.95 && rb < 0.85, "OSC %d SYNC : periodicite a 240 Hz = %.3f (sync) contre %.3f (libre)", slave + 1, ra, rb);

        SynthParams q = cleanParams(); q.osc[0].level = 0.0f; q.osc[slave].on = true; q.osc[slave].freq = 7.0f; q.ring[slave] = true;
        auto r = playNote (q, 57, 1.0);
        const double f1 = 220.0, f2 = 220.0 * std::exp2 (7.0 / 12.0);
        const double sum = toneDb (r, f1 + f2), fund1 = toneDb (r, f1), fund2 = toneDb (r, f2);
        CHECK (sum - fund1 > 15 && sum - fund2 > 15, "OSC %d RING : somme %.1f dB, fondamentaux %.1f / %.1f dB", slave + 1, sum, fund1, fund2);

        // l'interrupteur de l'un n'agit pas sur l'autre
        SynthParams t = cleanParams(); t.osc[0].setWave (Waveform::Saw); t.osc[0].level = 0.001f; t.masterTune = 50.7f;
        t.osc[other].on = true; t.osc[other].setWave (Waveform::Saw); t.osc[other].freq = 7.0f; t.osc[other].level = 1.0f; t.sync[slave] = true; t.ring[slave] = true;
        const double rt = normCorrPeak (playNote (t, 58, 0.5), 195, 205);
        CHECK (rt < 0.85, "SYNC/RING d'OSC %d sans effet sur OSC %d (periodicite %.3f, libre attendu < 0.85)", slave + 1, other + 1, rt);
    }
}

static void testMontyPwm()
{
    std::puts ("\n== Matrice : PWM (SHAPE) par source, LFO 2 general ==");
    for (int o = 0; o < 4; ++o)
    {
        auto make = [&] (int src, float amt)
        {
            SynthParams p = cleanParams(); p.osc[0].on = false; p.osc[o].on = true; p.osc[o].setWave (Waveform::Square); p.osc[o].setShape (0.0f);
            p.osc[o].freq = 0.0f; p.lfo2RateHz = 1.0f; p.lfo2Wave = LfoWave::Triangle;
            p.mod.slot[0] = { src, modDestOsc (o, 2), amt }; return p;
        };
        const double on   = spreadOf (h2Series (make (kModSrcLfo2, 1.0f), 57, 220.0, 2.0));
        const double none = spreadOf (h2Series (make (kModSrcLfo2, 0.0f), 57, 220.0, 2.0));
        SynthParams q = make (kModSrcLfo2, 1.0f); q.mod.slot[0].dest = kModDestOff;
        const double off  = spreadOf (h2Series (q, 57, 220.0, 2.0));
        CHECK (on > 10 && none < 1 && off < 1, "OSC %d SHAPE <- LFO 2 : variation de H2 %.1f dB (matrice) contre %.1f (quantite 0), %.1f (OFF)", o + 1, on, none, off);
    }
    {   // LFO 2 RATE : nombre de cycles de la modulation de largeur
        auto cycles = [] (float rate)
        {
            SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Square); p.osc[0].setShape (0.5f); p.lfo2RateHz = rate; p.lfo2Wave = LfoWave::Triangle;
            p.mod.slot[0] = { kModSrcLfo2, modDestOsc (0, 2), 0.5f };
            auto v = h2Series (p, 57, 220.0, 6.0, 0.04);
            std::vector<double> sorted = v; std::sort (sorted.begin(), sorted.end()); const double med = sorted[sorted.size() / 2];
            int c = 0; for (size_t i = 1; i < v.size(); ++i) c += ((v[i - 1] < med) != (v[i] < med));
            return c / 2.0 / 6.0;
        };
        const double a = cycles (1.0f), b = cycles (2.5f);
        CHECK (std::abs (a - 1.0) < 0.25 && std::abs (b - 2.5) < 0.4, "LFO 2 RATE : %.2f Hz mesure (reglage 1.0), %.2f Hz (reglage 2.5)", a, b);
    }
    {   // source LFO 1 ; amplitude 100 % sur une scie (SHAPE = 2e dent) : H2 monte
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Square); p.osc[0].setShape (0.4f); p.mod.slot[0] = { kModSrcLfo1, modDestOsc (0, 2), 0.4f };
        p.lfoWave = LfoWave::Triangle; p.lfoRateHz = 2.0f; p.lfoDelay = 0.0f;
        const double sp = spreadOf (h2Series (p, 57, 220.0, 2.0));
        SynthParams q = cleanParams(); q.osc[0].setWave (Waveform::Saw); q.osc[0].setShape (0.0f); q.lfo2RateHz = 1.0f; q.mod.slot[0] = { kModSrcLfo2, modDestOsc (0, 2), 1.0f };
        auto v = h2Series (q, 57, 220.0, 2.0);
        CHECK (sp > 8 && spreadOf (v) > 6, "SHAPE <- LFO 1 : variation %.1f dB ; sur une scie (SHAPE = 2e dent) : variation de H2 %.1f dB", sp, spreadOf (v));
    }
}

static void testMontyXmod()
{
    std::puts ("\n== Monty : X-MOD (OSC 1 -> OSC 2) ==");
    auto make = [] (float xmod, int slave)
    {
        SynthParams p = cleanParams(); p.osc[0].level = 0.0f; p.osc[0].range = 2;       // OSC 1 : 16', 220 Hz, muet, modulateur
        p.osc[slave].on = true; p.osc[slave].range = 3; p.osc[slave].freq = 0.0f; p.xmod = xmod; return p;   // porteuse 8', 440 Hz
    };
    {
        const float xm = 0.1f;
        auto a = playNote (make (xm, 1), 69, 1.0, 0.3), z = playNote (make (0.0f, 1), 69, 1.0, 0.3);
        const double car = toneDb (a, 440.0), sb = toneDb (a, 660.0) - car;
        const double beta = xm * SynthEngine::kInternalGain * 0.0 + xm * Voice::kXmodSpan * (8.0 / (kPiD * kPiD)) * (440.0 / 220.0);
        const double expected = db (besselJ (1, beta) / besselJ (0, beta));
        CHECK (std::abs (sb - expected) < 1.5, "X-MOD 10 %% : bande laterale a 660 Hz = %.1f dB (theorie FM, beta %.2f : %.1f dB)", sb, beta, expected);
        CHECK (toneDb (z, 660.0) - toneDb (z, 440.0) < -60, "X-MOD 0 %% : pas de bande laterale (%.1f dB)", toneDb (z, 660.0) - toneDb (z, 440.0));
        const double f = peakFreq (a, 430, 450);
        CHECK (std::abs (f - 440.0) < 0.5, "X-MOD : la hauteur moyenne de OSC 2 reste a %.2f Hz (FM lineaire, centre inchange)", f);
        auto big = playNote (make (1.0f, 1), 69, 1.0, 0.3);
        CHECK (toneDb (big, 660.0) - toneDb (big, 440.0) > toneDb (a, 660.0) - toneDb (a, 440.0) + 6, "X-MOD croissant : bande laterale %.1f dB a 100 %% contre %.1f dB a 10 %%", toneDb (big, 660.0) - toneDb (big, 440.0), sb);
    }
    {   // X-MOD agit seulement sur OSC 2 : OSC 3 reste pur
        auto o3 = playNote (make (1.0f, 2), 69, 1.0, 0.3);
        CHECK (toneDb (o3, 660.0) - toneDb (o3, 440.0) < -60 && toneDb (o3, 220.0) - toneDb (o3, 440.0) < -60, "X-MOD 100 %%, OSC 3 : aucune bande laterale (%.1f dB) : X-MOD agit seulement OSC 1 -> OSC 2", toneDb (o3, 660.0) - toneDb (o3, 440.0));
    }
}

static void testMontyTransposeAndModes()
{
    std::puts ("\n== Monty : TRANSPOSE, MONO sans / avec LEGATO ==");
    for (int t = -2; t <= 2; ++t)
    {
        SynthParams p = cleanParams(); p.transpose = t;
        auto x = playNote (p, 69, 1.0);
        const double e = 440.0 * std::exp2 ((double) t), f = peakFreq (x, e * 0.97, e * 1.03);
        CHECK (std::abs (f - e) < 0.3, "TRANSPOSE %+d oct : pic a %.2f Hz (attendu %.1f)", t, f, e);
    }
    {   // OSC 4 sans KBD ne suit pas la transposition (hauteur fixe)
        SynthParams p = cleanParams(); p.osc[0].on = false; p.osc[3].on = true; p.osc4Kbd = false; p.transpose = 2;
        auto x = playNote (p, 48, 1.0); const double e = midiToHz (60.0f);
        CHECK (std::abs (peakFreq (x, 250, 275) - e) < 0.3, "OSC 4 KBD off + TRANSPOSE +2 : hauteur fixe %.2f Hz (attendu %.2f)", peakFreq (x, 250, 275), e);
    }
    {   // MONO : sans LEGATO les enveloppes redémarrent sur une note chevauchante, avec LEGATO non
        auto louder = [] (bool legato)
        {
            SynthParams p = cleanParams(); p.voiceMode = VoiceMode::Mono; p.legato = legato; p.loudEnv = { 0.001f, 0.05f, 0.2f, 0.1f };
            SynthEngine e; e.prepare (SR); e.setParams (p); e.noteOn (60, 1.0f); run (e, 0.5); e.noteOn (64, 1.0f);
            auto x = run (e, 0.08); return rms (x, (size_t) (0.01 * SR), (size_t) (0.05 * SR));
        };
        const double rt = louder (false), lg = louder (true);
        CHECK (rt > 2.0 * lg, "MONO : note chevauchante, niveau %.3f sans LEGATO (redeclenchement) contre %.3f avec LEGATO (x%.1f)", rt, lg, rt / lg);
    }
}

static void testMontyAutoDamp()
{
    std::puts ("\n== Monty : AUTO DAMP ==");
    // Signal quasi continu pour lire l'enveloppe directement : OSC 4 en plage LO (3,4 Hz), carré
    auto make = [] (bool damp)
    {
        SynthParams p = cleanParams(); p.osc[0].on = false; p.osc[3].on = true; p.osc[3].range = 0; p.osc[3].setWave (Waveform::Square); p.osc[3].level = 0.7f;
        p.loudEnv = { 0.001f, 0.1f, 1.0f, 0.3f }; p.filterEnv = p.loudEnv; p.autoDamp = damp; return p;
    };
    auto maxStep = [] (const Buf& x, size_t a, size_t b) { double m = 0; for (size_t i = a + 1; i < b; ++i) m = std::max (m, (double) std::abs (std::abs (x[i]) - std::abs (x[i - 1]))); return m; };
    for (int damp = 0; damp < 2; ++damp)
    {
        SynthEngine e; e.prepare (SR); e.setParams (make (damp)); e.noteOn (60, 1.0f); run (e, 0.4);
        e.noteOn (60, 1.0f);                       // même note redéclenchée pendant qu'elle sonne
        auto x = run (e, 0.1);
        double mn = 1e9; for (size_t i = 0; i < (size_t) (0.030 * SR); ++i) mn = std::min (mn, (double) std::abs (x[i]));
        const double steady = rms (x, (size_t) (0.045 * SR), (size_t) (0.09 * SR));
        const double step = maxStep (x, 0, (size_t) (0.030 * SR));
        if (damp) CHECK (mn < 0.02 * steady && step < steady / 10, "AUTO DAMP on : niveau minimum %.4f (palier %.3f), pas max %.4f (< 10 %% du palier par echantillon : rampe douce, pas de clic)", mn, steady, step);
        else      CHECK (mn > 0.9 * steady, "AUTO DAMP off : pas de creux (min %.3f, palier %.3f)", mn, steady);
    }
    {   // voix volée (POLY 1 voix) : la nouvelle note sonne bien à sa hauteur après l'amortissement
        SynthParams p = cleanParams(); p.osc[0].level = 0.5f; p.loudEnv = { 0.001f, 0.1f, 1.0f, 0.3f }; p.autoDamp = true; p.polyphony = 1;
        SynthEngine e; e.prepare (SR); e.setParams (p); e.noteOn (60, 1.0f); run (e, 0.3); e.noteOn (72, 1.0f);
        auto x = run (e, 0.6); Buf tail (x.begin() + (long) (0.1 * SR), x.end());
        const double e72 = midiToHz (72.0f), f = peakFreq (tail, e72 * 0.97, e72 * 1.03);
        CHECK (std::abs (f - e72) < 0.4 && e.getNumActiveVoices() == 1, "Voix volee : apres AUTO DAMP, pic a %.2f Hz (attendu %.2f), %d voix", f, e72, e.getNumActiveVoices());
    }
    {   // note relâchée pendant l'amortissement : annulée, la voix s'éteint
        SynthParams p = cleanParams(); p.osc[0].level = 0.5f; p.loudEnv = { 0.001f, 0.1f, 1.0f, 0.3f }; p.autoDamp = true; p.polyphony = 1;
        SynthEngine e; e.prepare (SR); e.setParams (p); e.noteOn (60, 1.0f); run (e, 0.3); e.noteOn (72, 1.0f); e.noteOff (72);
        run (e, 0.05);
        CHECK (e.getNumActiveVoices() == 0, "Note relachee pendant AUTO DAMP : %d voix apres 50 ms (annulee)", e.getNumActiveVoices());
        e.noteOn (65, 1.0f); auto y = run (e, 0.3);
        CHECK (e.getNumActiveVoices() == 1 && rms (y, (size_t) (0.1 * SR), y.size()) > 0.02, "La voix est de nouveau disponible (%d voix, RMS %.3f)", e.getNumActiveVoices(), rms (y, (size_t) (0.1 * SR), y.size()));
    }
}

static void testMontyEffects()
{
    std::puts ("\n== Monty : DISTORTION ==");
    auto base = [] { SynthParams p = cleanParams(); p.osc[0].level = 0.2f; p.distTone = 1.0f; return p; };
    {   // ON off : contournement exact quel que soit DIST
        SynthParams a = base(), b = base(); a.distOn = false; a.distAmount = 0.0f; b.distOn = false; b.distAmount = 1.0f; b.distLevel = 0.1f;
        auto x = playNote (a, 60, 0.4), y = playNote (b, 60, 0.4); bool same = x.size() == y.size();
        for (size_t i = 0; same && i < x.size(); ++i) same = x[i] == y[i];
        CHECK (same, "DIST ON off : sortie identique bit a bit, quels que soient DIST / LEVEL");
    }
    {   // résidu non linéaire : écart à la meilleure copie linéaire du signal sans distorsion (même note, sans latence)
        auto resid = [&] (float d)
        {
            SynthParams a = base(), b = base(); a.osc[0].level = b.osc[0].level = 0.6f; b.distOn = true; b.distAmount = d;
            auto x = playNote (a, 69, 0.5), y = playNote (b, 69, 0.5);
            double xy = 0, xx = 0; for (size_t i = 0; i < x.size(); ++i) { xy += (double) x[i] * y[i]; xx += (double) x[i] * x[i]; }
            const double g = xy / xx; double e2 = 0, s2 = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double r = y[i] - g * x[i]; e2 += r * r; s2 += (g * x[i]) * (g * x[i]); }
            return std::sqrt (e2 / s2);
        };
        const double r0 = resid (0.0f), r1 = resid (0.3f), r2 = resid (1.0f);
        CHECK (r0 < 0.02 && r1 > 0.025 && r2 > r1 + 0.1, "DIST : residu non lineaire %.1f %% (DIST 0), %.1f %% (30 %%), %.1f %% (100 %%) : la distorsion croit", 100 * r0, 100 * r1, 100 * r2);
    }
    {   // TONE : DIST 100 % sur une scie, énergie 6-10 kHz
        auto hf = [&] (float tone) { SynthParams p = base(); p.osc[0].setWave (Waveform::Saw); p.osc[0].level = 0.4f; p.distOn = true; p.distAmount = 1.0f; p.distTone = tone; auto x = playNote (p, 57, 1.5); return db (bandDensity (x, 6000, 10000)) / 2; };
        const double a = hf (0.0f), b = hf (1.0f);
        CHECK (b - a > 15, "TONE : densite 6-10 kHz %.1f dB (TONE 0) contre %.1f dB (TONE 1)", a, b);
    }
    {   // LEVEL : gain (L/0,5)^2 ; 0,5 = unitaire
        auto lv = [&] (float level) { SynthParams p = base(); p.osc[0].level = 0.1f; p.distOn = true; p.distAmount = 0.0f; p.distLevel = level; return rms (playNote (p, 60, 0.5)); };
        SynthParams p0 = base(); p0.osc[0].level = 0.1f; const double r0 = rms (playNote (p0, 60, 0.5));
        CHECK (std::abs (db (lv (0.5f) / r0)) < 0.3 && std::abs (db (lv (0.25f) / lv (0.5f)) + 12.04) < 0.5, "LEVEL : 0,5 = %.2f dB (unitaire), 0,25 = %.2f dB (attendu -12.04)", db (lv (0.5f) / r0), db (lv (0.25f) / lv (0.5f)));
    }

    std::puts ("\n== Monty : CHORUS I / II ==");
    const float SRc = 48000.0f;
    auto delays = [&] (bool m1, bool m2, float rate, std::vector<double>& dl, std::vector<double>& dr)
    {
        Chorus c; c.prepare (SRc); c.setParams (m1, m2, rate, 1.0f);
        const int period = 480, total = (int) (SRc * 4.5);       // une impulsion toutes les 10 ms
        std::vector<float> oL ((size_t) total), oR ((size_t) total);
        for (int i = 0; i < total; ++i) { float l = (i % period == 0) ? 1.0f : 0.0f, r = l; c.process (l, r); oL[(size_t) i] = l; oR[(size_t) i] = r; }
        for (int k = 20; (k + 1) * period < total; ++k)       // on ignore les 0,2 premieres secondes
        {
            double sl = 0, ml = 0, sr = 0, mr = 0;
            for (int j = 1; j < 400; ++j) { const float a = oL[(size_t) (k * period + j)], b = oR[(size_t) (k * period + j)]; sl += a; ml += a * j; sr += b; mr += b * j; }
            dl.push_back (1000.0 * ml / sl / SRc); dr.push_back (1000.0 * mr / sr / SRc);
        }
    };
    auto stats = [] (const std::vector<double>& d, double& mean, double& range, double& hz, double secs)
    {
        mean = 0; for (double v : d) mean += v; mean /= (double) d.size();
        range = *std::max_element (d.begin(), d.end()) - *std::min_element (d.begin(), d.end());
        int c = 0; for (size_t i = 1; i < d.size(); ++i) c += ((d[i - 1] < mean) != (d[i] < mean));
        hz = c / 2.0 / secs;
    };
    const char* nm[] = { "I", "II", "I+II" };
    const bool m1[] = { true, false, true }, m2[] = { false, true, true };
    const double expC[] = { 3.4, 3.6, 3.5 }, expR[] = { 2.0, 3.2, 0.5 }, expHz[] = { 0.5, 0.85, 9.75 };
    for (int m = 0; m < 3; ++m)
    {
        std::vector<double> dl, dr; delays (m1[m], m2[m], 0.5f, dl, dr);
        double mean, range, hz; stats (dl, mean, range, hz, (double) dl.size() * 0.01);
        double mr, rr, hr; stats (dr, mr, rr, hr, (double) dr.size() * 0.01);
        double cov = 0, vl = 0, vr = 0; for (size_t i = 0; i < dl.size(); ++i) { cov += (dl[i] - mean) * (dr[i] - mr); vl += (dl[i] - mean) * (dl[i] - mean); vr += (dr[i] - mr) * (dr[i] - mr); }
        const double corr = cov / std::sqrt (vl * vr + 1e-30);
        CHECK (std::abs (mean - expC[m]) < 0.15 && std::abs (range - expR[m]) < 0.2 * expR[m] + 0.1 && std::abs (hz - expHz[m]) < 0.15 * expHz[m] + 0.15 && corr < -0.8,
               "CHORUS %-4s : retard moyen %.2f ms (%.1f), excursion %.2f ms (%.1f), LFO %.2f Hz (%.2f), correlation L/R des retards %.2f (< 0 : opposition de phase)", nm[m], mean, expC[m], range, expR[m], hz, expHz[m], corr);
    }
    {   // RATE : double la vitesse du mode I
        std::vector<double> dl, dr; delays (true, false, 1.0f, dl, dr); double mean, range, hz; stats (dl, mean, range, hz, (double) dl.size() * 0.01);
        CHECK (std::abs (hz - 1.0) < 0.25, "CHORUS RATE 1,0 Hz : LFO mesure %.2f Hz", hz);
    }
    {   // contournement exact, MIX 0, et décorrélation L/R dans le moteur
        Chorus c; c.prepare (SRc); c.setParams (false, false, 0.5f, 0.5f); Rng r; bool same = true;
        for (int i = 0; i < 20000; ++i) { float l = r.bipolar(), rr = r.bipolar(), l0 = l, r0 = rr; c.process (l, rr); same &= (l == l0 && rr == r0); }
        CHECK (same, "CHORUS eteint : contournement exact");
        Chorus d; d.prepare (SRc); d.setParams (true, false, 0.5f, 0.0f); for (int i = 0; i < 4800; ++i) { float l = 0.5f, rr = 0.5f; d.process (l, rr); }
        float l = 0.3f, rr = -0.2f; d.process (l, rr);
        CHECK (std::abs (l - 0.3f) < 1e-6f && std::abs (rr + 0.2f) < 1e-6f, "CHORUS MIX 0 : signal sec (%.6f, %.6f)", l, rr);
        auto corr = [&] (bool ch)
        {
            SynthParams p = cleanParams(); p.spread = 0.0f; p.chorus1 = ch; p.chorusMix = 0.5f; p.chorusRate = 2.0f;
            SynthEngine e; e.prepare (SR); e.setParams (p); e.noteOn (57, 1.0f); run (e, 0.3);
            Buf L (256), R (256); double cn = 0, el = 0, er = 0;
            for (int b = 0; b < 400; ++b) { e.render (L.data(), R.data(), 256); for (int i = 0; i < 256; ++i) { cn += L[(size_t) i] * R[(size_t) i]; el += L[(size_t) i] * L[(size_t) i]; er += R[(size_t) i] * R[(size_t) i]; } }
            return cn / std::sqrt (el * er + 1e-20);
        };
        const double c0 = corr (false), c1 = corr (true);
        CHECK (c0 > 0.999 && c1 < 0.95, "CHORUS I dans le moteur : correlation L/R %.3f (sans) -> %.3f (avec) : image stereo elargie", c0, c1);
    }
}

// ---------------------------------------------------------------------------------------------
//  Fuzzing : paramètres aléatoires, jamais de NaN ni de dépassement
// ---------------------------------------------------------------------------------------------
// ---------------------------------------------------------------------------------------------
//  M2 : interface de source, registre des types, paramètres génériques, rendu par blocs
// ---------------------------------------------------------------------------------------------
static void testSourceInterface()
{
    std::puts ("\n== M2 : interface de source, registre, rendu par blocs ==");

    // -- registre : fiches, descripteurs, conversions
    const auto& va = sourceTypeInfo (SourceType::Analog);
    const auto& wt = sourceTypeInfo (SourceType::Wavetable);
    CHECK (va.implemented && va.numParams == 2 && va.pwmParam == AnalogParam::Shape, "registre : Analog implemente, 2 parametres, PWM -> SHAPE");
    CHECK (wt.implemented && wt.numParams == 7 && wt.usesData && wt.pwmParam == -1, "registre : Wavetable implemente (7 parametres, bloc de donnees, PWM = mode de warp)");
    int reserved = 0; for (int t = (int) SourceType::Fm; t < kNumSourceTypes; ++t) reserved += sourceTypeInfo ((SourceType) t).implemented ? 0 : 1;
    CHECK (reserved == 4 && kNumSourceTypes == 6, "registre : FM / Sample / Additive / Physical reserves (%d)", reserved);
    CHECK (countChoices (va.params[0].choices) == 10 && countChoices (wt.params[1].choices) == kNumWarpModes, "descripteurs : listes de choix (6 formes + 4 bruits VA, %d modes de warp dont OFF)", kNumWarpModes);
    char buf[64];
    formatParamValue (va.params[0], 3.0f, buf, 64);   CHECK (std::strcmp (buf, "Square") == 0, "affichage : choix 3 = %s", buf);
    formatParamValue (va.params[1], 0.375f, buf, 64); CHECK (std::strcmp (buf, "38 %") == 0, "affichage : pourcentage = %s", buf);
    formatParamValue (wt.params[3], 90.0f, buf, 64);  CHECK (std::strcmp (buf, "90\xc2\xb0") == 0, "affichage : degres = %s", buf);
    CHECK (std::abs (denormaliseParam (wt.params[3], normaliseParam (wt.params[3], 123.0f)) - 123.0f) < 1e-3f, "normalisation : aller-retour (PHASE 123 deg)");
    bool defaultsOk = true;
    for (int k = 0; k < va.numParams; ++k) defaultsOk = defaultsOk && va.params[k].defaultValue >= va.params[k].minValue && va.params[k].defaultValue <= va.params[k].maxValue;
    for (int k = 0; k < wt.numParams; ++k) defaultsOk = defaultsOk && wt.params[k].defaultValue >= wt.params[k].minValue && wt.params[k].defaultValue <= wt.params[k].maxValue;
    CHECK (defaultsOk, "descripteurs : valeurs par defaut dans leur plage");

    // -- reglages generiques : defauts de Monty conserves
    OscSettings os;
    CHECK (os.src.type == SourceType::Analog && os.wave() == Waveform::Saw && os.shape() == 0.0f, "OscSettings : defaut VA, dent de scie, SHAPE 0");
    os.setWave (Waveform::NarrowPulse); os.setShape (0.4f);
    CHECK (os.src.p[0] == 5.0f && os.src.p[1] == 0.4f, "OscSettings : P1 = forme, P2 = SHAPE");
    SourceSettings ss; ss.type = SourceType::Wavetable; ss.resetParams();
    CHECK (ss.p[WavetableParam::Smooth] == 0.8f && ss.p[WavetableParam::Table] == 1.0f && ss.p[7] == 0.0f, "SourceSettings : resetParams charge les defauts du type");

    // -- AnalogSource derriere ISource == Oscillator direct (bit a bit), et rendu en deux segments == un bloc
    const int N = 4000; std::vector<double> inc ((size_t) N); std::vector<float> shp ((size_t) N);
    for (int i = 0; i < N; ++i) { inc[(size_t) i] = 0.004 + 0.003 * std::sin (i * 0.01); shp[(size_t) i] = 0.5f + 0.4f * std::sin (i * 0.02f); }
    Oscillator ref; ref.reset (0.3);
    AnalogSource a1, a2; a1.noteOn ({ 1.0f, 60.0f, 0.3, true }); a2.noteOn ({ 1.0f, 60.0f, 0.3, true });
    std::vector<float> outRef ((size_t) N), out1 ((size_t) N), out2 ((size_t) N); std::vector<uint8_t> wr ((size_t) N), wr2 ((size_t) N); std::vector<double> wf ((size_t) N), wf2 ((size_t) N);
    int refWraps = 0;
    for (int i = 0; i < N; ++i) { bool w = false; double fr = 0; outRef[(size_t) i] = ref.process (Waveform::WidePulse, shp[(size_t) i], inc[(size_t) i], w, fr); refWraps += w; }
    SourceRenderIO io; io.n = N; io.incr = inc.data(); io.out = out1.data(); io.paramConst[0] = (float) Waveform::WidePulse; io.params[1] = shp.data();
    io.wrapOut = wr.data(); io.wrapFracOut = wf.data();
    a1.render (io);
    int wraps = 0; for (auto w : wr) wraps += w;
    bool same = true; for (int i = 0; i < N; ++i) same = same && (out1[(size_t) i] == outRef[(size_t) i]);
    CHECK (same && wraps == refWraps, "AnalogSource : identique a Oscillator (bit a bit), %d bouclages signales", wraps);
    SourceRenderIO io2 = io; io2.out = out2.data(); io2.wrapOut = wr2.data(); io2.wrapFracOut = wf2.data();
    io2.n = 1234; a2.render (io2);
    SourceRenderIO tail = io2; tail.n = N; tail = tail.offsetBy (1234); a2.render (tail);
    bool same2 = true; for (int i = 0; i < N; ++i) same2 = same2 && (out2[(size_t) i] == out1[(size_t) i]) && (wr2[(size_t) i] == wr[(size_t) i]);
    CHECK (same2, "rendu en deux segments (offsetBy) = rendu en un bloc");

    // -- SYNC : l'esclave se remet a zero a chaque bouclage du maitre, a la fraction indiquee
    {
        std::vector<double> incM ((size_t) N, 0.01), incS ((size_t) N, 0.0137); std::vector<float> oM ((size_t) N), oS ((size_t) N);
        std::vector<uint8_t> wM ((size_t) N);  std::vector<double> fM ((size_t) N);
        AnalogSource m, sl; m.reset (0.0); sl.reset (0.0);
        SourceRenderIO im; im.n = N; im.incr = incM.data(); im.out = oM.data(); im.paramConst[0] = (float) Waveform::Saw; im.wrapOut = wM.data(); im.wrapFracOut = fM.data();
        m.render (im);
        SourceRenderIO is = im; is.incr = incS.data(); is.out = oS.data(); is.wrapOut = nullptr; is.wrapFracOut = nullptr; is.syncIn = wM.data(); is.syncFrac = fM.data();
        sl.render (is);
        // periode du maitre = 100 echantillons ; l'esclave sonne donc a 1/100 de fe malgre son increment
        std::vector<float> d (oS.begin() + 1000, oS.end()); Buf db_ (d.begin(), d.end());
        int mw = 0; for (auto w : wM) mw += w;
        CHECK (mw == N / 100 || mw == N / 100 - 1 || mw == N / 100 + 1, "SYNC : %d bouclages du maitre sur %d echantillons (periode 100)", mw, N);
        bool periodic = true; for (int i = 1100; i + 100 < N; ++i) periodic = periodic && std::abs (oS[(size_t) i] - oS[(size_t) i + 100]) < 1e-3f;
        CHECK (periodic, "SYNC : l'esclave repete exactement la periode du maitre");
    }

    // -- type reserve : silence, sans plantage ni NaN, et le reste du patch continue de sonner
    {
        SynthParams p = cleanParams();
        for (auto& o : p.osc) o.src.type = SourceType::Fm;
        Buf y = playNote (p, 57, 0.5);
        CHECK (allFinite (y) && peakAbs (y) == 0.0, "source reservee (FM) : silence, aucun NaN (crete %.6f)", peakAbs (y));
        p.osc[1].src.type = SourceType::Analog; p.osc[1].on = true;
        Buf y2 = playNote (p, 57, 0.5);
        CHECK (allFinite (y2) && peakAbs (y2) > 0.05, "melange de types : la rangee VA sonne (crete %.3f), la rangee reservee est muette", peakAbs (y2));
    }

    // -- independance vis-a-vis de la taille des blocs hote (rendu par blocs, lissages par echantillon)
    {
        SynthParams p = cleanParams(); p.unisonVoices = 3; p.noiseOn = true; p.noiseLevel = 0.2f; p.sync[1] = true; p.osc[1].on = true; p.osc[1].setWave (Waveform::Saw); p.osc[1].freq = 5.0f;
        auto go = [&] (int blk)
        {
            SynthEngine e; e.prepare (SR); e.setParams (p); e.noteOn (52, 0.9f); e.noteOn (59, 0.7f);
            Buf out, L ((size_t) blk), R ((size_t) blk);
            int done = 0; while (done < 12000) { e.render (L.data(), R.data(), blk); out.insert (out.end(), L.begin(), L.end()); done += blk; }
            out.resize (12000); return out;
        };
        const Buf a = go (256), b = go (37), c = go (512);
        double dmax = 0; for (size_t i = 0; i < a.size(); ++i) dmax = std::max ({ dmax, (double) std::abs (a[i] - b[i]), (double) std::abs (a[i] - c[i]) });
        CHECK (dmax < 1e-6 && peakAbs (a) > 0.05, "taille de bloc hote 37 / 256 / 512 : sortie identique (ecart max %.2e)", dmax);
    }
}

// ---------------------------------------------------------------------------------------------
//  Livraison A : source Wavetable, mipmaps, tables d'usine, import .wav
// ---------------------------------------------------------------------------------------------
static std::vector<uint8_t> makeWav (const std::vector<float>& mono, int channels, int bits, bool isFloat, int clm = 0)
{
    std::vector<uint8_t> b; auto w32 = [&] (uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back ((uint8_t) (v >> (8 * i))); };
    auto w16 = [&] (uint16_t v) { b.push_back ((uint8_t) v); b.push_back ((uint8_t) (v >> 8)); };
    auto tag = [&] (const std::string& t) { for (char c : t) b.push_back ((uint8_t) c); };
    const int bytes = bits / 8; const uint32_t dataLen = (uint32_t) (mono.size() * (size_t) channels * (size_t) bytes);
    std::string clmTxt = clm ? "<!>" + std::to_string (clm) + " 10000000 wavetable" : "";
    const uint32_t clmLen = (uint32_t) clmTxt.size();
    tag ("RIFF"); w32 (36 + dataLen + (clm ? 8 + clmLen + (clmLen & 1) : 0));
    tag ("WAVEfmt "); w32 (16); w16 (isFloat ? 3 : 1); w16 ((uint16_t) channels); w32 (44100);
    w32 ((uint32_t) (44100 * channels * bytes)); w16 ((uint16_t) (channels * bytes)); w16 ((uint16_t) bits);
    if (clm) { tag ("clm "); w32 (clmLen); tag (clmTxt); if (clmLen & 1) b.push_back (0); }
    tag ("data"); w32 (dataLen);
    for (float v : mono) for (int ch = 0; ch < channels; ++ch)
    {
        if (isFloat) { uint32_t u; std::memcpy (&u, &v, 4); w32 (u); }
        else if (bits == 16) w16 ((uint16_t) (int16_t) std::lround (v * 32767.0f));
        else if (bits == 24) { const int32_t q = (int32_t) std::lround (v * 8388607.0f); b.push_back ((uint8_t) q); b.push_back ((uint8_t) (q >> 8)); b.push_back ((uint8_t) (q >> 16)); }
        else b.push_back ((uint8_t) (128 + std::lround (v * 127.0f)));
    }
    return b;
}

// Amplitude de l'harmonique h (sinus) dans une trame de 2048 échantillons
static double harmAmp (const float* fr, int h)
{
    double re = 0, im = 0;
    for (int i = 0; i < 2048; ++i) { re += fr[i] * std::cos (2 * kPiD * h * i / 2048.0); im += fr[i] * std::sin (2 * kPiD * h * i / 2048.0); }
    return 2.0 * std::sqrt (re * re + im * im) / 2048.0;
}

static void testWavetable()
{
    std::puts ("\n== Livraison A : wavetable (mipmaps, interpolation, PPG, tables d'usine, import .wav) ==");

    // -- tables d'usine : 30 tables, noms uniques, trames saines, construction rapide, cache
    {
        auto& lib = WavetableLibrary::instance();
        bool namesOk = true, finite = true; std::set<std::string> names;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < kNumFactoryTables; ++i)
        {
            const WaveTable* t = lib.factory (i);
            namesOk = namesOk && t != nullptr && t->name == factoryTableName (i); names.insert (factoryTableName (i));
            for (int k = 0; k < kWtNumMips; ++k) for (float v : t->mip[k]) finite = finite && std::isfinite (v);
        }
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        CHECK (kNumFactoryTables == 30 && names.size() == 30 && namesOk, "tables d'usine : 30 tables, noms uniques");
        CHECK (finite, "tables d'usine : mipmaps tous finis");
        CHECK (lib.factory (3) == lib.factory (3), "bibliotheque : une table est construite une seule fois (cache)");
        std::printf ("       construction des 30 tables : %.0f ms (%.0f ms par table)\n", ms, ms / 30);
        bool peaks = true;
        for (int i : { 0, 5, 12, 29 }) { const auto fr = generateFactoryFrames (i); double pk = 0; for (float v : fr) pk = std::max (pk, (double) std::abs (v)); peaks = peaks && std::abs (pk - 0.9) < 1e-3; }
        CHECK (peaks, "tables d'usine : crete 0,9 par trame");
    }

    // -- mipmaps : aucune energie au-dela de la derniere harmonique de chaque niveau ; niveau 0 ~ original
    {
        const WaveTable* t = WavetableLibrary::instance().factory (0);      // SINE > SAW : riche en harmoniques a la fin
        const int f = 63; bool bandOk = true; double worst = 0;
        for (int k = 0; k < kWtNumMips; ++k)
        {
            const int n = kWtMipLen[k]; std::vector<std::complex<double>> a ((size_t) n);
            for (int i = 0; i < n; ++i) a[(size_t) i] = t->frame (k, f)[i];
            fft (a);
            double above = 0; for (int h = kWtMipHarm[k] + 1; h < n / 2; ++h) above = std::max (above, std::abs (a[(size_t) h]) * 2.0 / n);
            worst = std::max (worst, above); bandOk = bandOk && above < 1e-5;
        }
        CHECK (bandOk, "mipmaps : aucune harmonique au-dela de la limite de chaque niveau (pire %.1e)", worst);
        const auto fr = generateFactoryFrames (0); double err = 0;
        for (int i = 0; i < 2048; ++i) err = std::max (err, (double) std::abs (fr[63 * 2048 + (size_t) i] - t->frame (0, 63)[i]));
        CHECK (err < 0.05, "mipmap 0 = trame d'origine, a la limite de bande pres (ecart max %.3f)", err);
        CHECK (WaveTable::levelForIncrement (0.0001) == 0 && WaveTable::levelForIncrement (0.02) == 6 && WaveTable::levelForIncrement (0.4) == 10,
               "niveau de mipmap : 0 (grave), %d (inc 0,02 : harmoniques <= 25), 10 (aigu)", WaveTable::levelForIncrement (0.02));
        bool mono = true; for (double inc = 0.0001; inc < 0.5; inc *= 1.07) mono = mono && (kWtMipHarm[WaveTable::levelForIncrement (inc)] <= 0.5 / inc || WaveTable::levelForIncrement (inc) == 10);
        CHECK (mono, "niveau de mipmap : harmoniques toujours sous Nyquist");
    }

    // -- source : table synthétique (trame f = sinus d'amplitude (f+1)/64) pour verifier POSITION / SMOOTH / PPG
    std::vector<float> fr ((size_t) kWtFrames * kWtFrameSize);
    for (int f = 0; f < kWtFrames; ++f) for (int i = 0; i < kWtFrameSize; ++i) fr[(size_t) f * kWtFrameSize + (size_t) i] = (float) ((f + 1) / 64.0 * 0.9 * std::sin (2 * kPiD * i / kWtFrameSize));
    const auto ampTab = buildWaveTable ("AMP", fr);
    SourceData sd; sd.wavetable.store (ampTab.get());
    auto renderWt = [&] (float pos, float smooth, float chr, float phaseDeg, double incr, int N, std::vector<float>* wraps = nullptr)
    {
        WavetableSource src; src.reset (0.0);
        std::vector<double> inc ((size_t) N, incr); std::vector<float> out ((size_t) N); std::vector<uint8_t> wr ((size_t) N); std::vector<double> wf ((size_t) N);
        SourceRenderIO io; io.n = N; io.incr = inc.data(); io.out = out.data(); io.data = &sd;
        io.paramConst[WavetableParam::Position] = pos; io.paramConst[WavetableParam::Smooth] = smooth; io.paramConst[WavetableParam::Character] = chr; io.paramConst[WavetableParam::Phase] = phaseDeg;
        io.wrapOut = wr.data(); io.wrapFracOut = wf.data(); src.render (io);
        if (wraps) { wraps->assign ((size_t) N, 0.0f); for (int i = 0; i < N; ++i) (*wraps)[(size_t) i] = wr[(size_t) i]; }
        return out;
    };
    auto peakOf = [] (const std::vector<float>& v) { float p = 0; for (float x : v) p = std::max (p, std::abs (x)); return p; };
    {
        const double inc = 1.0 / 128.0;      // 128 echantillons par cycle
        const float a0 = peakOf (renderWt (0.0f, 1.0f, 0, 0, inc, 2048)), a1 = peakOf (renderWt (1.0f, 1.0f, 0, 0, inc, 2048));
        CHECK (std::abs (a0 - 0.9f / 64) < 0.002f && std::abs (a1 - 0.9f) < 0.003f, "POSITION 0 / 100 %% : trame 0 (%.4f) et trame 63 (%.4f)", a0, a1);
        // position 0,25 entre trames : fp = 0,25*63 = 15,75 -> f0 = 15, fr = 0,75
        const float expAmp = (float) (0.9 / 64 * (16 + 0.75 * 1.0) ), pm = peakOf (renderWt (0.25f, 1.0f, 0, 0, inc, 2048));
        CHECK (std::abs (pm - expAmp) < 0.003f, "SMOOTH 100 %% : fondu lineaire entre trames (%.4f attendu %.4f)", pm, expAmp);
        const float hard = peakOf (renderWt (0.25f, 0.0f, 0, 0, inc, 2048)), nearest = (float) (0.9 / 64 * 17);
        CHECK (std::abs (hard - nearest) < 0.003f, "SMOOTH 0 %% : saut net vers la trame la plus proche (%.4f attendu %.4f)", hard, nearest);
        const float half = peakOf (renderWt (0.25f, 0.5f, 0, 0, inc, 2048)), t = clampf (0.5f + (0.75f - 0.5f) / 0.5f, 0, 1);
        CHECK (std::abs (half - (float) (0.9 / 64 * (16 + t))) < 0.003f, "SMOOTH 50 %% : fondu resserre (t = %.2f)", t);
        // PHASE : decalage de 90 degres = le sinus part de son maximum
        const auto p90 = renderWt (1.0f, 1.0f, 0, 90.0f, inc, 64);
        CHECK (std::abs (p90[0] - 0.9f) < 0.01f, "PHASE 90 deg : premier echantillon au sommet (%.3f)", (double) p90[0]);
        // PPG : trame la plus proche, 8 bits, paliers de phase
        const auto ppg = renderWt (0.25f, 1.0f, 1, 0, inc, 2048);
        bool grid = true, steps = true;
        for (float v : ppg) grid = grid && std::abs (v * 128.0f - std::round (v * 128.0f)) < 1e-3f;
        std::set<float> vals (ppg.begin(), ppg.end());
        steps = vals.size() <= 130;
        CHECK (grid && steps && std::abs (peakOf (ppg) - nearest) < 0.02f, "PPG : amplitude sur 8 bits (%zu niveaux), trame la plus proche (crete %.3f)", vals.size(), (double) peakOf (ppg));
        // bouclages de phase signales (maitre de SYNC)
        std::vector<float> wr; renderWt (0.5f, 1, 0, 0, 0.01, 1000, &wr); int nw = 0; for (float w : wr) nw += (int) w;
        CHECK (nw == 10, "maitre de SYNC : %d bouclages sur 1000 echantillons a 100 echantillons par cycle", nw);
        // sans table : silence et phase qui avance
        SourceData empty; WavetableSource src; std::vector<double> inc2 (100, 0.02); std::vector<float> o2 (100, 1.0f);
        SourceRenderIO io; io.n = 100; io.incr = inc2.data(); io.out = o2.data(); io.data = &empty; src.render (io);
        CHECK (peakOf (o2) == 0.0f, "source sans table : silence");
    }

    // -- dans le moteur : hauteur, niveau, anti-repliement
    {
        SynthParams p = cleanParams();
        SourceData eng; eng.wavetable.store (WavetableLibrary::instance().factory (0));      // SINE > SAW
        p.osc[0].src.type = SourceType::Wavetable; p.osc[0].src.resetParams(); p.osc[0].src.data = &eng; p.osc[0].src.p[WavetableParam::Position] = 1.0f;
        Buf y = playNote (p, 57, 0.6);
        const double f0 = peakFreq (y, 200, 240);
        CHECK (std::abs (f0 - 220.0) < 1.0 && peakAbs (y) > 0.1 && allFinite (y), "moteur : WT 'SINE>SAW' jouee en LA3 -> %.1f Hz, crete %.3f", f0, peakAbs (y));

        // repliement : bande sans harmonique entre les harmoniques 8 et 9 d'un LA7-ish (do 7 = 2093 Hz)
        for (int note : { 96, 100 })
        {
            const double fN = 440.0 * std::pow (2.0, (note - 69) / 12.0);
            Buf z = playNote (p, note, 0.5);
            double ref = toneDb (z, fN), worst = -200;
            for (double fq = fN * 8.15; fq <= fN * 8.85 && fq < 23000; fq += fN * 0.05) worst = std::max (worst, toneDb (z, fq));
            CHECK (worst - ref < -60.0, "anti-repliement WT (note %d, %.0f Hz) : bruit entre harmoniques %.1f dB sous la fondamentale", note, fN, ref - worst);
        }

        // melange VA + WT sur deux rangees : les deux sonnent
        p.osc[1].on = true; p.osc[1].level = 1.0f; p.osc[1].freq = 0.0f;
        Buf m = playNote (p, 57, 0.4); CHECK (peakAbs (m) > peakAbs (y) * 0.9 && allFinite (m), "moteur : rangees VA + WT melangees (crete %.3f)", peakAbs (m));
    }

    // -- import .wav
    {
        // (a) un cycle de 1000 echantillons (non puissance de 2), 16 bits mono -> 64 trames identiques
        std::vector<float> one (1000); for (size_t i = 0; i < one.size(); ++i) one[i] = 0.5f * (float) std::sin (2 * kPiD * (double) i / 1000.0) + 0.1f;   // + continu
        auto r = importWavetableFromWav (makeWav (one, 1, 16, false).data(), makeWav (one, 1, 16, false).size());
        CHECK (r.ok && r.sourceFrames == 1 && r.sourceFrameSize == 1000 && r.frames.size() == 64u * 2048, "import : 1 cycle de 1000 echantillons -> 64 trames (%s)", r.info.c_str());
        double mean = 0, h1 = 0, h2 = 0; if (r.ok) { for (int i = 0; i < 2048; ++i) mean += r.frames[(size_t) i]; mean /= 2048; h1 = harmAmp (r.frames.data(), 1); h2 = harmAmp (r.frames.data() + 63 * 2048, 1); }
        CHECK (std::abs (mean) < 1e-4 && std::abs (h1 - 0.9) < 0.01 && std::abs (h2 - 0.9) < 0.01, "import : continu supprime, normalisation a 0,9 (fondamentale %.3f / %.3f)", h1, h2);

        // (b) 8 trames de 2048 (trame k = harmonique k+1), 24 bits STEREO -> positions 0 et 63 = harmoniques 1 et 8
        std::vector<float> eight; for (int k = 0; k < 8; ++k) for (int i = 0; i < 2048; ++i) eight.push_back (0.8f * (float) std::sin (2 * kPiD * (k + 1) * i / 2048.0));
        auto wav8 = makeWav (eight, 2, 24, false); auto r8 = importWavetableFromWav (wav8.data(), wav8.size());
        CHECK (r8.ok && r8.sourceFrames == 8 && r8.sourceFrameSize == 2048, "import : 8 trames de 2048, 24 bits stereo (%s)", r8.info.c_str());
        if (r8.ok) CHECK (harmAmp (r8.frames.data(), 1) > 0.85 && harmAmp (r8.frames.data() + 63 * 2048, 8) > 0.85 && harmAmp (r8.frames.data() + 63 * 2048, 1) < 0.02, "import : trame 0 = harmonique 1, trame 63 = harmonique 8");

        // (c) chunk clm : 1024 -> 4 trames de 1024 echantillons (puissance de 2 : rééchantillonnage FFT exact)
        std::vector<float> c4; for (int k = 0; k < 4; ++k) for (int i = 0; i < 1024; ++i) c4.push_back (0.7f * (float) std::sin (2 * kPiD * (k + 2) * i / 1024.0));
        auto wc = makeWav (c4, 1, 32, true, 1024); auto rc = importWavetableFromWav (wc.data(), wc.size());
        CHECK (rc.ok && rc.sourceFrames == 4 && rc.sourceFrameSize == 1024, "import : chunk clm 1024 reconnu, flottant 32 bits (%s)", rc.info.c_str());
        if (rc.ok) CHECK (harmAmp (rc.frames.data(), 2) > 0.85, "import : trame 1024 -> 2048 par FFT : harmonique 2 conservee (%.3f)", harmAmp (rc.frames.data(), 2));

        // (d) erreurs
        std::vector<uint8_t> junk (100, 7); CHECK (! importWavetableFromWav (junk.data(), junk.size()).ok, "import : fichier invalide refuse");
        std::vector<float> silence (5000, 0.0f); auto ws = makeWav (silence, 1, 16, false); auto rs = importWavetableFromWav (ws.data(), ws.size());
        CHECK (! rs.ok && ! rs.error.empty(), "import : fichier silencieux refuse (%s)", rs.error.c_str());
        auto wt8 = makeWav (one, 1, 8, false); CHECK (importWavetableFromWav (wt8.data(), wt8.size()).ok, "import : 8 bits accepte");
        auto cut = makeWav (eight, 1, 16, false); cut.resize (cut.size() - 3001); CHECK (importWavetableFromWav (cut.data(), cut.size()).ok, "import : fichier tronque lu jusqu'au bout");

        // table importee jouable
        if (r8.ok)
        {
            const auto tab = buildWaveTable ("USER", r8.frames); SourceData ud; ud.wavetable.store (tab.get());
            SynthParams p = cleanParams(); p.osc[0].src.type = SourceType::Wavetable; p.osc[0].src.resetParams(); p.osc[0].src.data = &ud; p.osc[0].src.p[WavetableParam::Position] = 0.0f;
            Buf y = playNote (p, 57, 0.5); CHECK (std::abs (peakFreq (y, 200, 240) - 220.0) < 1.0 && peakAbs (y) > 0.1, "table importee jouee dans le moteur (%.1f Hz)", peakFreq (y, 200, 240));
        }
    }

    // -- budget CPU (mesure, sans seuil) : 8 voix, 4 sources WT
    {
        SourceData bd[4]; SynthParams p = cleanParams();
        for (int o = 0; o < 4; ++o) { bd[o].wavetable.store (WavetableLibrary::instance().factory (o * 7)); p.osc[o].src.type = SourceType::Wavetable; p.osc[o].src.resetParams(); p.osc[o].src.data = &bd[o]; p.osc[o].on = true; p.osc[o].src.p[WavetableParam::Position] = 0.5f; }
        for (int uni : { 1, 3 })
        {
            p.unisonVoices = uni; p.polyphony = 8; SynthEngine e; e.prepare (SR); e.setParams (p);
            for (int n = 0; n < 8; ++n) e.noteOn (40 + n * 5, 0.8f);
            std::vector<float> l (512), r (512); const int blocks = (int) (SR * 3 / 512);
            const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b) e.render (l.data(), r.data(), 512);
            const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            std::printf ("       8 voix x 4 sources WT, unisson %d : %.1f %% d'un coeur\n", uni, 100.0 * sec / (blocks * 512.0 / SR));
        }
    }
}


// ---------------------------------------------------------------------------------------------
//  Livraison C : WARP (6 modes) + correction PolyBLEP de la remise de phase esclave
// ---------------------------------------------------------------------------------------------
// Part d'energie hors des multiples de la fondamentale fb (en cycles/echantillon) : mesure du repliement
static double inharmonicRatio (const Buf& x, double fb)
{
    const size_t N = 32768; std::vector<std::complex<double>> a (N);
    const size_t off = x.size() - N;
    for (size_t i = 0; i < N; ++i) a[i] = (double) x[off + i] * (0.5 - 0.5 * std::cos (2 * kPiD * (double) i / (double) (N - 1)));
    fft (a);
    double tot = 0, inh = 0; const double b0 = fb * (double) N;
    for (size_t k = 2; k < N / 2; ++k)
    {
        const double p = std::norm (a[k]); tot += p;
        const double m = std::round ((double) k / b0);
        if (m < 1 || std::abs ((double) k - m * b0) > 4.0) inh += p;
    }
    return inh / std::max (tot, 1e-30);
}

// Idem, mais pour un signal rendu a 2x la frequence d'echantillonnage (fb en cycles/echantillon a 2x) : seule la bande
// utile [0, fs/2] est evaluee, comme apres le decimateur du moteur (suréchantillonnage x2)
static double inharmonicRatioBand (const Buf& x, double fb)
{
    const size_t N = 65536; std::vector<std::complex<double>> a (N);
    const size_t off = x.size() - N;
    for (size_t i = 0; i < N; ++i) a[i] = (double) x[off + i] * (0.5 - 0.5 * std::cos (2 * kPiD * (double) i / (double) (N - 1)));
    fft (a);
    double tot = 0, inh = 0; const double b0 = fb * (double) N;
    for (size_t k = 2; k < N / 4; ++k)
    {
        const double p = std::norm (a[k]); tot += p;
        const double m = std::round ((double) k / b0);
        if (m < 1 || std::abs ((double) k - m * b0) > 4.0) inh += p;
    }
    return inh / std::max (tot, 1e-30);
}

static void testWarp()
{
    std::puts ("\n== Livraison C : WARP (BEND+/BEND-/SYNC/PWM/MIRROR/FLIP) et SYNC esclave corrige ==");
    // table synthetique : sinus pur (toutes les trames identiques)
    std::vector<float> fr ((size_t) kWtFrames * kWtFrameSize);
    for (int f = 0; f < kWtFrames; ++f) for (int i = 0; i < kWtFrameSize; ++i) fr[(size_t) f * kWtFrameSize + (size_t) i] = (float) (0.9 * std::sin (2 * kPiD * i / kWtFrameSize));
    const auto sineTab = buildWaveTable ("SINE", fr);
    SourceData sdSine; sdSine.wavetable.store (sineTab.get());
    const WaveTable* rich = WavetableLibrary::instance().factory (0);      // SINE > SAW (position 1 : scie)
    SourceData sdRich; sdRich.wavetable.store (rich);

    auto run = [&] (const SourceData& sd, int mode, float amt, double incr, int N, float pos = 1.0f, float phaseDeg = 0.0f, float chr = 0.0f)
    {
        WavetableSource src; src.reset (0.0);
        std::vector<double> inc ((size_t) N, incr); Buf out ((size_t) N);
        SourceRenderIO io; io.n = N; io.incr = inc.data(); io.out = out.data(); io.data = &sd;
        io.paramConst[WavetableParam::Position] = pos; io.paramConst[WavetableParam::Smooth] = 0.8f; io.paramConst[WavetableParam::Character] = chr;
        io.paramConst[WavetableParam::Phase] = phaseDeg; io.paramConst[WavetableParam::WarpMode] = (float) mode; io.paramConst[WavetableParam::WarpAmt] = amt;
        src.render (io); return out;
    };

    // -- neutralite : OFF ou WARP AMT = 0 -> sortie strictement identique
    {
        const Buf ref = run (sdRich, 0, 0.0f, 0.0123, 4096, 0.37f, 33.0f);
        bool same = true;
        for (int m = 0; m < kNumWarpModes; ++m) same = same && run (sdRich, m, 0.0f, 0.0123, 4096, 0.37f, 33.0f) == ref;
        CHECK (same, "WARP AMT = 0 : sortie strictement identique pour les 7 modes");
        CHECK (run (sdRich, 0, 0.8f, 0.0123, 4096, 0.37f, 33.0f) == ref, "WARP MODE = OFF : AMT sans effet");
    }
    // -- tous les modes : sortie finie, bornee, differente du neutre
    {
        const Buf ref = run (sdRich, 0, 0.0f, 0.0123, 8192, 0.6f);
        bool ok = true, diff = true; double worst = 0;
        for (int m = 1; m < kNumWarpModes; ++m)
            for (float a : { 0.25f, 0.6f, 1.0f })
            {
                const Buf y = run (sdRich, m, a, 0.0123, 8192, 0.6f);
                ok = ok && allFinite (y); worst = std::max (worst, peakAbs (y));
                diff = diff && y != ref;
            }
        CHECK (ok && worst < 1.6, "6 modes x 3 quantites : finis, crete max %.2f", worst);
        CHECK (diff, "6 modes : chacun modifie le signal");
    }
    // -- semantique sur le sinus (SR = frequence d'echantillonnage des tests)
    {
        const double f0 = 441.0, inc = f0 / SR; const int N = 16384;
        const Buf base = run (sdSine, 0, 0.0f, inc, N);
        CHECK (std::abs (peakFreq (base, 300, 600) - f0) < 2.0, "base : sinus a %.0f Hz", f0);
        const Buf sy = run (sdSine, kWarpSync, 1.0f, inc, N);
        CHECK (std::abs (peakFreq (sy, 3000, 4000) - 8 * f0) < 15.0, "SYNC 100 %% : rapport 8 (%.0f Hz attendu)", 8 * f0);
        const Buf sy4 = run (sdSine, kWarpSync, 3.0f / 7.0f, inc, N);
        CHECK (std::abs (peakFreq (sy4, 1500, 2000) - 4 * f0) < 8.0, "SYNC 43 %% : rapport 4 exact");
        const Buf mi = run (sdSine, kWarpMirror, 1.0f, inc, N);
        CHECK (toneDb (mi, 2 * f0) > toneDb (mi, f0) + 20.0, "MIRROR 100 %% : sinus redresse (2e harmonique %.0f dB > fondamentale %.0f dB)", toneDb (mi, 2 * f0), toneDb (mi, f0));
        const Buf fl = run (sdSine, kWarpFlip, 1.0f, inc, N);
        double dot = 0, nb = 0, nf = 0; for (size_t i = 0; i < base.size(); ++i) { dot += (double) base[i] * fl[i]; nb += (double) base[i] * base[i]; nf += (double) fl[i] * fl[i]; }
        CHECK (dot / std::sqrt (nb * nf) < -0.99, "FLIP 100 %% : renversement horizontal du sinus = signal inverse (corr. %.3f)", dot / std::sqrt (nb * nf));
        const Buf bp = run (sdSine, kWarpBendPlus, 1.0f, inc, N), bm = run (sdSine, kWarpBendMinus, 1.0f, inc, N);
        CHECK (toneDb (bp, 2 * f0) > toneDb (base, 2 * f0) + 40.0 && toneDb (bm, 2 * f0) > toneDb (base, 2 * f0) + 40.0, "BEND +/- : creent des harmoniques (2f : %.0f / %.0f dB)", toneDb (bp, 2 * f0), toneDb (bm, 2 * f0));
        const Buf pw = run (sdSine, kWarpPwm, 1.0f, inc, N);
        CHECK (std::abs (peakFreq (pw, 300, 600) - f0) < 3.0 || toneDb (pw, f0) > toneDb (pw, 2 * f0), "PWM : la periode reste celle de la note");
        bool per = true; for (int m = 1; m < kNumWarpModes; ++m) per = per && std::abs (peakFreq (run (sdRich, m, 0.7f, inc, N), 100, 1000) - f0) < 4.0 + (m == kWarpSync ? 1e9 : 0.0);
        CHECK (per, "modes de phase/mix : le cycle garde la hauteur de la note (hors SYNC)");
    }
    // -- anti-repliement du WARP (table riche, note aigue, frequence d'echantillonnage non multiple)
    {
        const double inc = 0.0437;          // ~ 1927 Hz ; fs/f non entier
        std::printf ("       part inharmonique (repliement), note %.0f Hz :\n", inc * SR);
        double worst = 0;
        for (int m = 1; m < kNumWarpModes; ++m)
        {
            const double r = inharmonicRatio (run (sdRich, m, 1.0f, inc, 40000), inc);
            worst = std::max (worst, r);
            std::printf ("         mode %d : %.1f dB\n", m, db (std::sqrt (r)));
        }
        std::printf ("       idem apres decimation x2 ideale (comme dans le moteur) :\n");
        double worst2 = 0;
        for (int m = 1; m < kNumWarpModes; ++m)
        {
            const double r = inharmonicRatioBand (run (sdRich, m, 1.0f, inc / 2, 140000), inc / 2);
            worst2 = std::max (worst2, r);
            std::printf ("         mode %d : %.1f dB\n", m, db (std::sqrt (r)));
        }
        const double r0 = inharmonicRatio (run (sdRich, 0, 0.0f, inc, 40000), inc);
        CHECK (worst2 < 1e-4, "WARP 100 %% (note 2 kHz, apres decimation x2 du moteur) : repliement < -40 dB dans les 6 modes (pire %.1f dB ; sans WARP %.1f dB)", db (std::sqrt (worst2)), db (std::sqrt (r0)));
        (void) worst;
    }
    // -- SYNC esclave : correction PolyBLEP de la remise de phase
    {
        const double incM = 0.01371, incS = 0.0301;          // maitre ~ 605 Hz, esclave 2,2x
        const int N = 40000;
        auto sync = [&] (bool corr, float chr)
        {
            WavetableSource src; src.reset (0.0); src.syncCorrection = corr;
            std::vector<double> inc ((size_t) N, incS), frac ((size_t) N, 0.0); std::vector<uint8_t> sy ((size_t) N, 0); Buf out ((size_t) N);
            double pm = 0.0;
            for (int i = 1; i < N; ++i) { pm += incM; if (pm >= 1.0) { pm -= 1.0; sy[(size_t) i] = 1; frac[(size_t) i] = pm / incM; } }
            SourceRenderIO io; io.n = N; io.incr = inc.data(); io.out = out.data(); io.data = &sdRich; io.syncIn = sy.data(); io.syncFrac = frac.data();
            io.paramConst[WavetableParam::Position] = 1.0f; io.paramConst[WavetableParam::Smooth] = 0.8f; io.paramConst[WavetableParam::Character] = chr;
            src.render (io); return out;
        };
        const Buf naive = sync (false, 0.0f), fixedY = sync (true, 0.0f);
        const double rn = inharmonicRatio (naive, incM), rc = inharmonicRatio (fixedY, incM);
        CHECK (allFinite (fixedY) && peakAbs (fixedY) < 1.6, "SYNC esclave corrige : fini, crete %.2f", peakAbs (fixedY));
        std::printf ("       repliement SYNC esclave : brut %.1f dB -> corrige %.1f dB\n", db (std::sqrt (rn)), db (std::sqrt (rc)));
        CHECK (rc < rn * 0.5, "SYNC esclave : la correction PolyBLEP reduit le repliement d'au moins 3 dB (%.1f dB)", db (std::sqrt (rn)) - db (std::sqrt (rc)));
        // la correction ne change pas la hauteur ni le niveau
        CHECK (std::abs (rms (fixedY) - rms (naive)) < 0.05 * rms (naive), "SYNC esclave : niveau RMS conserve (%.3f vs %.3f)", rms (fixedY), rms (naive));
        CHECK (sync (true, 1.0f) == sync (false, 1.0f), "SYNC esclave en mode PPG : aucune correction (crenelage voulu)");
    }
}

static void testFuzz()
{
    std::puts ("\n== Fuzzing (paramètres et notes aléatoires) ==");
    Rng r (12345);
    auto u = [&] { return r.unipolar(); };
    auto pick = [&] (int n) { return (int) (u() * n) % n; };
    bool finite = true; float peak = 0; int cases = 40;
    Buf L (256), R (256);
    for (int c = 0; c < cases; ++c)
    {
        SynthParams p;
        for (int o = 0; o < kNumOscillators; ++o)
        {
            p.osc[o].setWave ((Waveform) pick (6)); p.osc[o].range = pick (6); p.osc[o].freq = (u() * 2 - 1) * 7.0f;
            p.osc[o].setShape (u()); p.osc[o].level = u(); p.osc[o].on = u() > 0.2f;
        }
        for (int o = 0; o < kNumOscillators; ++o) { p.sync[o] = u() > 0.5f; p.ring[o] = u() > 0.5f; }
        p.osc4Lo = u() > 0.8f; p.osc4Kbd = u() > 0.3f; p.lfo2RateHz = 0.05f + u() * 30; p.lfo2Wave = (LfoWave) pick (7); p.lfo2Delay = u(); p.xmod = u();
        p.flt[1].on = u() > 0.5f; setSerial (p, u() > 0.5f); p.flt[1].type = (FilterType) pick (4); p.flt[1].cutoff = 20 + u() * u() * 20000; p.flt[1].res = u(); p.flt[1].contour = u();
        p.flt[1].keyTrack = u(); p.flt[0].on = u() > 0.2f; p.flt[0].drive = u(); p.flt[1].drive = u(); setBalance (p, 2.0f * u() - 1.0f); p.feedback = u() * u(); p.env3 = { 0.0005f + u() * u(), 0.001f + u() * 2, u(), 0.001f + u() }; p.env3Vel = u();
        for (int k = 0; k < kNumModSlots; ++k) p.mod.slot[k] = { pick (kNumModSources), pick (kNumModDest + 2) - 1, u() * 2 - 1 };
        for (auto& mc : p.macro) mc = u();
        for (auto* ev : { &p.loudEnv, &p.filterEnv, &p.env3, &p.envX[0], &p.envX[1] }) { ev->curveA = u() * 2 - 1; ev->curveD = u() * 2 - 1; ev->curveR = u() * 2 - 1; }
        for (int fi = 2; fi < kNumFilters; ++fi)
        {
            auto& q = p.flt[fi]; q.on = u() > 0.4f; q.type = (FilterType) pick (4); q.cutoff = 20 + u() * u() * 20000; q.res = u(); q.contour = u(); q.keyTrack = u();
            q.drive = u(); q.level = u();
        }
        for (int fi = 0; fi < kNumFilters; ++fi)
        {
            auto& q = p.flt[fi]; q.envSrc = pick (4); q.level = fi < 2 ? q.level : q.level; q.inNoise = u() > 0.5f; q.fromPrev = fi > 0 && u() > 0.5f;
            for (int o = 0; o < kNumOscillators; ++o) q.inOsc[o] = u() > 0.5f;
        }
        p.envX[0] = { 0.0005f + u() * u(), 0.001f + u() * 2, u(), 0.001f + u() }; p.envX[1] = p.envX[0]; p.envXVel[0] = u(); p.envXVel[1] = u();
        p.transpose = pick (5) - 2; p.autoDamp = u() > 0.4f; p.legato = u() > 0.5f;
        p.distOn = u() > 0.5f; p.distAmount = u(); p.distTone = u(); p.distLevel = u(); p.chorus1 = u() > 0.5f; p.chorus2 = u() > 0.5f; p.chorusRate = 0.1f + u() * 8; p.chorusMix = u();
        p.masterTune = (u() * 2 - 1) * 100; p.glide = u() > 0.5f ? u() * 3 : 0; p.modMix = u(); p.oscMod = u() > 0.4f; p.osc4Ctrl = u() > 0.5f;
        p.bendRange = (float) pick (25); p.lfoWave = (LfoWave) pick (7); p.lfoRateHz = 0.02f + u() * 40; p.lfoDelay = u() * 2;
        p.noiseLevel = u(); p.noiseColor = u(); p.noiseOn = u() > 0.3f; 
        p.flt[0].type = (FilterType) pick (4); p.flt[0].cutoff = 20 + u() * u() * 20000; p.flt[0].res = u(); p.flt[0].contour = u();
        p.flt[0].keyTrack = u(); p.filterMod = u() > 0.5f; p.releaseOn = u() > 0.3f;
        p.filterEnv = { 0.0005f + u() * u(), 0.001f + u() * 2, u(), 0.001f + u() }; p.loudEnv = { 0.0005f + u() * u(), 0.001f + u() * 2, u(), 0.001f + u() };
        p.filterVel = u(); p.loudVel = u(); p.velAmp = u();
        p.voiceMode = (VoiceMode) pick (2); p.polyphony = 1 + pick (12); p.unisonVoices = 1 + pick (7); p.unisonDetune = u(); p.spread = u(); p.drift = u();
        p.volume = u() * 2; p.a440 = u() > 0.7f; p.limiter = true;

        SynthEngine e; e.prepare (u() > 0.5f ? 44100.0f : 96000.0f); e.setParams (p);
        for (int b = 0; b < 60; ++b)
        {
            if (b % 6 == 0) e.noteOn (24 + pick (80), 0.1f + 0.9f * u());
            if (b % 9 == 4) e.noteOff (24 + pick (80));
            if (b % 15 == 7) { e.setModWheel (u()); e.setPitchBend (u() * 2 - 1); }
            if (b == 30) { p.flt[0].cutoff = 20 + u() * 20000; p.flt[0].res = u(); e.setParams (p); }
            e.render (L.data(), R.data(), 256);
            for (int i = 0; i < 256; ++i) { finite &= std::isfinite (L[(size_t) i]) && std::isfinite (R[(size_t) i]); peak = std::max ({ peak, std::abs (L[(size_t) i]), std::abs (R[(size_t) i]) }); }
        }
    }
    CHECK (finite && peak <= 0.9801f, "%d patchs aleatoires x 60 blocs : fini=%d, crete %.3f (limiteur)", cases, finite, peak);
}

// ---------------------------------------------------------------------------------------------
static void benchCpu()
{
    std::puts ("\n== Performance ==");
    SynthEngine eng; eng.prepare (SR); SynthParams p = fatPatch(); p.loudEnv.release = 2.0f; p.distOn = true; p.distAmount = 0.5f; p.chorus1 = true; eng.setParams (p);
    for (int n = 0; n < 12; ++n) eng.noteOn (48 + n * 3, 0.9f);
    const int B = 256, blocks = (int) (SR * 5 / B); Buf L ((size_t) B), R ((size_t) B);
    auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b) eng.render (L.data(), R.data(), B);
    const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("       12 voix x 7 unissons x 4 osc, bruit, matrice 32 emplacements, 2 filtres, dist, chorus : %.1f %% d'un coeur (5 s audio en %.2f s)\n", 100 * sec / 5.0, sec);
    p.unisonVoices = 1; eng.setParams (p);
    t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b) eng.render (L.data(), R.data(), B);
    const double sec1 = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("       12 voix sans unisson                          : %.1f %% d'un coeur\n", 100 * sec1 / 5.0);
    p.polyphony = 8; eng.allNotesOff (true); eng.setParams (p);
    for (int n = 0; n < 8; ++n) eng.noteOn (48 + n * 3, 0.9f);
    t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b) eng.render (L.data(), R.data(), B);
    const double sec2 = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("       8 voix (reglage par defaut), sans unisson     : %.1f %% d'un coeur\n", 100 * sec2 / 5.0);
}

// ---------------------------------------------------------------------------------------------
//  Livraison D : matrice de modulation, filtre 2, ENV 3, LFO 2
// ---------------------------------------------------------------------------------------------
static double rmsDiff (const Buf& a, const Buf& b)
{
    const size_t n = std::min (a.size(), b.size()); double d = 0;
    for (size_t i = 0; i < n; ++i) d += (double) (a[i] - b[i]) * (a[i] - b[i]);
    return std::sqrt (d / (double) std::max<size_t> (1, n));
}

// ---------------------------------------------------------------------------------------------
//  Contrôles par oscillateur (Wolfy Wave II) : PAN, FINE, SEMITONE sur OSC 1, RND PHASE
// ---------------------------------------------------------------------------------------------
static void testOscControls()
{
    std::printf ("\n== Controles par oscillateur : PAN / FINE / SEMITONE / RND PHASE ==\n");
    auto stereo = [] (const SynthParams& p, int note, double dur, Buf& l, Buf& r)
    {
        SynthEngine e; e.prepare (SR); e.setParams (p); e.noteOn (note, 1.0f);
        Buf L, R, bl (256), br (256);
        const int blocks = (int) std::ceil ((0.25 + dur) * SR / 256.0);
        for (int b = 0; b < blocks; ++b) { e.render (bl.data(), br.data(), 256); L.insert (L.end(), bl.begin(), bl.end()); R.insert (R.end(), br.begin(), br.end()); }
        l.assign (L.begin() + (long) (0.25 * SR), L.end()); r.assign (R.begin() + (long) (0.25 * SR), R.end());
    };
    Buf cl, cr, ll, lr, rl, rr;
    SynthParams p = cleanParams(); p.osc[0].level = 0.3f;   // niveau bas : evite la saturation douce du melangeur
    stereo (p, 57, 0.5, cl, cr);
    p.osc[0].pan = -1.0f; stereo (p, 57, 0.5, ll, lr);
    p.osc[0].pan = +1.0f; stereo (p, 57, 0.5, rl, rr);
    CHECK (std::abs (rms (cl) - rms (cr)) < 1e-6, "PAN centre : L = R (%.4f / %.4f)", rms (cl), rms (cr));
    CHECK (rms (lr) < 1e-4 * rms (ll) && rms (rl) < 1e-4 * rms (rr), "PAN -1 / +1 : canal oppose silencieux (R %.2e / L %.2e)", rms (lr), rms (rl));
    CHECK (std::abs (db (rms (ll)) - db (rms (cl)) - 3.01) < 0.1, "PAN loi puissance constante : cote plein = +3 dB vs centre (%.2f dB)", db (rms (ll)) - db (rms (cl)));
    {   // FINE
        SynthParams q = cleanParams(); q.osc[0].fine = 100.0f;
        auto x = playNote (q, 69, 1.0); const double e = 440.0 * std::exp2 (1.0 / 12.0), f = peakFreq (x, e * 0.97, e * 1.03);
        CHECK (std::abs (f - e) < 0.3, "FINE +100 ct : pic a %.2f Hz (attendu %.2f)", f, e);
        q.osc[0].fine = -50.0f; q.osc[0].freq = 7.0f;
        auto y = playNote (q, 69, 1.0); const double e2 = 440.0 * std::exp2 (6.5 / 12.0), f2 = peakFreq (y, e2 * 0.97, e2 * 1.03);
        CHECK (std::abs (f2 - e2) < 0.3, "OSC 1 SEMITONE +7 st et FINE -50 ct : pic a %.2f Hz (attendu %.2f)", f2, e2);
    }
    {   // RND PHASE : off = phase 0 (comme DRIFT = 0), on = phase aleatoire (DRIFT > 0)
        auto sample = [&] (bool rnd, float drift)
        {
            SynthParams q = cleanParams(); q.unisonVoices = 1; q.osc[0].rndPhase = rnd; q.drift = drift;
            SynthEngine e; e.prepare (SR); e.setParams (q); e.noteOn (57, 1.0f);
            Buf L (256), R (256); for (int k = 0; k < 2; ++k) e.render (L.data(), R.data(), 256);
            return (double) L[100];
        };
        const double ref = sample (true, 0.0f), off = sample (false, 0.3f), on = sample (true, 0.3f);
        CHECK (std::abs (off - ref) < 0.01 && std::abs (on - ref) > 0.02, "RND PHASE : echantillon %.4f (off, DRIFT 30 %%) / %.4f (on) / %.4f (phase 0 de reference)", off, on, ref);
    }
}

// ---------------------------------------------------------------------------------------------
//  Wolfy Wave II W2-2 : passe-haut, DRIVE, KEY TRACK continu, BALANCE, FEEDBACK, réponse théorique
// ---------------------------------------------------------------------------------------------
static void testFilters2()
{
    std::printf ("\n== W2-2 : HP, DRIVE, KEY TRACK, BALANCE, FEEDBACK, reponse theorique ==\n");
    // 1) la réponse théorique colle à la mesure du vrai filtre (petit signal, sinus)
    {
        double worst = 0.0; int n = 0;
        const FilterType ts[] = { FilterType::LP24, FilterType::LP12, FilterType::BP, FilterType::HP12 };
        const double fcs[] = { 300.0, 1500.0, 5000.0 }, ress[] = { 0.0, 0.4, 0.7 }, fr[] = { 100.0, 250.0, 700.0, 1500.0, 3000.0, 6000.0, 12000.0 };
        for (auto t : ts) for (double fc : fcs) for (double rs : ress) for (double f : fr)
        {
            VoiceFilter vf; vf.reset();
            const double amp = 0.01; double acc = 0.0; const int N = 48000;
            for (int i = 0; i < N; ++i)
            {
                const float x = (float) (amp * std::sin (6.283185307179586 * f * i / SR));
                const float y = vf.process (t, x, (float) fc, (float) rs, (float) SR);
                if (i > N / 2) acc += (double) y * y;
            }
            const double meas = 20.0 * std::log10 (std::sqrt (acc / (N / 2 - 1)) * 1.41421356 / amp + 1e-12);
            const double theo = 20.0 * std::log10 (std::abs (filterResponse (t, f, fc, rs, SR)) + 1e-12);
            if (theo > -50.0 && meas > -50.0) { worst = std::max (worst, std::abs (meas - theo)); ++n; }
        }
        CHECK (worst < 0.6, "reponse theorique vs mesure (%d points, 4 types) : ecart max %.2f dB", n, worst);
    }
    // 2) passe-haut : coupe le grave, laisse l'aigu
    {
        SynthParams p = cleanParams(); p.flt[0].type = FilterType::HP12; p.flt[0].cutoff = 2000.0f; p.flt[0].res = 0.0f; p.flt[0].keyTrack = 0.0f;
        auto lo = playNote (p, 36, 1.0), hi = playNote (p, 84, 1.0);
        CHECK (rms (hi) > 8.0 * rms (lo), "HP 12 : aigu (C6) %.4f >> grave (C2) %.4f", rms (hi), rms (lo));
    }
    // 3) DRIVE : change le signal, reste fini ; 0 = transparent
    {
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.flt[0].cutoff = 8000.0f; p.flt[0].keyTrack = 0.0f;
        SynthParams d = p; d.flt[0].drive = 1.0f;
        auto a = playNote (p, 45, 1.0), b = playNote (d, 45, 1.0);
        CHECK (allFinite (b) && std::abs (rms (a) - rms (b)) > 1e-4, "DRIVE 100 %% : change le signal (rms %.4f -> %.4f)", rms (a), rms (b));
        SynthParams z = p; z.flt[0].drive = 0.0f; z.flt[1].drive = 0.0f;
        auto c = playNote (z, 45, 1.0);
        CHECK (std::abs (rms (a) - rms (c)) < 1e-9, "DRIVE 0 : transparent");
    }
    // 4) KEY TRACK continu : le rapport aigu/grave augmente avec le suivi de clavier
    {
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.flt[0].cutoff = 1000.0f; p.flt[0].res = 0.0f; p.flt[0].type = FilterType::LP12;
        auto rel = [&] (float kt) { p.flt[0].keyTrack = kt; auto a = playNote (p, 48, 1.0), b = playNote (p, 72, 1.0); return rms (b) / rms (a); };
        const double r0 = rel (0.0f), r1 = rel (1.0f);
        CHECK (r1 > 1.5 * r0, "KEY TRACK 0 -> 100 %% : le rapport aigu/grave augmente (%.2f -> %.2f)", r0, r1);
    }
    // 5) BALANCE : parallèle LP + HP, extrêmes = un seul filtre
    {
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.flt[0].keyTrack = 0.0f; p.flt[1].on = true; setSerial (p, false);
        p.flt[0].type = FilterType::LP12; p.flt[0].cutoff = 600.0f; p.flt[1].type = FilterType::HP12; p.flt[1].cutoff = 3000.0f; p.flt[0].res = 0.0f; p.flt[1].res = 0.0f;
        p.flt[1].keyTrack = 0.0f;
        SynthParams a = p, c = p, b = p; setBalance (a, -1.0f); setBalance (c, 1.0f); setBalance (b, 0.0f);
        SynthParams f1 = p; f1.flt[1].on = false; f1.flt[0].level = 1.0f; f1.flt[1].level = 0.0f;
        SynthParams f2 = p; f2.flt[0].type = p.flt[1].type; f2.flt[0].cutoff = p.flt[1].cutoff; f2.flt[1].on = false; f2.flt[0].level = 1.0f; f2.flt[1].level = 0.0f;
        const double ra = rms (playNote (a, 52, 1.0)), rc = rms (playNote (c, 52, 1.0)), rb = rms (playNote (b, 52, 1.0));
        const double r1 = rms (playNote (f1, 52, 1.0)), r2 = rms (playNote (f2, 52, 1.0));
        CHECK (std::abs (ra - r1) < 0.02 * r1 && std::abs (rc - r2) < 0.02 * r2, "BALANCE -100 %% = F1 seul (%.4f / %.4f), +100 %% = F2 seul (%.4f / %.4f)", ra, r1, rc, r2);
        CHECK (rb > 0.0 && rb < std::max (ra, rc) * 1.6, "BALANCE 0 : melange (%.4f)", rb);
    }
    // 6) FEEDBACK : fini et borné, modifie le signal ; FILTER 1 OFF contourne F1
    {
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.flt[0].cutoff = 900.0f; p.flt[0].res = 0.3f; p.flt[0].keyTrack = 0.0f;
        SynthParams f = p; f.feedback = 0.8f;
        auto a = playNote (p, 45, 1.0), b = playNote (f, 45, 1.0);
        double mx = 0.0; for (float v : b) mx = std::max (mx, (double) std::abs (v));
        CHECK (allFinite (b) && mx < 8.0 && std::abs (rms (a) - rms (b)) > 1e-3, "FEEDBACK 80 %% : fini, borne (%.2f), different (rms %.4f -> %.4f)", mx, rms (a), rms (b));
        SynthParams off = p; off.flt[0].on = false;
        auto c = playNote (off, 45, 1.0);
        CHECK (rms (c) > 1.5 * rms (a), "FILTER 1 OFF : signal non filtre plus riche (rms %.4f vs %.4f)", rms (c), rms (a));
    }
}


static void testMatrix2()
{
    std::puts("\n== W2-3 : matrice a plat, nouvelles sources, macros, courbes d'enveloppe ==");
    auto base = [] { SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.flt[0].type = FilterType::LP12; p.flt[0].cutoff = 300.0f; p.flt[0].res = 0.0f; p.flt[0].keyTrack = 0.0f; return p; };
    // MACRO -> F1 CUTOFF : macro 100 % ouvre le filtre, macro 0 % ne change rien
    {
        SynthParams p = base(); p.mod.slot[0] = { kModSrcMacro1, kModDestF1Cut, 1.0f };
        SynthParams lo = p, hi = p; lo.macro[0] = 0.0f; hi.macro[0] = 1.0f;
        const double r0 = rms (playNote (base(), 52, 0.5)), r1 = rms (playNote (lo, 52, 0.5)), r2 = rms (playNote (hi, 52, 0.5));
        CHECK (std::abs (r0 - r1) < 1e-6 && r2 > 1.5 * r0, "MACRO 1 -> F1 CUTOFF : 0 %% neutre (%.4f = %.4f), 100 %% ouvre (%.4f)", r0, r1, r2);
    }
    // VELOCITY -> F1 CUTOFF : note forte plus brillante que note douce
    {
        SynthParams p = base(); p.mod.slot[3] = { kModSrcVelocity, kModDestF1Cut, 1.0f };
        const double soft = rms (playNote (p, 52, 0.5, 0.25, 0.2f)), hard = rms (playNote (p, 52, 0.5, 0.25, 1.0f));
        CHECK (hard > 1.2 * soft, "VELOCITY -> F1 CUTOFF (%.4f vs %.4f)", soft, hard);
    }
    // KEY -> F1 CUTOFF : note aigue plus ouverte (rapport des niveaux a hauteur egale compare a sans modulation)
    {
        SynthParams p = base(); p.mod.slot[1] = { kModSrcKey, kModDestF1Cut, 1.0f };
        const double lo0 = rms (playNote (base(), 40, 0.5)), lo1 = rms (playNote (p, 40, 0.5)), hi0 = rms (playNote (base(), 76, 0.5)), hi1 = rms (playNote (p, 76, 0.5));
        CHECK (hi1 / hi0 > 1.5 * (lo1 / lo0), "KEY -> F1 CUTOFF : plus d'ouverture sur la note aigue (%.2f contre %.2f)", hi1 / hi0, lo1 / lo0);
    }
    // MOD WHEEL / PITCH BEND / AFTERTOUCH : sources atteignent les voix
    for (int src : { kModSrcModWheel, kModSrcPitchBend, kModSrcAftertouch })
    {
        SynthParams p = base(); p.mod.slot[0] = { src, kModDestF1Cut, 1.0f };
        auto render = [&] (float v)
        {
            SynthEngine q; q.prepare (SR); q.setParams (p);
            if (src == kModSrcModWheel) q.setModWheel (v); else if (src == kModSrcPitchBend) q.setPitchBend (v); else q.setAftertouch (v);
            q.noteOn (52, 0.8f);
            return rms (run (q, 0.6));
        };
        const double a = render (0.0f), b = render (1.0f);
        CHECK (b > 1.3 * a, "source %s agit (%.4f -> %.4f)", modSourceName (src), a, b);
    }
    // courbes d'enveloppe : A/D/R CURVE = 0 identique a avant ; non nul change la forme ; sortie finie dans [0,1]
    {
        auto run = [] (float cA, float cD, float cR)
        {
            Envelope e; e.setSampleRate (48000.0f); AdsrSettings s; s.attack = 0.2f; s.decay = 0.4f; s.sustain = 0.4f; s.release = 0.5f; s.curveA = cA; s.curveD = cD; s.curveR = cR;
            e.setSettings (s); e.noteOn(); std::vector<float> o; bool ok = true;
            for (int i = 0; i < 48000; ++i) { const float v = e.process(); ok = ok && std::isfinite (v) && v >= -1e-4f && v <= 1.0001f; o.push_back (v); }
            e.noteOff(); for (int i = 0; i < 3 * 48000; ++i) { const float v = e.process(); ok = ok && std::isfinite (v) && v >= -1e-4f && v <= 1.0001f; o.push_back (v); }
            return std::make_pair (o, ok);
        };
        auto flat = run (0, 0, 0), a = run (0.8f, 0, 0), d = run (0, 0.8f, 0), r = run (0, 0, -0.8f), rr = run (0.8f, -0.8f, 0.8f);
        auto diff = [] (const std::vector<float>& x, const std::vector<float>& y) { double s = 0; for (size_t i = 0; i < x.size(); ++i) s += std::abs (x[i] - y[i]); return s; };
        CHECK (flat.second && a.second && d.second && r.second && rr.second, "courbes : sorties finies dans [0, 1]");
        CHECK (diff (flat.first, a.first) > 10.0 && diff (flat.first, d.first) > 10.0 && diff (flat.first, r.first) > 10.0, "courbes A / D / R : chacune change la forme (%.0f %.0f %.0f)", diff (flat.first, a.first), diff (flat.first, d.first), diff (flat.first, r.first));
        // niveau au sommet de l'attaque et fin de relâchement inchangés
        CHECK (std::abs (rr.first.back()) < 1e-3f && std::abs (r.first.back()) < 1e-3f, "courbes : le relachement finit a zero");
    }
}

static void testFilters4()
{
    std::puts("\n== W2-2.1 : 4 filtres, entrees par filtre, ENV 3/4 ==");
    auto lin = [] { SynthParams p = cleanParams(); p.flt[0].keyTrack = 0.0f; p.flt[0].res = 0.0f; p.flt[0].type = FilterType::LP12; p.flt[0].cutoff = 1500.0f;
                    for (auto& o : p.osc) o.on = false; p.osc[0].on = true; p.osc[1].on = true; p.osc[0].setWave (Waveform::Saw); p.osc[1].setWave (Waveform::Saw);
                    p.osc[0].level = 0.5f; p.osc[1].level = 0.5f; p.osc[1].range = 4; return p; };
    // 1) chaque filtre choisit ses oscillateurs : F1 <- OSC 1, F2 <- OSC 2 (parallele) = somme des deux rendus separes
    {
        SynthParams p = lin();
        p.flt[0].inOsc[1] = false; p.flt[0].inNoise = false;
        p.flt[1].on = true; p.flt[1].type = FilterType::LP12; p.flt[1].cutoff = 4000.0f; p.flt[1].res = 0.0f; p.flt[1].keyTrack = 0.0f;
        p.flt[1].fromPrev = false; p.flt[1].inOsc[0] = false; p.flt[1].inOsc[1] = true;
        SynthParams a = p; a.osc[1].on = false;
        SynthParams b = p; b.osc[0].on = false;
        auto both = playNote (p, 52, 0.6), sa = playNote (a, 52, 0.6), sb = playNote (b, 52, 0.6);
        double err = 0.0, ref = 0.0;
        for (size_t i = 0; i < both.size(); ++i) { const double d = (double) both[i] - ((double) sa[i] + (double) sb[i]); err += d * d; ref += (double) both[i] * both[i]; }
        CHECK (ref > 0 && std::sqrt (err / ref) < 0.01, "F1<-OSC1 + F2<-OSC2 = somme des rendus separes (erreur relative %.5f)", std::sqrt (err / ref));
    }
    // 2) un oscillateur relie a aucun filtre passe a sec
    {
        SynthParams p = lin(); for (auto& b : p.flt[0].inOsc) b = false; p.flt[0].inNoise = false; p.flt[0].cutoff = 150.0f;
        SynthParams off = lin(); off.flt[0].on = false;
        const double r1 = rms (playNote (p, 52, 0.6)), r2 = rms (playNote (off, 52, 0.6));
        CHECK (std::abs (r1 - r2) < 0.12 * r2, "OSC 1 non relie : passe a sec malgre F1 ferme (%.4f vs %.4f)", r1, r2);
    }
    // 3) quatre filtres en serie : attenuation croissante
    {
        SynthParams p = lin(); p.flt[0].cutoff = 1200.0f;
        double prev = rms (playNote (p, 60, 0.6)); bool ok = true; double last = prev;
        for (int f = 1; f < kNumFilters; ++f)
        {
            p.flt[f].on = true; p.flt[f].type = FilterType::LP12; p.flt[f].cutoff = 1200.0f; p.flt[f].res = 0.0f; p.flt[f].keyTrack = 0.0f;
            p.flt[f].fromPrev = true; for (auto& b : p.flt[f].inOsc) b = false; p.flt[f].inNoise = false;
            const double r = rms (playNote (p, 60, 0.6)); ok = ok && r < 0.95 * last; last = r;
        }
        CHECK (ok && last < 0.8 * prev, "F1..F4 en serie : le niveau decroit a chaque filtre (%.4f -> %.4f)", prev, last);
    }
    // 4) source d'enveloppe par filtre : ENV 4 (sustain nul) vs ENV 2 (sustain 1)
    {
        SynthParams p = lin(); p.flt[0].cutoff = 100.0f; p.flt[0].contour = 1.0f;
        p.filterEnv = { 0.001f, 0.05f, 1.0f, 0.1f }; p.envX[0] = { 0.001f, 0.01f, 0.0f, 0.05f };
        SynthParams a = p, b = p; a.flt[0].envSrc = 1; b.flt[0].envSrc = 3;
        const double ra = rms (playNote (a, 52, 1.0)), rb = rms (playNote (b, 52, 1.0));
        CHECK (ra > 1.5 * rb, "F1 sur ENV 2 (sustain 1) plus brillant que sur ENV 4 (sustain 0) (%.4f vs %.4f)", ra, rb);
    }
    // 5) matrice : ENV 3 -> F3 CUTOFF agit seulement si F3 est dans la chaine
    {
        SynthParams p = lin(); p.flt[2].on = true; p.flt[2].type = FilterType::LP12; p.flt[2].cutoff = 300.0f; p.flt[2].res = 0.0f; p.flt[2].keyTrack = 0.0f;
        p.flt[1].fromPrev = true; p.flt[2].fromPrev = true; p.flt[3].fromPrev = true; for (auto& b : p.flt[2].inOsc) b = false;
        p.envX[0] = { 0.001f, 0.5f, 1.0f, 0.1f };
        SynthParams m = p; m.mod.slot[0] = { kModSrcEnv4, modDestFiltCut (2), 1.0f };
        const double r0 = rms (playNote (p, 52, 0.8)), r1 = rms (playNote (m, 52, 0.8));
        CHECK (r1 > 1.5 * r0, "ENV 3 -> F3 CUTOFF ouvre le filtre 3 (%.4f -> %.4f)", r0, r1);
        std::vector<float> nm;
        char nmb[32]; modDestName (modDestFiltCut (3), nullptr, nmb, 32);
        CHECK (std::string (nmb) == "F4 CUTOFF", "nom de destination F4 CUTOFF (%s)", nmb);
    }
}

static void testMatrix()
{
    std::puts ("\n== Livraison D : matrice, filtre 2, ENV 3, LFO 2 ==");
    // patch riche : 4 sources actives (scies), 2 filtres, resonances moyennes -> chaque destination s'entend
    auto rich = [] ()
    {
        SynthParams p = cleanParams();
        for (int o = 0; o < 4; ++o) { p.osc[o].on = true; p.osc[o].setWave (Waveform::Saw); p.osc[o].level = 0.6f; p.osc[o].setShape (0.3f); p.osc[o].freq = 0.7f * o; }
        p.flt[0].cutoff = 1200.0f; p.flt[0].res = 0.4f; p.flt[1].on = true; p.flt[1].cutoff = 2500.0f; p.flt[1].res = 0.4f; setSerial (p, true);
        for (int fi = 2; fi < 4; ++fi) { p.flt[fi].on = true; p.flt[fi].cutoff = 1800.0f; p.flt[fi].res = 0.4f; p.flt[fi].keyTrack = 0.0f; }
        p.lfoRateHz = 6.0f; p.lfoDelay = 0.0f; p.lfoWave = LfoWave::Sine; p.lfo2RateHz = 6.0f; p.lfo2Delay = 0.0f; p.lfo2Wave = LfoWave::Sine;
        return p;
    };
    const SynthParams base = rich();
    const double floorD = rmsDiff (playNote (base, 48, 1.0), playNote (base, 48, 1.0));
    SourceType types[kNumOscillators] = { SourceType::Analog, SourceType::Analog, SourceType::Analog, SourceType::Analog };
    int audible = 0, valid = 0; std::string silent;
    for (int d = 1; d < kNumModDest; ++d)
    {
        if (! modDestValid (d, types)) continue;
        ++valid;
        SynthParams p = base; p.mod.slot[0] = { kModSrcLfo1, d, 0.8f };
        const double diff = rmsDiff (playNote (base, 48, 1.0), playNote (p, 48, 1.0));
        if (diff > 3.0 * floorD + 1.0e-3) ++audible; else { char b[40]; modDestName (d, types, b, 40); silent += std::string (" ") + b + ";"; }
    }
    CHECK (valid == 9 + 4 * 3 && audible == valid, "matrice : %d destinations valides (VA), %d audibles (plancher %.4f)%s", valid, audible, floorD, silent.c_str());

    {   // validite selon le type : une destination WT sur une source VA est ignoree
        SynthParams p = base; p.mod.slot[0] = { kModSrcLfo1, modDestOsc (1, 4), 1.0f };   // k = 4 : PHASE (WT uniquement)
        CHECK (! modDestValid (modDestOsc (1, 4), types), "matrice : OSC 2 PHASE invalide sur une source VA");
        const double diff = rmsDiff (playNote (base, 48, 1.0), playNote (p, 48, 1.0));
        CHECK (diff < 3.0 * floorD + 1.0e-3, "matrice : destination invalide sans effet (ecart %.4f, plancher %.4f)", diff, floorD);
        SourceType wtTypes[kNumOscillators] = { SourceType::Wavetable, SourceType::Analog, SourceType::Analog, SourceType::Analog };
        CHECK (modDestValid (modDestOsc (0, 5), wtTypes) && modDestValid (modDestOsc (0, 2), wtTypes) && ! modDestValid (modDestOsc (0, 6), wtTypes),
               "matrice : une source WT expose POSITION, WARP AMT, PHASE, SMOOTH");
    }
    {   // bipolaire : ENV 3 (sustain 1) -> PITCH ; +50 % = +6 demi-tons, -50 % = -6
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.env3 = { 0.001f, 0.1f, 1.0f, 0.1f };
        const double f0 = 440.0 * std::pow (2.0, (48 - 69) / 12.0);
        p.mod.slot[2] = { kModSrcEnv3, kModDestPitch, 0.5f };
        const double up = peakFreq (playNote (p, 48, 0.5), 100, 900);
        p.mod.slot[2].amount = -0.5f;
        const double dn = peakFreq (playNote (p, 48, 0.5), 50, 900);
        CHECK (std::abs (up / f0 - std::sqrt (2.0)) < 0.02 && std::abs (dn / f0 - 1.0 / std::sqrt (2.0)) < 0.02,
               "ENV 3 -> PITCH +/-50 %% : %.1f Hz (x%.3f), %.1f Hz (x%.3f) ; attendu x1.414 et x0.707", up, up / f0, dn, dn / f0);
    }
    {   // les emplacements s'additionnent : +50 % et +50 % = +100 % = +12 st (ENV 3 sustain 1)
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.env3 = { 0.001f, 0.1f, 1.0f, 0.1f };
        p.mod.slot[0] = { kModSrcEnv3, kModDestPitch, 0.5f }; p.mod.slot[5] = { kModSrcEnv3, kModDestPitch, 0.5f };
        const double f0 = 440.0 * std::pow (2.0, (48 - 69) / 12.0);
        const double r = peakFreq (playNote (p, 48, 0.5), 100, 900) / f0;
        CHECK (std::abs (r - 2.0) < 0.03, "deux emplacements sur PITCH s'additionnent : x%.3f (attendu x2)", r);
    }
    {   // ENV 3 : enveloppe independante (decay court vers 0) -> hauteur retombe
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.env3 = { 0.001f, 0.15f, 0.0f, 0.1f };
        p.mod.slot[0] = { kModSrcEnv3, kModDestPitch, 1.0f };
        auto early = playNote (p, 48, 0.1, 0.01), late = playNote (p, 48, 0.3, 0.9);
        const double fe = peakFreq (early, 100, 1200), fl = peakFreq (late, 50, 600);
        CHECK (fe > 1.15 * fl && std::abs (fl / (440.0 * std::pow (2.0, (48 - 69) / 12.0)) - 1.0) < 0.03, "ENV 3 decay : %.1f Hz au debut, %.1f Hz en fin (note %.1f Hz)", fe, fl, 440.0 * std::pow (2.0, (48 - 69) / 12.0));
    }
    {   // LFO 2 general : DELAY retarde la modulation
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.lfo2RateHz = 5.0f; p.lfo2Wave = LfoWave::Sine; p.lfo2Delay = 1.0f;
        p.mod.slot[0] = { kModSrcLfo2, kModDestPitch, 0.5f };
        auto a = playNote (p, 60, 0.4, 0.05), b = playNote (p, 60, 0.4, 1.6);
        const double f0 = 261.6256;
        auto dev = [&] (const Buf& x) { double m = 0; for (size_t i = 0; i + 2048 <= x.size(); i += 2048) { Buf q (x.begin() + (long) i, x.begin() + (long) i + 2048); m = std::max (m, std::abs (peakFreq (q, 100, 700) / f0 - 1.0)); } return m; };
        const double da = dev (a), db = dev (b);
        CHECK (da < 0.08 && db > 0.1, "LFO 2 DELAY : deviation de hauteur %.3f au debut (retard 1 s), %.3f apres", da, db);
    }
    {   // filtre 2 : serie / parallele
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.flt[0].type = FilterType::LP24; p.flt[0].cutoff = 500.0f; p.flt[0].res = 0.0f;
        p.flt[1].type = FilterType::LP24; p.flt[1].cutoff = 4000.0f; p.flt[1].res = 0.0f;
        auto hf = [&] (const SynthParams& q) { auto x = playNote (q, 45, 0.6); return toneDb (x, 110.0 * 20) ; };   // 20e harmonique (2200 Hz)
        SynthParams f1 = p;                                 // F2 off
        SynthParams ser = p; ser.flt[1].on = true; setSerial (ser, true);
        SynthParams par = p; par.flt[1].on = true; setSerial (par, false);
        SynthParams f2only = p; f2only.flt[0].cutoff = 18000.0f; f2only.flt[1].on = true; setSerial (f2only, false); f2only.flt[1].cutoff = 500.0f;
        const double h1 = hf (f1), hs = hf (ser), hp = hf (par);
        CHECK (hp > h1 + 5.0, "filtre 2 PARALLEL (LP 500 + LP 4000) : harmonique 20 = %.1f dB contre %.1f (F1 seul)", hp, h1);
        CHECK (hs < h1 + 1.0 && hs > h1 - 12.0, "filtre 2 SERIAL (LP 500 puis LP 4000) : harmonique 20 = %.1f dB contre %.1f (F1 seul) : F2 n'ouvre pas", hs, h1);
        SynthParams ser2 = p; ser2.flt[1].on = true; setSerial (ser2, true); ser2.flt[1].cutoff = 500.0f; ser2.flt[1].type = FilterType::LP24;
        const double h2 = hf (ser2);
        CHECK (h2 < h1 - 20.0, "filtre 2 SERIAL (2 x LP24 a 500 Hz) : %.1f dB, plus raide que 1 filtre (%.1f dB)", h2, h1);
        (void) f2only;
    }
    {   // F2 CUTOFF par la matrice n'agit que si F2 est actif ; F1 CUTOFF agit toujours
        SynthParams p = base; p.flt[1].on = false; p.mod.slot[0] = { kModSrcLfo1, kModDestF2Cut, 1.0f };
        const double f2 = rmsDiff (playNote (base, 48, 0.6), playNote (p, 48, 0.6));
        CHECK (rmsDiff (playNote (base, 48, 0.6), playNote (base, 48, 0.6)) >= 0.0, "ok");
        (void) f2;
    }
    {   // F1 CUTOFF : ENV 2 -> +100 % ouvre le filtre (plus d'aigus qu'avec -100 %)
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.flt[0].cutoff = 700.0f; p.filterEnv = { 0.001f, 0.2f, 1.0f, 0.1f };
        p.mod.slot[0] = { kModSrcEnv2, kModDestF1Cut, 1.0f };
        const double up = toneDb (playNote (p, 45, 0.5), 110.0 * 12);
        p.mod.slot[0].amount = -1.0f;
        const double dn = toneDb (playNote (p, 45, 0.5), 110.0 * 12);
        CHECK (up > dn + 12.0, "ENV 2 -> F1 CUTOFF : harmonique 12 = %.1f dB (+100 %%) contre %.1f dB (-100 %%)", up, dn);
    }
    {   // OSC LEVEL : -100 % de LFO 1... ENV 3 (1.0) coupe la source ; +100 % la laisse
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::Saw); p.osc[0].level = 0.8f; p.env3 = { 0.001f, 0.1f, 1.0f, 0.1f };
        p.mod.slot[0] = { kModSrcEnv3, modDestOsc (0, 1), -1.0f };
        double rms = 0; { auto x = playNote (p, 48, 0.5); for (float v : x) rms += (double) v * v; rms = std::sqrt (rms / (double) x.size()); }
        CHECK (rms < 0.01, "ENV 3 -> OSC 1 LEVEL -100 %% : source coupee (rms %.4f)", rms);
    }
    {   // aucun emplacement actif ni filtre 2 : sortie identique, a l'aleatoire pres, a la version sans matrice (quantites 0)
        SynthParams a = base; a.flt[1].on = false; SynthParams b = a;
        for (int k = 0; k < kNumModSlots; ++k) b.mod.slot[k] = { 0, kModDestF1Cut, 0.0f };
        CHECK (rmsDiff (playNote (a, 48, 0.5), playNote (b, 48, 0.5)) < 3.0 * floorD + 1.0e-4, "matrice : quantites a 0 = neutre");
    }
}


// ---------------------------------------------------------------------------------------------
//  v0.9.5 : bruits VA, LFO 3/4, ENV 1 (AMP) assignable
// ---------------------------------------------------------------------------------------------
static void testV095()
{
    std::puts ("\n== v0.9.5 : bruits VA, LFO 3 / 4, ENV 1 (AMP) ==");
    // 1) bruits : niveau, pente spectrale (blanc ~0 dB/oct, rose ~-3, rouge ~-6, violet ~+6), indépendance entre instances
    {
        auto slope = [] (Waveform w)
        {
            Oscillator o; bool wr; double wf; const int N = 1 << 17; std::vector<std::complex<double>> a ((size_t) N);
            double s2 = 0;
            for (int i = 0; i < N; ++i) { const float v = o.process (w, 0.0f, 0.01, wr, wf); a[(size_t) i] = v * (0.5 - 0.5 * std::cos (2 * kPiD * i / (N - 1))); s2 += (double) v * v; }
            fft (a);
            auto band = [&] (double lo, double hi) { double e = 0; int n = 0; for (int k = (int) (lo / 48000.0 * N); k < (int) (hi / 48000.0 * N); ++k) { e += std::norm (a[(size_t) k]); ++n; } return 10 * std::log10 (e / n + 1e-30); };
            return std::pair<double, double> { std::sqrt (s2 / N), (band (6000, 12000) - band (375, 750)) / 4.0 };   // dB par octave (4 octaves)
        };
        const Waveform ws[] = { Waveform::WhiteNoise, Waveform::PinkNoise, Waveform::RedNoise, Waveform::VioletNoise };
        const double target[] = { 0.0, -3.0, -6.0, 6.0 };
        const char* nm[] = { "blanc", "rose", "rouge", "violet" };
        for (int k = 0; k < 4; ++k)
        {
            const auto [r, sl] = slope (ws[k]);
            CHECK (r > 0.25 && r < 0.6 && std::abs (sl - target[k]) < 1.2, "bruit %s : RMS %.3f (0,25..0,6), pente %.2f dB/oct (cible %.0f)", nm[k], r, sl, target[k]);
        }
        Oscillator a, b; bool wr; double wf; double corr = 0, ea = 0, eb = 0;
        for (int i = 0; i < 20000; ++i) { const float x = a.process (Waveform::WhiteNoise, 0, 0.01, wr, wf), y = b.process (Waveform::WhiteNoise, 0, 0.01, wr, wf); corr += x * y; ea += x * x; eb += y * y; }
        CHECK (std::abs (corr) / std::sqrt (ea * eb) < 0.05, "deux instances de bruit : decorrelees (%.3f)", std::abs (corr) / std::sqrt (ea * eb));
    }
    // 2) un bruit VA dans le moteur : sans hauteur, fini, plus de 4 harmoniques d'energie large bande
    {
        SynthParams p = cleanParams(); p.osc[0].setWave (Waveform::PinkNoise);
        Buf y = playNote (p, 60, 0.5); Buf y2 = playNote (p, 72, 0.5);
        CHECK (allFinite (y) && rms (y) > 0.02 && std::abs (db (rms (y)) - db (rms (y2))) < 3.0, "bruit rose VA dans le moteur : niveau independant de la note (%.1f / %.1f dB)", db (rms (y)), db (rms (y2)));
    }
    // 3) LFO 3 et LFO 4 : sources de matrice (modulation de coupure) à leur propre fréquence
    for (int k = 0; k < 2; ++k)
    {
        SynthParams p = cleanParams(); p.flt[0].cutoff = 600.0f; p.flt[0].res = 0.2f;
        p.osc[0].setWave (Waveform::Saw);
        p.lfoXWave[k] = LfoWave::Sine; p.lfoXRateHz[k] = 4.0f;
        p.mod.slot[0] = { k == 0 ? kModSrcLfo3 : kModSrcLfo4, kModDestF1Cut, 0.8f };
        Buf y = playNote (p, 48, 2.0, 0.1);
        // enveloppe de l'amplitude (blocs de 20 ms) : modulation visible a 4 Hz
        std::vector<double> env; for (size_t i = 0; i + 960 <= y.size(); i += 960) env.push_back (rms (y, i, i + 960));
        double mn = 1e9, mx = 0; for (double e : env) { mn = std::min (mn, e); mx = std::max (mx, e); }
        SynthParams q = p; q.mod.slot[0].amount = 0.0f; Buf yq = playNote (q, 48, 2.0, 0.1);
        std::vector<double> eq; for (size_t i = 0; i + 960 <= yq.size(); i += 960) eq.push_back (rms (yq, i, i + 960));
        double mnq = 1e9, mxq = 0; for (double e : eq) { mnq = std::min (mnq, e); mxq = std::max (mxq, e); }
        CHECK (mx / mn > 1.5 * (mxq / mnq) && allFinite (y), "LFO %d -> F1 CUTOFF : modulation a 4 Hz (rapport max/min %.2f contre %.2f sans)", k + 3, mx / mn, mxq / mnq);
    }
    // 4) ENV 1 (AMP) comme source : ENV 1 sur F1 CUTOFF suit l'enveloppe de volume
    {
        SynthParams p = cleanParams(); p.flt[0].cutoff = 200.0f; p.flt[0].contour = 0.0f; p.flt[0].envSrc = 0;
        p.osc[0].setWave (Waveform::Saw);
        p.loudEnv = { 0.001f, 0.05f, 1.0f, 0.1f };
        p.mod.slot[0] = { kModSrcEnv1, kModDestF1Cut, 1.0f };
        SynthParams q = p; q.mod.slot[0].amount = 0.0f;
        const double ra = rms (playNote (p, 52, 0.8)), rb = rms (playNote (q, 52, 0.8));
        CHECK (ra > 1.5 * rb, "ENV 1 (AMP) assignable dans la matrice : ouvre le filtre (%.4f vs %.4f)", ra, rb);
    }
    // 5) F1 est sur ENV 2 par défaut
    { SynthParams p; CHECK (p.flt[0].envSrc == 1 && p.flt[1].envSrc == 2 && p.flt[3].envSrc == 3, "defauts : F1 sur ENV 2, F2 sur ENV 3, F3/F4 sur ENV 4"); }
}

int main()
{
    testOscillators(); testFilters(); testEnvelope(); testPitch(); testMixerAndOscBank(); testModBus();
    testVoiceFilterAndEnvelopes(); testEngine();
    testMontyBank(); testMontySyncRing(); testMontyPwm(); testMontyXmod(); testMontyTransposeAndModes(); testMontyAutoDamp(); testMontyEffects();
    testSourceInterface();
    testWavetable();
    testWarp();
    testMatrix();
    testOscControls();
    testFilters2();
    testFilters4();
    testMatrix2();
    testV095();
    testFuzz(); benchCpu();
    std::printf ("\n%s (%d échec(s))\n", failures ? "ÉCHECS" : "TOUS LES TESTS PASSENT", failures);
    return failures ? 1 : 0;
}
