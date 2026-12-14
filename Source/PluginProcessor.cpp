// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  PluginProcessor.cpp
// =============================================================================
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

WolfyWaveProcessor::WolfyWaveProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "WolfyWaveIIState", createParameterLayout())
{
    for (auto* id : allParameterIds()) pointers.add (apvts, id);
    for (int o = 0; o < plexis::kNumOscillators; ++o) apvts.addParameterListener (ParamID::srcTable[o], this);
    requestTablesFromParameters();
    loader.startThread();
    userDir = defaultUserPresetDir();
    rescanUserPresets();

    // programme de départ : Glass Bells (wavetable en vedette) plutôt que les valeurs de Mono Brass (VA)
    {
        const auto& presets = getFactoryPresets();
        for (size_t i = 0; i < presets.size(); ++i) if (std::string (presets[i].name) == "Glass Bells") { setCurrentProgram ((int) i); break; }
    }
}

WolfyWaveProcessor::~WolfyWaveProcessor()
{
    for (int o = 0; o < plexis::kNumOscillators; ++o) apvts.removeParameterListener (ParamID::srcTable[o], this);
    loader.signalThreadShouldExit();
    loader.notify();
    loader.stopThread (3000);
}

// ---- Tables wavetable ---------------------------------------------------------------
void WolfyWaveProcessor::requestTablesFromParameters()
{
    for (int o = 0; o < plexis::kNumOscillators; ++o)
        requestedTable[o].store ((int) std::lround (pointers.get (ParamID::srcTable[o])));
}

void WolfyWaveProcessor::parameterChanged (const juce::String& id, float value)
{
    for (int o = 0; o < plexis::kNumOscillators; ++o)
        if (id == ParamID::srcTable[o]) { requestedTable[o].store ((int) std::lround (value)); loader.notify(); return; }
}

// Publie, pour chaque source, la table demandée (construction éventuelle ~20 ms : jamais sur le fil audio)
void WolfyWaveProcessor::syncTables()
{
    for (int o = 0; o < plexis::kNumOscillators; ++o)
    {
        const int want = requestedTable[o].load();
        const plexis::WaveTable* t = nullptr;
        {
            std::lock_guard<std::mutex> g (tableMutex);
            if (want == loadedTable[o]) continue;
        }
        if (want >= 0 && want < plexis::kNumFactoryTables) t = plexis::WavetableLibrary::instance().factory (want);
        std::lock_guard<std::mutex> g (tableMutex);
        if (want >= plexis::kNumFactoryTables) t = userTable[o].get();     // « USER » : table importée (nulle = silence)
        sourceData[o].wavetable.store (t, std::memory_order_release);
        loadedTable[o] = want;
    }
}

juce::String WolfyWaveProcessor::getUserTableName (int source) const
{
    std::lock_guard<std::mutex> g (tableMutex);
    return juce::isPositiveAndBelow (source, plexis::kNumOscillators) ? userName[source] : juce::String();
}

bool WolfyWaveProcessor::importWavetable (int source, const juce::File& file, juce::String& message)
{
    if (! juce::isPositiveAndBelow (source, plexis::kNumOscillators)) { message = "Source invalide."; return false; }
    juce::MemoryBlock bytes;
    if (! file.loadFileAsData (bytes) || bytes.getSize() == 0) { message = "Lecture impossible : " + file.getFileName(); return false; }
    auto r = plexis::importWavetableFromWav (static_cast<const uint8_t*> (bytes.getData()), bytes.getSize());
    if (! r.ok) { message = juce::String::fromUTF8 (r.error.c_str()); return false; }

    auto table = plexis::buildWaveTable (file.getFileNameWithoutExtension().toUpperCase().toStdString(), r.frames);
    if (table == nullptr) { message = "Construction de la table impossible."; return false; }
    {
        std::lock_guard<std::mutex> g (tableMutex);
        if (userTable[source] != nullptr) retiredTables.push_back (userTable[source]);   // le fil audio peut encore la lire
        userTable[source] = table;
        userFrames[source] = std::move (r.frames);
        userName[source] = file.getFileNameWithoutExtension();
        if (requestedTable[source].load() >= plexis::kNumFactoryTables)
        { sourceData[source].wavetable.store (table.get(), std::memory_order_release); }
    }
    if (auto* prm = apvts.getParameter (ParamID::srcTable[source])) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) plexis::kNumFactoryTables));
    requestedTable[source].store (plexis::kNumFactoryTables);
    loader.notify();
    message = juce::String::fromUTF8 (r.info.c_str());
    return true;
}

