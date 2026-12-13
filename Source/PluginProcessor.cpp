// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  PluginProcessor.cpp
// =============================================================================
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

WolfyWaveProcessor::WolfyWaveProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "WolfyWaveState", createParameterLayout())
{
    for (auto* id : allParameterIds()) pointers.add (apvts, id);
    for (int o = 0; o < plexis::kNumOscillators; ++o) apvts.addParameterListener (ParamID::srcTable[o], this);
    requestTablesFromParameters();
    loader.startThread();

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
int WolfyWaveProcessor::getNumPrograms() { return (int) getFactoryPresets().size(); }

const juce::String WolfyWaveProcessor::getProgramName (int index)
{
    const auto& p = getFactoryPresets();
    return juce::isPositiveAndBelow (index, (int) p.size()) ? juce::String (p[(size_t) index].name) : juce::String();
}

void WolfyWaveProcessor::setCurrentProgram (int index)
{
    const auto& presets = getFactoryPresets();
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
void WolfyWaveProcessor::getStateInformation (juce::MemoryBlock& destData)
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
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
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
    vt.setProperty ("stateVersion", kStateVersion, nullptr);
}

void WolfyWaveProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto vt = juce::ValueTree::fromXml (*xml);
            currentProgram = vt.getProperty ("program", 0);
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

juce::AudioProcessorEditor* WolfyWaveProcessor::createEditor() { return new WolfyWaveEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WolfyWaveProcessor(); }
