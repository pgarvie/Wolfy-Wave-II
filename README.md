# Wolfy Wave II — v1.0.0

**Navigateur PRESETS** : catégories (Bass, Lead, Pad, Brass, Strings, Pluck, Keys, FX, Init, Other, USER), étiquettes d'ambiance cumulables (filtre ET), recherche par nom ;
chacun des 25 presets d'usine a sa catégorie et ses étiquettes (`Source/PresetMeta.h`). **Presets utilisateur** : ENREGISTRER (nom, catégorie, étiquettes) / SUPPRIMER ;
fichiers `.wwpreset` dans `<AppData>/PLEXIS Labs/WolfyWaveII/Presets` (Windows : `%APPDATA%\PLEXIS Labs\WolfyWaveII\Presets`). Les presets utilisateur apparaissent aussi dans le sélecteur du bandeau.
**Isolation de Wolfy Wave I** : état APVTS `WolfyWaveIIState` (les états `WolfyWaveState` des versions 0.x se chargent encore), code plugin `WlW2`, identifiant `com.plexislabs.wolfywave2`, dossier utilisateur `WolfyWaveII`.
Standalone : toujours OFF (`WOLFY_BUILD_STANDALONE`), à activer après validation du VST3 en DAW. Benchmark : `tools/bench_dsp.cpp`.

---

# Wolfy Wave II — v0.9.5 (CPU, page MOD finale, bruits VA)

**CPU** (accord 8 voix + unison 7 + 4 wavetables avec WARP, `tools/bench_dsp.cpp`) : -33 % de temps de calcul moyen, pics réduits.
- WARP : l'anti-repliement du moteur (déjà à 2×) n'évalue plus que 2 points sous ~770 Hz (4 au-dessus) ; contexte wavetable calculé une seule fois par bloc.
- Coupures de filtre : coefficient `tan()` calculé tous les 8 échantillons internes et interpolé (écart mesuré -111 dB).
- Interface : cascade 3D de la wavetable mise en cache (image) ; tracés d'enveloppe repeints seulement si un réglage change.
- `ScopedNoDenormals` était déjà en place dans `processBlock`.