bool WolfyWaveProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void WolfyWaveProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    scratchR.assign ((size_t) juce::jmax (samplesPerBlock, 4096), 0.0f);
    requestTablesFromParameters();
    syncTables();                                  // les tables sélectionnées sont prêtes avant le premier bloc
    engine.prepare ((float) sampleRate);
    setLatencySamples (plexis::SynthEngine::getLatencySamples());
    keyboardState.reset();
}

void WolfyWaveProcessor::handleMidi (const juce::MidiMessage& m)
{
    if      (m.isNoteOn())         engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())        engine.noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())
    {
        const float v = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
        engine.setPitchBend (v); shownPitch.store (v);
    }
    else if (m.isChannelPressure()) engine.setAftertouch ((float) m.getChannelPressureValue() / 127.0f);
    else if (m.isAftertouch())      engine.setAftertouch ((float) m.getAfterTouchValue() / 127.0f);
    else if (m.isController())
    {
        const int cc = m.getControllerNumber();
        if (cc == 1)  { const float v = (float) m.getControllerValue() / 127.0f; engine.setModWheel (v); shownMod.store (v); }
        else if (cc == 64) engine.setSustain (m.getControllerValue() >= 64);
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff (m.isAllSoundOff());
}

void WolfyWaveProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    // clavier à l'écran -> fusionné dans le flux MIDI
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) bpm = *b;

    fillSynthParams (pointers, synthParams, bpm);
    for (int o = 0; o < plexis::kNumOscillators; ++o) synthParams.osc[o].src.data = &sourceData[o];
    engine.setParams (synthParams);

    // molettes de l'interface
    if (uiPitchDirty.exchange (false)) engine.setPitchBend (uiPitch.load());
    if (uiModDirty.exchange (false))   engine.setModWheel (uiMod.load());

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R == nullptr)   // sortie mono (rare) : canal droit temporaire préalloué
    {
        if ((int) scratchR.size() < numSamples) scratchR.resize ((size_t) numSamples);
        R = scratchR.data();
    }

    // rendu précis à l'échantillon entre les événements MIDI
    int pos = 0;
    for (const auto meta : midi)
    {
        const int evPos = juce::jlimit (0, numSamples, meta.samplePosition);
        if (evPos > pos) { engine.render (L + pos, R + pos, evPos - pos); pos = evPos; }
        handleMidi (meta.getMessage());
    }
    if (pos < numSamples) engine.render (L + pos, R + pos, numSamples - pos);

    if (buffer.getNumChannels() == 1)
        for (int i = 0; i < numSamples; ++i) L[i] = 0.5f * (L[i] + R[i]);
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, numSamples);

    // vumètre de sortie (crête par canal sur le bloc)
    {
        float pl = 0.0f, pr = 0.0f;
        for (int i = 0; i < numSamples; ++i) { pl = juce::jmax (pl, std::abs (L[i])); pr = juce::jmax (pr, std::abs (R[i])); }
        if (pl > peakL.load()) peakL.store (pl);
        if (pr > peakR.load()) peakR.store (pr);
    }
    activeVoices.store (engine.getNumActiveVoices());
    const float pk = engine.consumeMixerPeak();
    if (pk > mixerPeak.load()) mixerPeak.store (pk);
}

// ---- Programmes (banque d'usine) ----------------------------------------------
int WolfyWaveProcessor::getNumPrograms() { std::lock_guard<std::mutex> g (entriesMutex); return (int) entries.size(); }
int WolfyWaveProcessor::getNumFactoryPresets() const { return (int) getFactoryPresets().size(); }

const juce::String WolfyWaveProcessor::getProgramName (int index)
{
    std::lock_guard<std::mutex> g (entriesMutex);
    return juce::isPositiveAndBelow (index, (int) entries.size()) ? entries[(size_t) index].name : juce::String();
}

std::vector<PresetEntry> WolfyWaveProcessor::getPresetEntries() const { std::lock_guard<std::mutex> g (entriesMutex); return entries; }

