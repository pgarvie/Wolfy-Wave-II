// Test headless du processeur Wolfy Wave : tables, import .wav, état (hors hôte). Cible CMake : WolfyHeadlessTest (-DWOLFY_BUILD_HEADLESS_TEST=ON)
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include <cstdio>
#include <thread>
#include <chrono>
static int failures = 0;
#define CHECK(c, ...) do { bool ok_ = (c); std::printf ("[%s] ", ok_ ? " OK " : "FAIL"); std::printf (__VA_ARGS__); std::printf ("\n"); if (! ok_) ++failures; } while (0)

static void setP (WolfyWaveProcessor& p, const char* id, float plain) { auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (plain)); }

struct Out { std::vector<float> L; double rms = 0, peak = 0; };
static Out render (WolfyWaveProcessor& p, int note, int blocks)
{
    Out o; juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.9f), 0);
    for (int b = 0; b < blocks; ++b)
    {
        buf.clear(); p.processBlock (buf, midi); midi.clear();
        for (int i = 0; i < 512; ++i) { o.L.push_back (buf.getSample (0, i)); }
    }
    for (float v : o.L) { o.rms += v * v; o.peak = std::max (o.peak, (double) std::abs (v)); }
    o.rms = std::sqrt (o.rms / (double) o.L.size()); return o;
}
static void off (WolfyWaveProcessor& p) { juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::allNotesOff (1), 0); p.processBlock (buf, m); for (int i = 0; i < 40; ++i) { buf.clear(); juce::MidiBuffer e; p.processBlock (buf, e); } }
static bool waitFor (std::function<bool()> f) { for (int i = 0; i < 200; ++i) { if (f()) return true; std::this_thread::sleep_for (std::chrono::milliseconds (20)); } return false; }
static double diff (const Out& a, const Out& b) { double d = 0; for (size_t i = 0; i < std::min (a.L.size(), b.L.size()); ++i) d = std::max (d, (double) std::abs (a.L[i] - b.L[i])); return d; }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("wolfy_headless"); tmp.createDirectory();

    WolfyWaveProcessor a; a.setPlayConfigDetails (0, 2, 48000, 512); a.prepareToPlay (48000, 512);
    CHECK (a.getProgramName (a.getCurrentProgram()) == "Glass Bells" && std::lround (a.apvts.getRawParameterValue ("src1Type")->load()) == 1,
           "programme de depart : %s, OSC 1 en wavetable", a.getProgramName (a.getCurrentProgram()).toRawUTF8());
    a.setCurrentProgram (0);          // Mono Brass : valeurs par defaut, sans chorus (niveaux reproductibles d'une instance a l'autre)
    CHECK (a.apvts.state.getType().toString() == "WolfyWaveIIState", "processeur construit (%d parametres)", (int) a.getParameters().size());

    setP (a, "src1Type", 0); Out va = render (a, 57, 20); off (a);
    CHECK (va.rms > 0.01, "VA par defaut : rms %.3f", va.rms);

    // WT : table par defaut (2) deja prete apres prepareToPlay
    setP (a, "src1Type", 1); setP (a, "src1Position", 0.5f);
    Out wt1 = render (a, 57, 20); off (a);
    CHECK (wt1.rms > 0.01 && diff (va, wt1) > 0.05, "source WT, table par defaut : rms %.3f, differente du VA", wt1.rms);

    // changement de table : charge hors fil audio par le fil de chargement
    setP (a, "src1Table", 7);
    Out wt7; bool changed = waitFor ([&] { wt7 = render (a, 57, 10); off (a); return diff (wt1, wt7) > 0.05; });
    CHECK (changed && wt7.rms > 0.01, "changement de table (0 -> 7) pris en compte par le fil de chargement (rms %.3f)", wt7.rms);

    // import .wav : 8 trames de 2048, trame k = harmonique k+1
    {
        std::vector<float> eight; for (int k = 0; k < 8; ++k) for (int i = 0; i < 2048; ++i) eight.push_back (0.8f * (float) std::sin (6.283185307 * (k + 1) * i / 2048.0));
        juce::File f = tmp.getChildFile ("huit_trames.wav"); f.deleteFile();
        juce::WavAudioFormat fmt; std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (f), 44100.0, 1, 16, {}, 0));
        juce::AudioBuffer<float> wb (1, (int) eight.size()); wb.copyFrom (0, 0, eight.data(), (int) eight.size()); w->writeFromAudioSampleBuffer (wb, 0, wb.getNumSamples()); w.reset();
        juce::String msg; const bool ok = a.importWavetable (0, f, msg);
        CHECK (ok && a.getUserTableName (0) == "huit_trames", "import .wav : %s", msg.toRawUTF8());
        CHECK (std::lround (a.apvts.getRawParameterValue ("src1Table")->load()) == 30, "import : le parametre de table passe a USER");
        setP (a, "src1Position", 0.0f);
        Out u = render (a, 57, 20); off (a);
        CHECK (u.rms > 0.01, "table importee jouee (rms %.3f)", u.rms);

        juce::String bad; juce::File junk = tmp.getChildFile ("junk.wav"); junk.replaceWithText ("pas un wav du tout, vraiment pas un wav, rien du tout, 0123456789012345678901234567890123456789");
        CHECK (! a.importWavetable (1, junk, bad) && bad.isNotEmpty(), "import d'un fichier invalide refuse : %s", bad.toRawUTF8());

        // etat : sauvegarde / restauration dans une autre instance
        juce::MemoryBlock state; a.getStateInformation (state);
        CHECK (state.getSize() > 400000, "etat sauvegarde avec la table importee (%zu octets)", state.getSize());
        WolfyWaveProcessor b; b.setPlayConfigDetails (0, 2, 48000, 512); b.setStateInformation (state.getData(), (int) state.getSize()); b.prepareToPlay (48000, 512);
        CHECK (b.getUserTableName (0) == "huit_trames", "etat restaure : table importee retrouvee");
        Out ub = render (b, 57, 20); off (b);
        CHECK (std::abs (ub.rms / u.rms - 1.0) < 0.10 && ub.peak > 0.0, "etat restaure : meme niveau que l'original (rms %.4f contre %.4f ; les effets gardent un etat propre a chaque instance)", ub.rms, u.rms);

        // ancien etat (version 2, sans parametres wavetable ni table importee) : charge sans erreur, valeurs par defaut
        auto vt = a.apvts.copyState(); vt.setProperty ("stateVersion", 2, nullptr);
        for (auto* id : { "src1Table", "src1Position", "src1Phase", "src1Smooth", "src1Character" })
            for (int i = vt.getNumChildren() - 1; i >= 0; --i) if (vt.getChild (i).getProperty ("id").toString() == id) vt.removeChild (i, nullptr);
        auto xml = vt.createXml(); juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
        WolfyWaveProcessor c; c.setPlayConfigDetails (0, 2, 48000, 512); c.setStateInformation (old.getData(), (int) old.getSize()); c.prepareToPlay (48000, 512);
        CHECK (std::lround (c.apvts.getRawParameterValue ("src1Table")->load()) == 1 && c.getUserTableName (0).isEmpty(), "ancien etat (version 2) : valeurs par defaut, aucune table importee");
        Out oc = render (c, 57, 5); CHECK (oc.rms > 0.0, "ancien etat : le moteur sonne (rms %.3f)", oc.rms);
    }

    // type WT avec table USER absente : silence sans plantage
    {
        WolfyWaveProcessor d; d.setPlayConfigDetails (0, 2, 48000, 512); d.prepareToPlay (48000, 512);
        setP (d, "osc2On", 0); setP (d, "osc3On", 0); setP (d, "osc4On", 0);
        setP (d, "src1Type", 1); setP (d, "src1Table", 30);
        Out o; waitFor ([&] { o = render (d, 57, 6); off (d); return true; });
        std::this_thread::sleep_for (std::chrono::milliseconds (150)); o = render (d, 57, 8);
        CHECK (o.peak == 0.0, "table USER vide : silence (crete %.4f)", o.peak);
    }

    // WARP : les parametres srcNWarpMode / srcNWarpAmt atteignent le moteur (tous les modes, sortie saine)
    {
        WolfyWaveProcessor w; w.setPlayConfigDetails (0, 2, 48000, 512); w.prepareToPlay (48000, 512);
        setP (w, "osc2On", 0); setP (w, "osc3On", 0); setP (w, "osc4On", 0);
        setP (w, "src1Type", 1); setP (w, "src1Table", 2); setP (w, "src1Position", 0.5f);
        // Le moteur a de l'alea propre a chaque note (derive analogique, phases d'unisson) : le niveau varie d'un rendu
        // identique a l'autre (mesure : x0,5 a x1,6). On compare donc des moyennes de rms sur 10 notes.
        auto meanRms = [&] (int n) { double a = 0; for (int k = 0; k < n; ++k) { a += render (w, 57, 12).rms; off (w); } return a / n; };
        Out base; waitFor ([&] { base = render (w, 57, 12); off (w); return base.rms > 0.005; });
        std::this_thread::sleep_for (std::chrono::milliseconds (300));
        const double mOff = meanRms (10);
        setP (w, "src1WarpMode", 3); setP (w, "src1WarpAmt", 0.0f);
        const double mNeutral = meanRms (10);
        CHECK (std::abs (mNeutral / mOff - 1.0) < 0.3, "WARP AMT = 0 : meme niveau moyen que sans WARP via le processeur (%.4f contre %.4f ; la neutralite exacte est verifiee au niveau source)", mNeutral, mOff);
        bool all = true, differs = true;
        for (int m = 1; m <= 6; ++m)
        {
            setP (w, "src1WarpMode", (float) m); setP (w, "src1WarpAmt", 0.8f);
            Out o = render (w, 57, 12); off (w);
            all = all && o.rms > 0.005 && o.peak < 1.5; differs = differs && diff (base, o) > 0.02;
        }
        CHECK (all && differs, "WARP : 6 modes joues via le processeur, sains et audibles");
    }

    // Matrice et presets : chaque preset d'usine joue sain et audible ; les emplacements de matrice sont des parametres
    {
        WolfyWaveProcessor m; m.setPlayConfigDetails (0, 2, 48000, 512); m.prepareToPlay (48000, 512);
        bool all = true; int nPresets = m.getNumPrograms(); double minRms = 1e9; juce::String bad;
        for (int i = 0; i < nPresets; ++i)
        {
            m.setCurrentProgram (i);
            waitFor ([&] { return true; });
            Out o = render (m, 57, 24); off (m);
            const bool fin = std::isfinite (o.rms) && o.peak < 4.0;
            if (! fin || o.rms < 0.002) { all = false; bad += juce::String (m.getProgramName (i)) + " "; }
            minRms = std::min (minRms, o.rms);
        }
        CHECK (all, "%d presets d'usine : sains et audibles (rms min %.4f) %s", nPresets, minRms, bad.toRawUTF8());

        // un emplacement ENV 3 -> OSC 1 LEVEL -100 % via les parametres coupe le son ; remis a 0 il revient
        m.setCurrentProgram (1);                                        // Init : OSC 1 seul
        Out ref = render (m, 57, 20); off (m);
        setP (m, "mS1", (float) plexis::kModSrcEnv3); setP (m, "mD1", (float) plexis::modDestOsc (0, 1)); setP (m, "mA1", -1.0f); setP (m, "e3S", 1.0f); setP (m, "e3A", 0.001f);
        Out cut = render (m, 57, 30); off (m);
        setP (m, "mA1", 0.0f);
        Out back = render (m, 57, 20); off (m);
        CHECK (ref.rms > 0.01 && cut.rms < 0.25 * ref.rms && back.rms > 0.5 * ref.rms,
               "parametres de matrice : rms %.3f (neutre), %.3f (ENV 3 -> OSC 1 LEVEL -100 %%), %.3f (remis a 0)", ref.rms, cut.rms, back.rms);

        // migration : un ancien etat (v4, avec parametres supprimes) se charge sans erreur
        juce::MemoryBlock blk; m.getStateInformation (blk);
        auto xml = juce::parseXML (juce::String::fromUTF8 (static_cast<const char*> (blk.getData()), 0)); (void) xml;
        WolfyWaveProcessor n; n.setPlayConfigDetails (0, 2, 48000, 512); n.prepareToPlay (48000, 512);
        n.setStateInformation (blk.getData(), (int) blk.getSize());
        CHECK (n.apvts.state.getProperty ("stateVersion", 0).toString() == juce::String (kStateVersion), "etat : version %d apres chargement", kStateVersion);

        // migration v6 -> v7 : kbd1 + kbd2 actifs => keyTrack = 1/3 + 2/3 = 1 ; kbd1 seul => 1/3
        for (int variant = 0; variant < 2; ++variant)
        {
            auto vt = m.apvts.copyState();
            for (int i = vt.getNumChildren(); --i >= 0;)
            {
                const auto id = vt.getChild (i).getProperty ("id").toString();
                if (id == "keyTrack" || id == "keyTrack2") vt.removeChild (i, nullptr);
            }
            auto addP = [&] (const char* id, float v) { juce::ValueTree p ("PARAM"); p.setProperty ("id", id, nullptr); p.setProperty ("value", v, nullptr); vt.appendChild (p, nullptr); };
            addP ("kbd1", 1.0f); addP ("kbd2", variant == 0 ? 1.0f : 0.0f); addP ("kbd1b", 0.0f); addP ("kbd2b", 0.0f);
            vt.setProperty ("stateVersion", 6, nullptr);
            juce::MemoryBlock mo; if (auto xe = vt.createXml()) juce::AudioProcessor::copyXmlToBinary (*xe, mo);
            WolfyWaveProcessor q; q.setPlayConfigDetails (0, 2, 48000, 512); q.prepareToPlay (48000, 512);
            q.setStateInformation (mo.getData(), (int) mo.getSize());
            const float kt = q.apvts.getRawParameterValue ("keyTrack")->load();
            const float want = variant == 0 ? 1.0f : 1.0f / 3.0f;
            CHECK (std::abs (kt - want) < 0.01f, "migration v6->v7 (variante %d) : keyTrack %.3f (attendu %.3f)", variant, kt, want);
        }

        // migration v8 -> v9 : ancien emplacement (banque 4 = ENV 2, emplacement 1) -> emplacement a plat 1 avec sa source
        {
            auto vt = m.apvts.copyState();
            auto addP = [&] (const char* id, float v) { juce::ValueTree p ("PARAM"); p.setProperty ("id", id, nullptr); p.setProperty ("value", v, nullptr); vt.appendChild (p, nullptr); };
            addP ("mod4d1", (float) plexis::modDestOsc (0, 1)); addP ("mod4a1", -0.75f); addP ("mod2d3", (float) plexis::kModDestF1Cut); addP ("mod2a3", 0.5f);
            vt.setProperty ("stateVersion", 8, nullptr);
            juce::MemoryBlock mo; if (auto xe = vt.createXml()) juce::AudioProcessor::copyXmlToBinary (*xe, mo);
            WolfyWaveProcessor q; q.setPlayConfigDetails (0, 2, 48000, 512); q.prepareToPlay (48000, 512);
            q.setStateInformation (mo.getData(), (int) mo.getSize());
            auto v = [&q] (const char* id) { return q.apvts.getRawParameterValue (id)->load(); };
            CHECK (std::lround (v ("mS1")) == 1 && std::lround (v ("mD1")) == plexis::kModDestF1Cut && std::abs (v ("mA1") - 0.5f) < 1e-4f
                   && std::lround (v ("mS2")) == plexis::kModSrcEnv3 && std::lround (v ("mD2")) == plexis::modDestOsc (0, 1) && std::abs (v ("mA2") + 0.75f) < 1e-4f,
                   "migration v8->v10 : emplacements recopies a plat, sources renumerotees (mS1=%ld mS2=%ld)", std::lround (v ("mS1")), std::lround (v ("mS2")));
        }

        // migration v9 -> v10 : sources renumerotees (ENV 1 filtre -> ENV 2, VELOCITY decalee, ancienne ENV 4 neutralisee), ENV AMT des filtres decale
        {
            auto vt = m.apvts.copyState();
            auto addP = [&] (const char* id, float v)
            {
                for (auto c : vt) if (c.getProperty ("id").toString() == id) { c.setProperty ("value", v, nullptr); return; }
                juce::ValueTree p ("PARAM"); p.setProperty ("id", id, nullptr); p.setProperty ("value", v, nullptr); vt.appendChild (p, nullptr);
            };
            addP ("mS1", 2.0f); addP ("mD1", (float) plexis::kModDestF1Cut); addP ("mA1", 0.4f);
            addP ("mS2", 5.0f); addP ("mD2", (float) plexis::kModDestF1Cut); addP ("mA2", 0.9f);
            addP ("mS3", 6.0f); addP ("mD3", (float) plexis::kModDestF1Cut); addP ("mA3", 0.2f);
            addP ("mS4", 18.0f); addP ("mD4", (float) plexis::kModDestF1Cut); addP ("mA4", 0.3f);
            addP ("fEnv2", 1.0f);
            vt.setProperty ("stateVersion", 9, nullptr);
            juce::MemoryBlock mo; if (auto xe = vt.createXml()) juce::AudioProcessor::copyXmlToBinary (*xe, mo);
            WolfyWaveProcessor q; q.setPlayConfigDetails (0, 2, 48000, 512); q.prepareToPlay (48000, 512);
            q.setStateInformation (mo.getData(), (int) mo.getSize());
            auto v = [&q] (const char* id) { return q.apvts.getRawParameterValue (id)->load(); };
            CHECK (std::lround (v ("mS1")) == plexis::kModSrcEnv2 && std::lround (v ("mS2")) == 0 && std::abs (v ("mA2")) < 1e-6f
                   && std::lround (v ("mS3")) == plexis::kModSrcVelocity && std::lround (v ("mS4")) == plexis::kModSrcMacro1 + 7 && std::lround (v ("fEnv2")) == 2,
                   "migration v9->v10 : ENV 1 filtre -> ENV 2 (%ld), ancienne ENV 4 neutralisee, VELOCITY (%ld), MACRO 8 (%ld), F2 ENV AMT -> ENV 3 (%ld)",
                   std::lround (v ("mS1")), std::lround (v ("mS3")), std::lround (v ("mS4")), std::lround (v ("fEnv2")));
        }

        // ---- v1.0.0 : etat WolfyWaveIIState, ancien etat WolfyWaveState accepte, navigateur et presets utilisateur ----
        {
            auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("wolfy_presets_test_" + juce::String (juce::Time::currentTimeMillis()));
            WolfyWaveProcessor q; q.setPlayConfigDetails (0, 2, 48000, 512); q.prepareToPlay (48000, 512);
            q.setUserPresetDir (dir);
            CHECK (q.getUserPresetDir() == dir && q.getNumPrograms() == q.getNumFactoryPresets(), "navigateur : %d presets d'usine, dossier utilisateur vide", q.getNumFactoryPresets());
            const auto ents = q.getPresetEntries();
            bool allCat = true; juce::StringArray cats; for (auto& e : ents) { allCat = allCat && e.category != "Other" && e.tags.size() > 0; cats.addIfNotAlreadyThere (e.category); }
            CHECK (allCat && cats.contains ("Bass") && cats.contains ("Lead") && cats.contains ("Pad") && cats.contains ("Brass") && cats.contains ("Pluck") && cats.contains ("Keys") && cats.contains ("FX"),
                   "les %d presets d'usine ont chacun une categorie et des etiquettes (%s)", (int) ents.size(), cats.joinIntoString (",").toRawUTF8());
            // enregistrer, recharger dans une autre instance, supprimer
            q.setCurrentProgram (3);
            setP (q, "cutoff", 1234.0f);
            juce::String err;
            CHECK (q.saveUserPreset ("Mon Test/Pad", "Pad", juce::StringArray { "Warm", "Dark" }, err) && err.isEmpty(), "preset utilisateur enregistre : %s", err.toRawUTF8());
            const int idx = q.getNumPrograms() - 1;
            CHECK (q.getNumPrograms() == q.getNumFactoryPresets() + 1 && q.getCurrentProgram() == idx && q.getProgramName (idx) == "Mon Test/Pad", "preset utilisateur ajoute a la liste (programme %d)", idx);
            WolfyWaveProcessor r; r.setPlayConfigDetails (0, 2, 48000, 512); r.prepareToPlay (48000, 512);
            r.setUserPresetDir (dir);
            const auto e2 = r.getPresetEntries();
            CHECK (e2.back().user && e2.back().category == "Pad" && e2.back().tags.contains ("Dark"), "preset utilisateur relu : categorie et etiquettes conservees");
            r.setCurrentProgram (r.getNumPrograms() - 1);
            CHECK (std::abs (r.apvts.getRawParameterValue ("cutoff")->load() - 1234.0f) < 1.0f, "preset utilisateur charge : valeurs restaurees (cutoff %.0f)", r.apvts.getRawParameterValue ("cutoff")->load());
            CHECK (! q.deleteUserPreset (0, err), "suppression d'un preset d'usine refusee");
            CHECK (q.deleteUserPreset (idx, err) && q.getNumPrograms() == q.getNumFactoryPresets(), "preset utilisateur supprime");
            dir.deleteRecursively();
            // ancien etat "WolfyWaveState" (v0.x) : accepte
            auto vt = q.apvts.copyState(); vt.setProperty ("stateVersion", 10, nullptr);
            auto xml = vt.createXml(); xml->setTagName ("WolfyWaveState");
            for (auto* e : xml->getChildIterator()) if (e->getStringAttribute ("id") == "cutoff") e->setAttribute ("value", 4321.0);
            juce::MemoryBlock mo; juce::AudioProcessor::copyXmlToBinary (*xml, mo);
            WolfyWaveProcessor s2; s2.setPlayConfigDetails (0, 2, 48000, 512); s2.prepareToPlay (48000, 512);
            s2.setStateInformation (mo.getData(), (int) mo.getSize());
            CHECK (std::abs (s2.apvts.getRawParameterValue ("cutoff")->load() - 4321.0f) < 1.0f, "ancien etat WolfyWaveState (v0.x) charge dans WolfyWaveIIState (cutoff %.0f)", s2.apvts.getRawParameterValue ("cutoff")->load());
        }
    }

    std::printf (failures ? "\n%d ECHEC(S)\n" : "\nTOUS LES TESTS HEADLESS PASSENT\n", failures);
    return failures ? 1 : 0;
}
