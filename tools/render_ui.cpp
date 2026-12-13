// Rend l'interface hors écran en PNG (contrôle visuel). Usage : WolfyRenderUi sortie.png [source 0..3] [type 0|1] [table] [position 0..1] [ppg 0|1] [warpMode 0..6] [warpAmt 0..1] [mainTab 0..2] [subTab 0..3] [wtEdit -1..3] [sequence "m1,s2,..."]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include <thread>
#include <chrono>
static void setP (WolfyWaveProcessor& p, const char* id, float plain) { auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (plain)); }
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) return 1;
    const int src = argc > 2 ? std::atoi (argv[2]) : 0;
    const int type = argc > 3 ? std::atoi (argv[3]) : 0;
    const int table = argc > 4 ? std::atoi (argv[4]) : 1;
    const float pos = argc > 5 ? (float) std::atof (argv[5]) : 0.0f;
    const int ppg = argc > 6 ? std::atoi (argv[6]) : 0;
    const int warp = argc > 7 ? std::atoi (argv[7]) : 0;
    const float warpAmt = argc > 8 ? (float) std::atof (argv[8]) : 0.0f;
    const int mainTab = argc > 9 ? std::atoi (argv[9]) : 1;
    const int subTab = argc > 10 ? std::atoi (argv[10]) : 0;
    const int wtEdit = argc > 11 ? std::atoi (argv[11]) : -1;
    const juce::String seq = argc > 12 ? argv[12] : "";
    WolfyWaveProcessor proc;
    proc.prepareToPlay (44100.0, 512);
    const char* typeIds[] = { ParamID::src1Type, ParamID::src2Type, ParamID::src3Type, ParamID::src4Type };
    setP (proc, typeIds[src], (float) type);
    setP (proc, ParamID::srcTable[src], (float) table);
    setP (proc, ParamID::srcPosition[src], pos);
    setP (proc, ParamID::srcCharacter[src], (float) ppg);
    setP (proc, ParamID::srcWarpMode[src], (float) warp); setP (proc, ParamID::srcWarpAmt[src], warpAmt);
    proc.apvts.state.setProperty ("uiSource", src, nullptr);
    proc.apvts.state.setProperty ("uiScale", 1.0, nullptr);
    proc.apvts.state.setProperty ("uiMainTab", mainTab, nullptr); proc.apvts.state.setProperty ("uiSubTab", subTab, nullptr);
    proc.apvts.state.setProperty ("uiWtEdit", wtEdit, nullptr);
    if (const char* sets = std::getenv ("WOLFY_SET"))          // « id=valeur;id=valeur » appliqué avant l'ouverture de l'éditeur
        for (auto& kv : juce::StringArray::fromTokens (juce::String (sets), ";", ""))
            if (kv.contains ("=")) setP (proc, kv.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    proc.apvts.state.setProperty ("uiSeq", seq, nullptr);
    std::this_thread::sleep_for (std::chrono::milliseconds (4000));
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize (1800, 878);
    std::this_thread::sleep_for (std::chrono::milliseconds (200));
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File f (argv[1]); f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    ed.reset();
    return 0;
}