juce::File WolfyWaveProcessor::defaultUserPresetDir()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("PLEXIS Labs").getChildFile ("WolfyWaveII").getChildFile ("Presets");
}

void WolfyWaveProcessor::rescanUserPresets()
{
    std::vector<PresetEntry> list;
    const auto& factory = getFactoryPresets();
    for (const auto& f : factory)
    {
        PresetEntry e; e.name = f.name; e.category = "Other";
        for (const auto& m : factoryPresetMeta())
            if (e.name == m.name) { e.category = m.category; e.tags.addTokens (m.tags, ",", ""); break; }
        list.push_back (std::move (e));
    }
    juce::Array<juce::File> files;
    if (userDir.isDirectory()) userDir.findChildFiles (files, juce::File::findFiles, false, "*.wwpreset");
    juce::StringArray names;
    for (auto& f : files)
        if (auto xml = juce::XmlDocument::parse (f))
        {
            PresetEntry e; e.user = true; e.file = f;
            e.name = xml->getStringAttribute ("presetName", f.getFileNameWithoutExtension());
            e.category = xml->getStringAttribute ("presetCategory", "Other");
            e.tags.addTokens (xml->getStringAttribute ("presetTags"), ",", ""); e.tags.removeEmptyStrings();
            list.push_back (std::move (e));
        }
    std::stable_sort (list.begin() + (long) factory.size(), list.end(), [] (const PresetEntry& a, const PresetEntry& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    { std::lock_guard<std::mutex> g (entriesMutex); entries = std::move (list); }
}

static juce::String sanitizeFileName (const juce::String& n)
{
    juce::String out;
    for (auto c : n.trim()) out += (juce::CharacterFunctions::isLetterOrDigit (c) || c == ' ' || c == '-' || c == '_') ? c : (juce::juce_wchar) '_';
    return out.trim().substring (0, 60);
}

bool WolfyWaveProcessor::saveUserPreset (const juce::String& name, const juce::String& category, const juce::StringArray& tags, juce::String& error)
{
    const auto clean = sanitizeFileName (name);
    if (clean.isEmpty()) { error = "Nom de preset invalide"; return false; }
    if (! userDir.createDirectory().wasOk()) { error = "Dossier des presets utilisateur inaccessible : " + userDir.getFullPathName(); return false; }
    auto state = buildStateTree();
    state.removeProperty ("program", nullptr);
    state.setProperty ("presetName", name.trim(), nullptr);
    state.setProperty ("presetCategory", category, nullptr);
    juce::StringArray t; for (auto s : tags) { s = s.trim(); if (s.isNotEmpty()) t.addIfNotAlreadyThere (s); }
    state.setProperty ("presetTags", t.joinIntoString (","), nullptr);
    auto xml = state.createXml();
    if (xml == nullptr) { error = "Etat invalide"; return false; }
    const auto file = userDir.getChildFile (clean + ".wwpreset");
    if (! file.replaceWithText (xml->toString())) { error = "Ecriture impossible : " + file.getFullPathName(); return false; }
    rescanUserPresets();
    std::lock_guard<std::mutex> g (entriesMutex);
    for (size_t i = 0; i < entries.size(); ++i) if (entries[i].user && entries[i].file == file) currentProgram = (int) i;
    return true;
}

bool WolfyWaveProcessor::deleteUserPreset (int program, juce::String& error)
{
    juce::File f;
    { std::lock_guard<std::mutex> g (entriesMutex); if (! juce::isPositiveAndBelow (program, (int) entries.size()) || ! entries[(size_t) program].user) { error = "Seuls les presets utilisateur peuvent etre supprimes"; return false; } f = entries[(size_t) program].file; }
    if (! f.deleteFile()) { error = "Suppression impossible : " + f.getFullPathName(); return false; }
    if (currentProgram == program) currentProgram = 0;
    else if (currentProgram > program) --currentProgram;
    rescanUserPresets();
    return true;
}

void WolfyWaveProcessor::setCurrentProgram (int index)
{
    const auto& presets = getFactoryPresets();
    if (index >= (int) presets.size())                          // preset utilisateur : fichier .wwpreset
    {
        juce::File f;
        { std::lock_guard<std::mutex> g (entriesMutex); if (index < (int) entries.size() && entries[(size_t) index].user) f = entries[(size_t) index].file; }
        if (f == juce::File()) return;
        if (auto xml = juce::XmlDocument::parse (f)) { loadStateTree (juce::ValueTree::fromXml (*xml), true); currentProgram = index; }
        return;
    }
    if (! juce::isPositiveAndBelow (index, (int) presets.size())) return;
    currentProgram = index;

    // 1) tout aux valeurs par défaut, 2) valeurs du preset
    for (auto* id : allParameterIds())
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->getDefaultValue());

    for (const auto& [id, value] : presets[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

// ---- État ------------------------------------------------------------------------
juce::ValueTree WolfyWaveProcessor::buildStateTree()
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("stateVersion", kStateVersion, nullptr);   // état versionné dès la v1 (migrations futures : M2+)
    {   // tables importées : trames en float32 (base64), sauvegardées avec le preset du DAW
        std::lock_guard<std::mutex> g (tableMutex);
        for (int o = 0; o < plexis::kNumOscillators; ++o)
            if (! userFrames[o].empty())
            {
                juce::MemoryBlock mb (userFrames[o].data(), userFrames[o].size() * sizeof (float));
                state.setProperty ("userTable" + juce::String (o), mb.toBase64Encoding(), nullptr);
                state.setProperty ("userTableName" + juce::String (o), userName[o], nullptr);
            }
    }
    return state;
}

void WolfyWaveProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = buildStateTree().createXml()) copyXmlToBinary (*xml, destData);
}

// Migration de l'état sauvegardé vers kStateVersion : une étape par version, appliquées dans l'ordre.
// Les paramètres absents d'un ancien état prennent leur valeur par défaut (replaceState).
static void migrateState (juce::ValueTree& vt, int fromVersion)
{
    // 1 -> 2 : ajout de srcNType (défaut VA = comportement de Monty) : rien à convertir.
    // 2 -> 3 : ajout des paramètres wavetable (valeurs par défaut) et des tables importées : rien à convertir.
    // 3 -> 4 : ajout de srcNWarpMode / srcNWarpAmt (défaut OFF / 0 % = son inchangé) : rien à convertir.
    // 4 -> 5 (livraison D) : ajout du filtre 2, d'ENV 3, du LFO 2 général et de la matrice (valeurs par défaut = neutres).
    //      Les anciens paramètres supprimés (PWM · SHAPE MOD : pwmSource/pwmIntensity/osc*Pwm, rétroaction : fbLevel/fbOn)
    //      sont ignorés au chargement : un ancien état perd ses routages PWM et sa rétroaction.
    // 5 -> 6 (Wolfy Wave II, W2-1) : ajout par oscillateur de oscNPan / oscNFine / oscNRnd et de osc1Freq (défauts neutres : centre, 0 ct, phases aléatoires, 0 st).
    // 6 -> 7 (Wolfy Wave II, W2-2) : KEY TRACK continu (keyTrack / keyTrack2) remplace kbd1+kbd2 (1/3 + 2/3) ; les anciens états sont convertis.
    //      Nouveaux paramètres neutres : filter1On (actif), drive1/drive2, filterBalance, fbLevel (rétroaction du filtre) = 0.
    if (fromVersion < 7)
    {
        auto valueOf = [&vt] (const char* id, float def)
        {
            for (auto child : vt) if (child.getProperty ("id").toString() == id) return (float) child.getProperty ("value");
            return def;
        };
        auto put = [&vt] (const char* id, float v)
        {
            for (auto child : vt) if (child.getProperty ("id").toString() == id) { child.setProperty ("value", v, nullptr); return; }
            juce::ValueTree n ("PARAM"); n.setProperty ("id", id, nullptr); n.setProperty ("value", v, nullptr); vt.appendChild (n, nullptr);
        };
        put ("keyTrack",  (valueOf ("kbd1", 1.0f) > 0.5f ? 1.0f / 3.0f : 0.0f) + (valueOf ("kbd2", 0.0f) > 0.5f ? 2.0f / 3.0f : 0.0f));
        put ("keyTrack2", (valueOf ("kbd1b", 0.0f) > 0.5f ? 1.0f / 3.0f : 0.0f) + (valueOf ("kbd2b", 0.0f) > 0.5f ? 2.0f / 3.0f : 0.0f));
    }
    // 7 -> 8 (Wolfy Wave II, W2-2.1) : 4 filtres ; filterSerial / filterBalance remplacés par le routage de chaque filtre
    //      (série = « depuis le précédent », parallèle = entrées OSC + LEVEL ; BALANCE devient les LEVEL de F1 et F2).
    //      ENV 3 / ENV 4 et les sources de matrice 5-6 (neutres) sont ajoutés ; le filtre 2 garde l'enveloppe ENV 1 de l'ancienne version.
    if (fromVersion < 8)
    {
        auto valueOf = [&vt] (const char* id, float def)
        {
            for (auto child : vt) if (child.getProperty ("id").toString() == id) return (float) child.getProperty ("value");
            return def;
        };
        auto put = [&vt] (const char* id, float v)
        {
            for (auto child : vt) if (child.getProperty ("id").toString() == id) { child.setProperty ("value", v, nullptr); return; }
            juce::ValueTree n ("PARAM"); n.setProperty ("id", id, nullptr); n.setProperty ("value", v, nullptr); vt.appendChild (n, nullptr);
        };
        const bool f2on = valueOf ("filter2On", 0.0f) > 0.5f, parallel = valueOf ("filterSerial", 0.0f) > 0.5f;
        put (fltId (FltParam::EnvSrc, 1), 0.0f);
        if (f2on && parallel)
        {
            const float t = 0.5f + 0.5f * juce::jlimit (-1.0f, 1.0f, valueOf ("filterBalance", 0.0f));
            for (int k = (int) FltParam::InOsc1; k <= (int) FltParam::InNoise; ++k) put (fltId ((FltParam) k, 1), 1.0f);
            put (fltId (FltParam::FromPrev, 1), 0.0f); put (fltId (FltParam::FromPrev, 2), 0.0f); put (fltId (FltParam::FromPrev, 3), 0.0f);
            put (fltId (FltParam::Level, 0), 1.0f - t); put (fltId (FltParam::Level, 1), t);
        }
    }
    // 8 -> 9 (W2-3) : matrice à plat de 16 emplacements (source choisie par emplacement) ; les anciens emplacements
    //      modMdK (banque de source M, emplacement K) actifs sont recopiés dans l'ordre ; macros et courbes d'enveloppe neutres.
    if (fromVersion < 9)
    {
        auto valueOf = [&vt] (const juce::String& id)
        {
            for (auto child : vt) if (child.getProperty ("id").toString() == id) return (float) child.getProperty ("value");
            return 0.0f;
        };
        auto put = [&vt] (const char* id, float v)
        {
            for (auto child : vt) if (child.getProperty ("id").toString() == id) { child.setProperty ("value", v, nullptr); return; }
            juce::ValueTree n ("PARAM"); n.setProperty ("id", id, nullptr); n.setProperty ("value", v, nullptr); vt.appendChild (n, nullptr);
        };
        int slot = 0;
        for (int m = 1; m <= 6 && slot < plexis::kNumModSlots; ++m)
            for (int k = 1; k <= 8 && slot < plexis::kNumModSlots; ++k)
            {
                const float amt = valueOf ("mod" + juce::String (m) + "a" + juce::String (k));
                const float dst = valueOf ("mod" + juce::String (m) + "d" + juce::String (k));
                if (std::abs (amt) < 1.0e-4f || dst < 0.5f) continue;
                put (modSrcId (slot), (float) (m - 1)); put (modDestId (slot), dst); put (modAmountId (slot), amt);
                ++slot;
            }
    }
    // 9 -> 10 (v0.9.5) : AMP fusionnée avec l'ancienne ENV 1 -> ENV 1 (AMP), ENV 2, ENV 3, ENV 4 (l'ancienne ENV 4 disparaît) ;
    //      4 LFO ; sources de la matrice renumérotées (LFO 1..4, ENV 1..4, VELOCITY...) ; ENV AMT de chaque filtre : source décalée d'un cran.
    //      Anciennes sources : 0 LFO1, 1 LFO2, 2 ENV1(filtre), 3 ENV2, 4 ENV3, 5 ENV4, 6.. VELOCITY... -> nouvelles : 0, 1, 5, 6, 7, (supprimée), 8..
    if (fromVersion < 10)
    {
        auto find = [&vt] (const juce::String& id) -> juce::ValueTree
        {
            for (auto child : vt) if (child.getProperty ("id").toString() == id) return child;
            return {};
        };
        auto put = [&vt, &find] (const char* id, float v)
        {
            auto c = find (id);
            if (c.isValid()) { c.setProperty ("value", v, nullptr); return; }
            juce::ValueTree n ("PARAM"); n.setProperty ("id", id, nullptr); n.setProperty ("value", v, nullptr); vt.appendChild (n, nullptr);
        };
        for (int k = 0; k < plexis::kNumModSlots; ++k)
        {
            auto c = find (modSrcId (k));
            if (! c.isValid()) continue;
            const int old = juce::roundToInt ((float) c.getProperty ("value"));
            int now = old;
            if (old == 2) now = 5; else if (old == 3) now = 6; else if (old == 4) now = 7;
            else if (old == 5) { now = 0; put (modAmountId (k), 0.0f); }      // l'ancienne ENV 4 n'existe plus : emplacement neutralisé
            else if (old >= 6) now = old + 2;
            put (modSrcId (k), (float) now);
        }
        for (int f = 0; f < plexis::kNumFilters; ++f)
        {
            auto c = find (fltId (FltParam::EnvSrc, f));
            if (c.isValid()) put (fltId (FltParam::EnvSrc, f), (float) juce::jmin (3, juce::roundToInt ((float) c.getProperty ("value")) + 1));
        }
    }
    vt.setProperty ("stateVersion", kStateVersion, nullptr);
}

void WolfyWaveProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()) || xml->hasTagName ("WolfyWaveState"))     // WolfyWaveState : états de la v0.x
            loadStateTree (juce::ValueTree::fromXml (*xml), false);
}