**Enveloppes** : AMP fusionnée dans **ENV 1 (AMP)** (VCA + source de matrice) ; ENV 2 à ENV 4 libres (l'ancienne ENV 4 disparaît).
Filtre 1 sur **ENV 2** par défaut. **MOD** : rangée 1 = 4 enveloppes, rangée 2 = **LFO 1 à 4**, rangée 3 = 8 macros (4×2) + matrice 2 colonnes × 8 lignes.
**Bruits** White / Pink / Red / Violet dans les formes d'onde VA des 4 oscillateurs ; panneau NOISE retiré d'OPTIONS (le canal NOISE de VOICES reste, `noiseColor` conservé pour les presets).
État **v10** (migration testée) : sources de matrice renumérotées, ENV AMT des filtres décalé d'un cran.

---

# Wolfy Wave II — v0.9.0 (livraison W2-3 : page MOD)

**Page MOD** : 5 enveloppes côte à côte (AMP fixe + ENV 1–4), chacune avec son tracé (simulé avec la vraie enveloppe) et ses boutons
ATK / DEC / SUS / REL / VEL + **A CURVE / D CURVE / R CURVE** (0 % = courbe RC d'origine ; + = plus vif au départ ; − = plus lent au départ).
LFO 1 et LFO 2 côte à côte, **8 MACROS**, et la **matrice à plat de 16 emplacements** (chaque emplacement choisit sa source, sa destination, sa quantité).
Sources : LFO 1/2, ENV 1–4, VELOCITY, AFTERTOUCH, MOD WHEEL, PITCH BEND, KEY, MACRO 1–8. (La source « Step Seq » arrivera avec ARP/SEQ.)
Destinations : tout ce qui existait + F3/F4 CUTOFF/EMPHASIS.
Nommage : ENV 1 = ancienne « ENV 2 » (contour de filtre) ; ENV 2 = ancienne « ENV 3 » ; ENV 3 / ENV 4 nouvelles.
État **v9** : les anciens emplacements actifs sont recopiés dans les 16 emplacements à plat, avec leur source (testé).
Aftertouch (canal ou polyphonique) pris en charge par le moteur.

---

# Wolfy Wave II — v0.8.1 (livraison W2-2.1)

- **4 filtres** (un par oscillateur) : chacun choisit ses entrées (OSC 1–4, BRUIT, ou « FROM Fn » = série depuis le filtre précédent), a son type (LP24/LP12/BP/HP12), CUTOFF, RESO, DRIVE, KEY TRACK, ENV AMT, **source d'enveloppe** (ENV 1–4) et LEVEL. Un filtre éteint est un fil ; un oscillateur relié à aucun filtre passe à sec. Sortie = somme (× LEVEL) des filtres dont la sortie n'alimente pas le suivant. Remplace SERIAL/PARALLEL + BALANCE (migrés : parallèle -> entrées + LEVEL).
- **4 enveloppes** ENV 1–4 (+ AMP fixe), sources de la matrice ; destinations F3/F4 CUTOFF/EMPHASIS ajoutées.
- **Graphe de réponse vivant** : les 4 courbes propres (atténuées si filtre éteint) + courbe résultante, mis à jour en continu.
- Départ en **Glass Bells** (OSC 1 wavetable) ; Init : OSC 1 et 2 en wavetable.
- État **v8** (migration testée). Auto-test : tests DSP « 4 filtres », A/B vs v0.6.0 identique à -134 dB.

---

# Wolfy Wave II — v0.8.0 (livraison W2-2 : page FILTERS + boîtes FX)

**Page FILTERS** : graphe de réponse en fréquence (F1, F2 et résultat selon le routage), FILTER 1 et FILTER 2 côte à côte
(ON, type LP 24 / LP 12 / Band-pass / **HP 12**, CUTOFF, RESONANCE, **DRIVE**, **KEY TRACK continu 0–100 %**, ENV AMOUNT),
ROUTING (Serial/Parallel, **BALANCE F1/F2** — actif en parallèle seulement —, **FEEDBACK** du filtre à la Moog Model D, FILTER MOD)
et FILTER ENVELOPE (ENV 2) en bas.
**Page FX** : DISTORTION et CHORUS chacun dans sa boîte (plus d'onglets).
Format d'état **v7** : les anciens kbd1/kbd2 sont convertis en KEY TRACK (testé). Réglages neutres par défaut : le son des presets existants est inchangé (A/B bit-exact vs v0.6.0).

---

# Wolfy Wave II — PLEXIS Labs (v0.7.1, W2-1.1 : correctif ; v0.7.0, W2-1 : châssis Workstation, page OSC)

**Wolfy Wave II** reprend l'armature de Wolfy Wave (révision C v0.5.0, version officielle) à partir de la révision D v0.6.0, avec le châssis Workstation multi-pages de la lignée PLEXIS Labs.

## Correctif W2-1.1 (v0.7.1)
- Les barres d'onglets des pages FILTERS (F1 | F2), MOD (AMP | ENV 2 | ENV 3, LFO 1 | LFO 2) et FX (DIST | CHORUS) étaient cachées après un changement de page : corrigé (AMP = LOUDNESS CONTOUR, CHORUS et FILTER 2 de nouveau accessibles).
- Titre de la colonne de droite : **VOICES**. Le type de bruit (blanc ↔ rose) est dans **OPTIONS** ; le niveau et ON restent dans VOICES.

## Livraison W2-1 (v0.7.0)
- **Bandeau fixe** : logo, onglets `PRESETS | EDITOR | OPTIONS`, préset (< nom >, INIT), vu-mètres L/R, voyants de voix. **Barre basse fixe** : molettes + clavier do2-do7.
- **EDITOR > OSC** : grille 2×2 de quatre boîtes d'oscillateur (ON, source VA / WAVETABLE, aperçu en direct, LEVEL, PAN, OCTAVE, SEMITONE, FINE, RND PHASE ; SHAPE + forme d'onde en VA ; POSITION, WARP AMT, PHASE, SMOOTH en wavetable ; SYNC / RING, LO / KBD, X-MOD) et colonne **VOICE** (MONO/POLY, LEGATO, polyphonie, unisson, MASTER, GLIDE, TUNE, DETUNE, SPREAD, DRIFT, VEL→AMP, MOD MIX, NOISE blanc↔rose, TRANSPOSE, BEND, AUTO DAMP, OSC MOD, OSC 4 CTRL).
- **Edit WT** (par oscillateur wavetable) : vue 3D détaillée, choix de table, IMPORT WAV, WARP MODE, WARP AMT, caractère SMOOTH | PPG.
- **Moteur** (neutre par défaut, bit à bit identique à D) : PAN par oscillateur (loi à puissance constante), FINE ±100 ct, SEMITONE aussi sur OSC 1, RND PHASE (désactivé : phase 0 à chaque note).
- **PRESETS** : liste des 25 préréglages (navigateur à catégories : W2-4). **OPTIONS** : LIMITER, A-440.
- Pages FILTERS / MOD / FX : panneaux de D transférés tels quels en attendant W2-2 (graphe de réponse, routage, FEEDBACK), W2-3 (matrice à 16 emplacements, macros) et W2-4 (chaîne d'effets, EQ).
- Construction GitHub Actions : VST3 seulement (`.github/workflows/build-windows.yml`, artefact `WolfyWaveII-VST3-Windows-x64`). Standalone désactivé par défaut (`-DWOLFY_BUILD_STANDALONE=ON` pour le réactiver).
- Identité du plugin : « Wolfy Wave II », code `WlW2`, bundle `com.plexislabs.wolfywave2` (distinct de Wolfy Wave v0.5.0).

---
(Documentation historique de Wolfy Wave ci-dessous.)

# Wolfy Wave — PLEXIS Labs (v0.6.0, livraison D : matrice, 2 filtres, 3 enveloppes, 2 LFO)

Synthétiseur polyphonique **VA + wavetable à 4 sources** (cible v1.0) ; hérité du moteur de Monty, synthé virtuel analogique à **4 oscillateurs** (VST3 Windows + Standalone), JUCE 8.0.4 + CMake.
Dérivé de Monty v1.0.0 (lui-même dérivé de BOB v1.0.0) : moteur DSP en en-têtes C++ purs (`Source/dsp`, espace de noms `plexis`), testable sans JUCE.

**Statut : livraison A (moteur wavetable, 30 tables d'usine, import .wav) — sans interface graphique dédiée : les paramètres `srcN…` se pilotent par l'automation du DAW ou l'interface générique ; le volet OSCILLATORS (maquette) est la livraison B.** Le son VA est identique à Monty (vérifié bit à bit).
Maquette cible : `docs/wolfy_wave_maquette_v1.0.png`.

## Construction
- GitHub Actions : `.github/workflows/build-windows.yml` (tests DSP, puis VST3 et Standalone en parallèle ; artefacts `WolfyWave-VST3-Windows-x64` et `WolfyWave-Standalone-Windows-x64`).
- Local : `cmake -B build -A x64 && cmake --build build --config Release` (`-DJUCE_DIR=...` pour une copie locale de JUCE).
- Tests DSP : `g++ -O2 -std=c++17 -Wall -ISource tests/dsp_tests.cpp -o dsp_tests && ./dsp_tests`

## Fonctions
- **CONTROLLERS** : Tune, Glide, Mod Mix, OSC MOD, OSC 4 CTRL ; LFO 1 (7 formes, Rate synchronisable au tempo, Delay) ; TRANSPOSE ±2 octaves ; BEND (±0 à ±24 demi-tons).
- **OSCILLATOR BANK** : 4 oscillateurs, chacun avec Range, Waveform (6 formes), Shape, Level, ON et un interrupteur PWM. Frequency sur OSC 2-4. SYNC/RING sur OSC 2 et OSC 3 (maître = OSC 1). OSC 4 : LO et KBD. Bande **PWM · SHAPE MOD** (source MAN / ENV / LFO 1 / LFO 2, INTENSITY, vitesse du LFO 2) et **X-MOD** (OSC 1 → OSC 2, FM linéaire).
- **MIXER** : NOISE (blanc ↔ rose), FEEDBACK (sortie → filtre), voyant OVERLOAD.
- **MODIFIERS** : Ladder 24 / Ladder 12 / passe-bande ; Cutoff, Emphasis, Amount of Contour ; KBD 1/2, Filter Mod ; Filter et Loudness Contour (A, D, S, R, VEL).
- **VOICES** : MONO / POLY, LEGATO (MONO seulement), 1–12 voix, unisson 1–7, Detune, Spread, Drift, VEL→AMP, AUTO DAMP.
- **EFFECTS** : DISTORTION (Dist, Tone, Level, ON) puis CHORUS I / II / I+II (Rate, Mix).
- **OUTPUT** : Volume, Limiter, A-440, vumètres L/R.
- **Panneau de jeu** : molettes Pitch et Mod, GLIDE, RELEASE, clavier do2–do7. 21 préréglages d'usine.
- Fenêtre redimensionnable (échelle mémorisée).

## Architecture des sources (M2)
- `dsp/ISource.h` : interface (`prepare`, `reset`, `noteOn`, `noteOff`, `render(bloc)`, `getParamDescriptors`) ; état propre à chaque voix et unisson ; entrées par échantillon (incrément de phase, paramètres, SYNC) ; canal de modulation audio réservé (non exposé).
- `dsp/SourceTypes.h` : registre des types (Analog, Wavetable ; Fm / Sample / Additive / Physical réservés), descripteurs P1–P8 (nom, plage, unité, affichage), `SourceSettings` (type + P1–P8 + bloc de données), compteurs 2/2/3 et routage « tout en parallèle » en placemark.
- `dsp/AnalogSource.h` : moteur VA de Monty derrière l'interface (P1 = forme, P2 = SHAPE). `dsp/OscSource.h` : emplacement de source d'une rangée (type réservé = silence).
- `Voice::render` : trois passes par blocs (contrôle, sources dans l'ordre de dépendance OSC 4 → 1 → 2 → 3, mélange/filtre/VCA). Sortie identique bit à bit à Monty sur 48 patchs, tailles de bloc hôte indépendantes.
- Plugin : paramètres `src1Type`..`src4Type` (VA / WAVETABLE), état `stateVersion = 4` avec `migrateState`.

## Wavetable (livraison A)
- **Table** = 64 trames × 2048 échantillons. Chaque trame est analysée par FFT et resynthétisée en **11 mipmaps** limités en bande (1023 → 1 harmonique) : aucun repliement quand la note monte. Lecture par interpolation cubique ; composante continue supprimée.
- **Paramètres par source** (ids `srcNTable`, `srcNPosition`, `srcNPhase`, `srcNSmooth`, `srcNCharacter`, `srcNType` = WAVETABLE) : TABLE (0–29 usine, 30 = USER), POSITION (trame 0–63), PHASE, SMOOTH, caractère SMOOTH | PPG. WARP (Bend ±, Sync, PWM) et WARP AMT : livraison C.
- **SMOOTH** : fraction f entre deux trames → mélange t = clamp(0,5 + (f − 0,5) / SMOOTH). 100 % = fondu linéaire ; 0 % = saut net à mi-chemin.
- **PPG** : trame la plus proche (pas d'interpolation entre trames), phase tenue par paliers de 1/128 de cycle, amplitude 8 bits. Le crénelage vient de cette quantification.
- **SYNC** : une source WT est maître de SYNC/RING comme les autres. Esclave, la remise de phase est brute, sans correction de discontinuité (livraison C, avec tests d'aliasing dédiés).
- **Tables d'usine** (générées par code, crête 0,9 par trame) : BASIC (SINE > SAW, SINE > SQUARE, SAW > SQUARE, TRIANGLE > SAW, ODD > EVEN), PWM (PULSE WIDTH, PWM SAW), VOICE (VOWELS AEIOU, CHOIR), HARM (OVERTONE SWEEP, ORGAN, SPECTRAL TILT), FILTER (LOWPASS SWEEP, BANDPASS SWEEP, FORMANT PEAK), FM (FM 1:2, FM 1:3, FM 2:3, BELL, METAL), DIGITAL (FOLD SINE, FOLD TRIANGLE, TANH DRIVE, BITCRUSH, DECIMATE, PHASE WARP, SYNC SAW, RING SINE), PPG (RANDOM SPECTRA, PPG ANCHORS).
- **Import .wav** (`WolfyWaveProcessor::importWavetable`, interface : livraison B) — la table importée devient « USER » de la source choisie et est **sauvegardée dans l'état du plugin**.
  - Formats : PCM 8 / 16 / 24 / 32 bits, flottant 32 / 64 bits ; mono ou multicanal (mélange moyen) ; toute fréquence d'échantillonnage.
  - Taille de trame : chunk `clm ` (Serum) s'il existe (puissance de 2, 64–8192) ; sinon un fichier de 4096 échantillons ou plus est découpé en trames de 2048 (le reste final < 2048 est ignoré) ; un fichier plus court est un **seul cycle** rééchantillonné à 2048.
  - Chaque trame est ramenée à 2048 échantillons (FFT si la longueur est une puissance de 2, interpolation cubique sinon). N trames sources → 64 par interpolation linéaire entre trames voisines (1 cycle → 64 copies ; plus de 64 → sous-échantillonnage).
  - Continu supprimé par trame ; normalisation globale à une crête de 0,9 (dynamique relative entre trames conservée).
- **Démo audio** : `tools/render_wavetable_demo.cpp` rend un balayage de POSITION sur 7 tables, puis deux passages en mode PPG.
- **Tests** : `tests/dsp_tests.cpp` (moteur, sans JUCE) et `tests/headless_processor_test.cpp` (processeur : chargement des tables, import, état ; `-DWOLFY_BUILD_HEADLESS_TEST=ON`).

## Panneau OSCILLATORS (livraison B)
- Palette cyan (PlexisTheme) ; panneau « OSCILLATORS » avec 4 onglets de source (« 1 · VA » … « 4 · WAVETABLE »), le contrôle de type et les réglages communs (RANGE, FREQUENCY, LEVEL, ON, SYNC/RING ou LO/KBD) de la source sélectionnée.
- Source VA : forme d'onde, SHAPE, PWM + aperçu de la forme. Source WAVETABLE : ◀ table ▶ (30 tables + USER), compteur NN / 30, IMPORT WAV, affichage 3D (cascade) avec trame courante, barre FRAME n / 64 (glisser dans l'affichage = POSITION), POSITION, PHASE, SMOOTH, CHARACTER SMOOTH | PPG.
- La matrice de modulation (livraison D) n'est pas affichée tant qu'elle ne fonctionne pas.
- La source sélectionnée est mémorisée dans l'état (`uiSource`).
- Outil de contrôle visuel : `WolfyRenderUi` (option `WOLFY_BUILD_HEADLESS_TEST`) écrit l'interface en PNG.

## WARP (livraison C)
Rangée WARP MODE + bouton WARP AMT par source wavetable. Neutre (sortie strictement identique) si MODE = OFF ou AMT = 0.
| Mode | Effet (a = WARP AMT) |
|---|---|
| BEND + / BEND − | déformation de la phase p' = p^(1+3a) / 1−(1−p)^(1+3a) |
| SYNC | esclave virtuel : la trame est rejouée de 1 à 8 fois par cycle (p' = frac(p·(1+7a))) |
| PWM | la première moitié de la trame est lue sur une durée w = 0,5 − 0,45a |
| MIRROR | mélange avec la trame lue en demi-cycle aller-retour (sinus → sinus redressé à 100 %) |
| FLIP | mélange avec la trame lue à l'envers (renversement horizontal) |

Anti-repliement : le niveau de mipmap tient compte de la pente maximale de la déformation ; BEND ±, PWM et MIRROR (coudes) sont évalués 4 fois par échantillon (moyenne en boîte). Mesuré par les tests à 2 kHz, WARP 100 %, table riche, après décimation ×2 du moteur : repliement ≤ −41 dB (−47 dB SYNC, −56 dB FLIP) ; sans la moyenne, MIRROR/PWM/BEND donnaient −27 à −36 dB.

**SYNC esclave** (remise de phase par la source maître, aussi sur wavetable) : saut D = y(0) − y(phase) corrigé par PolyBLEP, avant et après le saut. Limites connues : pas de correction en mode PPG (crénelage voulu) ni pour une remise sur le tout premier échantillon d'un bloc (partie « avant » dans le bloc précédent) ; gain mesuré ≈ 4 dB de repliement en moins (maître 600 Hz, esclave ×2,2, table riche, à fréquence de base).

## Matrice, filtres, enveloppes, LFO (livraison D)
- **Matrice de modulation** : 4 sources (LFO 1, LFO 2, ENV 2, ENV 3) × 8 emplacements stockés (4 visibles, pages 1-4 / 5-8). Chaque emplacement = destination + quantité bipolaire -100 %…+100 %. Les emplacements d'une même destination s'additionnent.
  Destinations : PITCH (toutes les sources), F1/F2 CUTOFF et EMPHASIS, et par source : PITCH, LEVEL et ses paramètres (VA : SHAPE ; WT : POSITION, WARP AMT, PHASE, SMOOTH). Les destinations qui n'ont pas de sens pour le type de source courant sont ignorées. Étendues à 100 % : pitch ±12 demi-tons, cutoff ±5 octaves, autres = pleine plage.
  La PWM est désormais « OSC n SHAPE » dans la matrice (l'ancien bloc PWM · SHAPE MOD a disparu).
- **FILTER** : onglets F1 | F2 (type Ladder 24 / Ladder 12 / Band-pass, CUTOFF, EMPHASIS, AMOUNT OF CONTOUR = ENV 2, KBD 1/2 par filtre), routage SERIAL | PARALLEL (parallèle = moyenne des deux), FILTER MOD (molette) pour les deux. F2 est éteint par défaut.
- **ENVELOPES** : AMP (volume, fixe), ENV 2 (contour de filtre par défaut), ENV 3 (générale, avec VEL).
- **LFO** : LFO 1 et LFO 2 identiques (7 formes, sync tempo, RATE, DELAY), tous deux sources de matrice.
- **Rétroaction retirée** du mélangeur. Les anciens états perdent leurs routages PWM et leur rétroaction (version d'état 5).

## Identité du plugin
PLUGIN_CODE `WlfW`, fabricant `Plxs`, bundle `com.plexislabs.wolfywave`, état APVTS `WolfyWaveState` avec `stateVersion = 4`. Les réglages sauvegardés de Monty ne sont pas compatibles (autre identité).

## Feuille de route (non implémentée, mais non bloquée)
`Source/dsp/OscSource.h` est la jonction de sources interchangeables (`OscSourceKind::Analog` pour l'instant) : wavetable, PCM puis FM s'y brancheront par oscillateur. Séquenceur / arpégiateur : phase 2.

## Interprétations à connaître
- SYNC / RING : le maître est toujours OSC 1.
- PWM : la forme effective = Shape + INTENSITY·(1−Shape)·source (ENV = enveloppe du filtre, LFO 1/2 ramenés à 0…1). Sur les formes non impulsionnelles, la modulation agit sur le Shape (repli / 2e dent de scie).
- MOD MIX et molette Mod comme dans BOB ; OSC 4 CTRL actif par défaut (OSC 4 devient la source de modulation).
- X-MOD : facteur de FM = 1 + X-MOD·2·OSC 1, borné à 0…3 ; la hauteur moyenne est inchangée.
- TRANSPOSE agit sur la hauteur suivant le clavier et sur le suivi de clavier du filtre, pas sur OSC 4 quand KBD est coupé.
- AUTO DAMP : une voix volée ou redéclenchée s'éteint en 4 ms à son ancienne hauteur avant la nouvelle note.
- DISTORTION : tanh dans le domaine ×2, avant le chorus. CHORUS : modes I / II / I+II, deux LFO en opposition (L/R) ; réglages de profondeur interprétés (voir `Effects.h`).
- Les valeurs par défaut reproduisent la maquette, dont OSC 3 SYNC allumé. Le préréglage « Mono Brass » est en POLY, comme sur la maquette.
- BEND est un afficheur LCD ; le menu clic droit de BOB sur la molette est supprimé.
- Correctif hérité de BOB : un dépassement du limiteur de sortie a été corrigé.

## Validation
`tests/dsp_tests.cpp` : plus de 120 contrôles sur signaux synthétiques (oscillateurs, filtres, enveloppes, hauteur, SYNC/RING, PWM, X-MOD comparé à la théorie de Bessel, transposition, MONO/legato, AUTO DAMP, distorsion, chorus, fuzz de 40 patchs, stabilité pire cas). CPU mesuré : ≈11 % d'un cœur (8 voix), ≈40-45 % pire cas.
Le plugin complet (VST3 + Standalone) compile sous Linux ; la capture ci-dessus vient de ce binaire sous Xvfb. Non testé dans un DAW réel.
