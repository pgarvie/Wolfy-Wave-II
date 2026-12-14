// =============================================================================
//  PLEXIS Labs — Wolfy Wave II
//  PresetMeta.h : catégorie et étiquettes d'ambiance des presets d'usine
// =============================================================================
#pragma once
#include <juce_core/juce_core.h>

struct PresetMeta { const char* name; const char* category; const char* tags; };

inline const std::vector<PresetMeta>& factoryPresetMeta()
{
    static const std::vector<PresetMeta> m {
        { "Mono Brass",          "Brass",   "Warm,Classic" },
        { "Init",                "Init",    "Basic" },
        { "Morph Pad",           "Pad",     "Evolving,Soft,Wavetable" },
        { "Glass Bells",         "Keys",    "Bright,Bell,Wavetable" },
        { "Vowel Talker",        "Lead",    "Vocal,Evolving,Wavetable" },
        { "Digital Lead",        "Lead",    "Bright,Digital" },
        { "Sync Warp Lead",      "Lead",    "Aggressive,Digital" },
        { "PPG Waves",           "Pad",     "Vintage,Digital,Wavetable" },
        { "Fold Bass",           "Bass",    "Aggressive,Digital" },
        { "Mirror Strings",      "Strings", "Soft,Wavetable" },
        { "PWM Strings",         "Strings", "Warm,Vintage,Analog" },
        { "Dual Filter Formant", "Pad",     "Vocal,Evolving" },
        { "Warm Bass",           "Bass",    "Warm,Analog" },
        { "Moog Lead",           "Lead",    "Warm,Analog,Vintage" },
        { "Fat Unison Lead",     "Lead",    "Aggressive,Wide" },
        { "Analog Pad",          "Pad",     "Warm,Analog,Soft" },
        { "Sync Sweep",          "FX",      "Aggressive,Evolving" },
        { "X-MOD Bell",          "Keys",    "Bright,Bell,Metallic" },
        { "X-MOD Growl",         "Bass",    "Aggressive,Dark" },
        { "Brass Section",       "Brass",   "Bright,Analog" },
        { "Pluck",               "Pluck",   "Bright,Short" },
        { "Acid Line",           "Bass",    "Aggressive,Analog" },
        { "Supersaw",            "Lead",    "Wide,Bright" },
        { "Wobble",              "Bass",    "Aggressive,Dark" },
        { "Ensemble",            "Strings", "Wide,Warm" },
    };
    return m;
}

// Catégories proposées dans le navigateur et à l'enregistrement
inline const juce::StringArray& presetCategories()
{
    static const juce::StringArray c { "Bass", "Lead", "Pad", "Brass", "Strings", "Pluck", "Keys", "FX", "Init", "Other" };
    return c;
}
