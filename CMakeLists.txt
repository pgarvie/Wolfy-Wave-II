# =============================================================================
#  PLEXIS Labs — Wolfy Wave II (Workstation Modulaire VA + Wavetable)
#  Construction : cmake -B build -A x64  &&  cmake --build build --config Release
# =============================================================================
cmake_minimum_required(VERSION 3.22)
project(WolfyWaveII VERSION 0.6.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # pas de dépendance VC++ redist

# ---- JUCE : copie locale (-DJUCE_DIR=...) ou téléchargement automatique ---------
set(JUCE_DIR "" CACHE PATH "Chemin vers une copie locale de JUCE (optionnel)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# VST3 uniquement durant la phase de développement ; Standalone activable à la fin (-DWOLFY2_BUILD_STANDALONE=ON)
option(WOLFY2_BUILD_STANDALONE "Construire aussi l'application autonome" OFF)
set(WOLFY2_FORMATS VST3)
if(WOLFY2_BUILD_STANDALONE)
    list(APPEND WOLFY2_FORMATS Standalone)
endif()

juce_add_plugin(WolfyWaveII
    COMPANY_NAME                "PLEXIS Labs"
    COMPANY_WEBSITE             ""
    BUNDLE_ID                   com.plexislabs.wolfywave2
    PLUGIN_MANUFACTURER_CODE    Plxs
    PLUGIN_CODE                 Wlf2
    PRODUCT_NAME                "Wolfy Wave II"
    DESCRIPTION                 "4-Source Modular Workstation (VA + Wavetable)"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             Instrument Synth
    COPY_PLUGIN_AFTER_BUILD     FALSE
    FORMATS                     ${WOLFY2_FORMATS})

target_sources(WolfyWaveII PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp)

target_include_directories(WolfyWaveII PRIVATE Source)

target_compile_definitions(WolfyWaveII PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(WolfyWaveII
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- Tests du moteur DSP (C++ pur, sans JUCE) ------------------------------------
add_executable(WolfyWaveIIDspTests tests/dsp_tests.cpp)
target_include_directories(WolfyWaveIIDspTests PRIVATE Source)

# Test du processeur hors hôte (tables, import .wav, état) : cmake -DWOLFY2_BUILD_HEADLESS_TEST=ON
option(WOLFY2_BUILD_HEADLESS_TEST "Construire WolfyWaveIIHeadlessTest" OFF)
if(WOLFY2_BUILD_HEADLESS_TEST)
    add_executable(WolfyWaveIIHeadlessTest tests/headless_processor_test.cpp)
    target_include_directories(WolfyWaveIIHeadlessTest PRIVATE Source)
    target_link_libraries(WolfyWaveIIHeadlessTest PRIVATE WolfyWaveII juce::juce_audio_utils juce::juce_audio_formats juce::juce_gui_basics juce::juce_recommended_config_flags)
    target_compile_definitions(WolfyWaveIIHeadlessTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=0)

    add_executable(WolfyWaveIIRenderUi tools/render_ui.cpp)
    target_include_directories(WolfyWaveIIRenderUi PRIVATE Source)
    target_link_libraries(WolfyWaveIIRenderUi PRIVATE WolfyWaveII juce::juce_audio_utils juce::juce_audio_formats juce::juce_gui_basics juce::juce_recommended_config_flags)
    target_compile_definitions(WolfyWaveIIRenderUi PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=0)
endif()