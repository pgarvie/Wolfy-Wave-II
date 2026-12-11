# Wolfy Wave II — PLEXIS Labs (v0.6.0+)

Synthétiseur Workstation modulaire **VA + Wavetable à 4 sources**, dérivé du moteur DSP de *Wolfy Wave* (v0.6.0) et inaugurant la nouvelle architecture d'interface multi-pages de PLEXIS Labs (VST3 Windows, JUCE 8.0.4 + CMake).

Le moteur DSP reste en en-têtes C++17 purs (`Source/dsp`, espace de noms `plexis`), strictement indépendant de JUCE et testable en ligne de commande.

## Construction (VST3 uniquement durant le développement)
- **GitHub Actions** : `.github/workflows/build-windows.yml` — exécute d'abord les tests DSP (`WolfyWaveIIDspTests`), puis compile le plugin VST3 (`WolfyWaveII-VST3-Windows-x64` $\rightarrow$ `Wolfy Wave II.vst3`).
- **Compilation locale** : `cmake -B build -A x64 && cmake --build build --config Release` (`-DJUCE_DIR=...` pour une copie locale de JUCE ; ajouter `-DWOLFY2_BUILD_STANDALONE=ON` lorsque le Standalone sera prêt).
- **Tests DSP** : `g++ -O2 -std=c++17 -Wall -ISource tests/dsp_tests.cpp -o dsp_tests && ./dsp_tests`
- **Installation** : Copier `Wolfy Wave II.vst3` dans `C:\Program Files\Common Files\VST3\`. Aucun conflit avec `Wolfy Wave` (identifiant `Wlf2` distinct).

## Identité du plugin (Isolée de Wolfy Wave I)
- **Produit** : `Wolfy Wave II`
- **Code Fabricant / Plugin** : `Plxs` / `Wlf2` (distinct de `WlfW`)
- **Bundle ID** : `com.plexislabs.wolfywave2`
- **Catégorie** : `Instrument|Synth`
- **État APVTS** : `WolfyWaveIIState` (recommandé dans `PluginProcessor.cpp`)

## Architecture & Fonctions (Socle hérité de Wolfy Wave v0.6.0)
- **Moteur des Sources (`Source/dsp/ISource.h`, `OscSource.h`)** :
  - `AnalogSource` : Oscillateurs PolyBLEP 6 formes, SHAPE modulable, SYNC/RING.
  - `WavetableSource` : 64 trames × 2048 échantillons, analyse FFT avec **11 mipmaps** anti-repliement, 30 tables d'usine + import `.wav` (`USER`), modes `SMOOTH | PPG`, et `WARP` (`Bend ±`, `Sync`, `PWM`, `Mirror`, `Flip`).
  - Emplacements réservés dans `SourceTypes.h` : `FM`, `Sample`, `Additive`, `Physical`.
- **Chaîne de Voix & Effets** :
  - Polyphonie 1–12 voix, modes `MONO / POLY / LEGATO`, `UNISON` 1–7 voix (normalisation $1/\sqrt{U}$ + `DRIFT`), `AUTO DAMP` (4 ms).
  - Double filtre `F1 | F2` (`Ladder 24 ZDF`, `Ladder 12 SVF`, `Band-pass`, routage `SERIAL | PARALLEL`) + retour `FILTER FEEDBACK` (avec passe-haut 10 Hz).
  - Suréchantillonnage interne $\times 2$ avec décimateur FIR Kaiser (63 coefficients).
  - Matrice de modulation (jusqu'à 16 slots), enveloppes RC multipoints, LFOs synchronisables au tempo, distorsion (`tanh` dans le domaine $\times 2$) et chorus stéréo (`I / II / I+II`).

## Objectifs de la révision Workstation (`Wolfy Wave II`)
1. Migration de l'interface vers la disposition modulaire **Workstation Multi-Pages** (inspirée de *Genesix* et *KONG M100*) :
   - Onglet `[OSC]` : Grille 2×2 des 4 oscillateurs + colonne `VOICE` à droite + bouton `Edit WT` pour la vue 3D détaillée.
   - Onglet `[FILTERS]` : Grand graphe temps réel + `F1/F2` + `ROUTING` + `FILTER FEEDBACK`.
   - Onglet `[MOD]` : Enveloppes, LFOs, Macros et Matrice de modulation unifiés sur une vue claire.
   - Onglet `[FX]` : Chaîne d'effets modulable + `EFFECT ORDER`.
   - Onglet `[PRESETS]` : Navigateur moderne par catégories et tags.
2. Préparation du châssis pour les futures étapes de la lignée :
   - **Chowny FM** (`OscSourceKind::FM` 4-opérateurs + 4 filtres NRG 16 pôles + enveloppes bouclables)
   - **Ross EMU** (`OscSourceKind::Sample` WAV/SF2/SFZ + Key Zones + 20 Choke Groups)
   - **Peter Fairbright** (`OscSourceKind::Additive` Re-synthèse FFT 64/96 partiels)
   - **Julius SurReality** (`OscSourceKind::Physical` Sondius/VL-1 + Patchwork 16 couches + import `.SeerBankset`)

## Validation
Tests autonomes (`tests/dsp_tests.cpp`) couvrant l'anti-repliement (mipmaps + box-averaged Warp ≤ −41 dB, PolyBLEP), la théorie de Bessel (X-MOD), les filtres ZDF, la stabilité sur fuzzing et l'absence d'allocation sur le fil audio.