void WolfyWaveProcessor::loadStateTree (juce::ValueTree vt, bool keepProgram)
{
    if (vt.getType() != apvts.state.getType())            // ancien nom d'arbre (v0.x) : même contenu sous le nouveau nom
    {
        juce::ValueTree n (apvts.state.getType());
        n.copyPropertiesFrom (vt, nullptr);
        for (auto child : vt) n.appendChild (child.createCopy(), nullptr);
        vt = n;
    }
    {
        {
            if (! keepProgram) currentProgram = vt.getProperty ("program", 0);
            vt.removeProperty ("presetName", nullptr); vt.removeProperty ("presetCategory", nullptr); vt.removeProperty ("presetTags", nullptr);
            migrateState (vt, (int) vt.getProperty ("stateVersion", 1));

            // tables importées : relues puis retirées de l'arbre (elles ne font pas partie des paramètres)
            for (int o = 0; o < plexis::kNumOscillators; ++o)
            {
                const juce::String key = "userTable" + juce::String (o), nameKey = "userTableName" + juce::String (o);
                std::shared_ptr<const plexis::WaveTable> table; std::vector<float> frames; juce::String name;
                if (vt.hasProperty (key))
                {
                    juce::MemoryBlock mb;
                    if (mb.fromBase64Encoding (vt.getProperty (key).toString()) && mb.getSize() == (size_t) plexis::kWtFrames * plexis::kWtFrameSize * sizeof (float))
                    {
                        frames.assign (static_cast<const float*> (mb.getData()), static_cast<const float*> (mb.getData()) + plexis::kWtFrames * plexis::kWtFrameSize);
                        name = vt.getProperty (nameKey).toString();
                        table = plexis::buildWaveTable (name.toUpperCase().toStdString(), frames);
                    }
                }
                vt.removeProperty (key, nullptr); vt.removeProperty (nameKey, nullptr);
                {
                    std::lock_guard<std::mutex> g (tableMutex);
                    if (userTable[o] != nullptr) retiredTables.push_back (userTable[o]);
                    userTable[o] = table; userFrames[o] = std::move (frames); userName[o] = name;
                    loadedTable[o] = -1;                       // force la republication
                }
            }
            apvts.replaceState (vt);
            requestTablesFromParameters();
            syncTables();
            loader.notify();

            for (auto* prm : getParameters())
                if (! std::isfinite (prm->getValue()))
                    prm->setValueNotifyingHost (prm->getDefaultValue());
        }
    }
    {
        const int n = getNumPrograms();
        if (currentProgram < 0 || currentProgram >= n) currentProgram = 0;
    }
}

juce::AudioProcessorEditor* WolfyWaveProcessor::createEditor() { return new WolfyWaveEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WolfyWaveProcessor(); }
