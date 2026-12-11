// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  PluginProcessor.h
// =============================================================================
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "dsp/SynthEngine.h"
#include "dsp/wavetable/WavetableLibrary.h"
#include "dsp/wavetable/WavImport.h"
#include <mutex>

// Version du format d'état sauvegardé (preset DAW). À incrémenter à chaque changement de schéma,
// avec l'étape de migration correspondante dans migrateState (PluginProcessor.cpp).
//   1 : M1 (hérité de Monty)    2 : M2 (type de source par rangée : srcNType)
//   3 : livraison A (paramètres wavetable srcNTable / Position / Phase / Smooth / Character ; tables importées « userTableN »)
//   4 : livraison C (WARP : srcNWarpMode / srcNWarpAmt)
inline constexpr int kStateVersion = 5;

class WolfyWaveProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener
{
public:
    WolfyWaveProcessor();
    ~WolfyWaveProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;    // clavier visuel de l'éditeur

    // ---- lien interface <-> audio (sans verrou) -------------------------------------
    int   getActiveVoiceCount() const { return activeVoices.load(); }
    float consumeMixerPeak()          { return mixerPeak.exchange (0.0f); }
    // crêtes de sortie (vumètre L/R) depuis le dernier appel
    void  consumeOutputPeaks (float& l, float& r) { l = peakL.exchange (0.0f); r = peakR.exchange (0.0f); }

    // molettes à l'écran : l'interface écrit, l'audio applique ; le MIDI met à jour l'affichage
    void  setUiPitchBend (float v)  { uiPitch.store (v); uiPitchDirty.store (true); shownPitch.store (v); }
    void  setUiModWheel  (float v)  { uiMod.store (v);   uiModDirty.store (true);   shownMod.store (v); }
    float getShownPitchBend() const { return shownPitch.load(); }
    float getShownModWheel() const  { return shownMod.load(); }

    // ---- tables wavetable ------------------------------------------------------------
    // Importe un .wav (règles : voir WavImport.h) comme table « USER » de la source n (0..3).
    // À appeler depuis le fil de l'interface. Retourne false et un message en cas d'échec.
    bool importWavetable (int source, const juce::File& file, juce::String& message);
    juce::String getUserTableName (int source) const;
    // Table actuellement publiée pour la source (immuable, jamais libérée avant la destruction) ; nullptr si pas prête
    const plexis::WaveTable* getDisplayTable (int source) const { return sourceData[source].wavetable.load (std::memory_order_acquire); }

private:
    void parameterChanged (const juce::String& id, float value) override;
    void syncTables();                                  // construit / publie les tables demandées (hors fil audio)
    void requestTablesFromParameters();
    void handleMidi (const juce::MidiMessage& m);

    plexis::SynthEngine engine;
    plexis::SynthParams synthParams;
    ParamPointers pointers;
    std::vector<float> scratchR;
    int currentProgram = 0;
    std::atomic<int> activeVoices { 0 };
    std::atomic<float> mixerPeak { 0.0f }, peakL { 0.0f }, peakR { 0.0f };
    std::atomic<float> uiPitch { 0.0f }, uiMod { 0.0f }, shownPitch { 0.0f }, shownMod { 0.0f };
    std::atomic<bool> uiPitchDirty { false }, uiModDirty { false };

    // Tables : SourceData à adresse stable lue par le moteur ; le contenu pointé est immuable et jamais libéré
    // avant la destruction du plugin (anciennes tables importées conservées dans retiredTables).
    struct Loader : juce::Thread
    {
        explicit Loader (WolfyWaveProcessor& o) : juce::Thread ("WolfyWave tables"), owner (o) {}
        void run() override { while (! threadShouldExit()) { owner.syncTables(); wait (-1); } }
        WolfyWaveProcessor& owner;
    };
    plexis::SourceData sourceData[plexis::kNumOscillators];
    std::atomic<int> requestedTable[plexis::kNumOscillators] { { 1 }, { 1 }, { 1 }, { 1 } };
    int loadedTable[plexis::kNumOscillators] { -1, -1, -1, -1 };
    mutable std::mutex tableMutex;                      // userTable, userFrames, userName, retiredTables, loadedTable
    std::shared_ptr<const plexis::WaveTable> userTable[plexis::kNumOscillators];
    std::vector<float> userFrames[plexis::kNumOscillators];      // trames de la table importée (sauvées dans l'état)
    juce::String userName[plexis::kNumOscillators];
    std::vector<std::shared_ptr<const plexis::WaveTable>> retiredTables;
    Loader loader { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WolfyWaveProcessor)
};
