# =============================================================================
#  PLEXIS Labs — Wolfy Wave II (synthé polyphonique VA + wavetable, 4 sources)
#  Construction : cmake -B build -A x64  &&  cmake --build build --config Release
# =============================================================================
cmake_minimum_required(VERSION 3.22)
project(WolfyWave VERSION 0.8.0 LANGUAGES C CXX)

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

option(WOLFY_BUILD_STANDALONE "Construire aussi l'application autonome" OFF)
set(WOLFY_FORMATS VST3)
if(WOLFY_BUILD_STANDALONE)
    list(APPEND WOLFY_FORMATS Standalone)
endif()

juce_add_plugin(WolfyWave
    COMPANY_NAME                "PLEXIS Labs"
    COMPANY_WEBSITE             ""
    BUNDLE_ID                   com.plexislabs.wolfywave2
    PLUGIN_MANUFACTURER_CODE    Plxs
    PLUGIN_CODE                 WlW2
    PRODUCT_NAME                "Wolfy Wave II"
    DESCRIPTION                 "Wolfy Wave II - 4-source VA + Wavetable Workstation Synthesizer"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             Instrument Synth
    COPY_PLUGIN_AFTER_BUILD     FALSE
    FORMATS                     ${WOLFY_FORMATS})

target_sources(WolfyWave PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp)

target_include_directories(WolfyWave PRIVATE Source)

target_compile_definitions(WolfyWave PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(WolfyWave
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- Tests du moteur DSP (C++ pur, sans JUCE) ------------------------------------
add_executable(WolfyDspTests tests/dsp_tests.cpp)
target_include_directories(WolfyDspTests PRIVATE Source)

# Test du processeur hors hôte (tables, import .wav, état) : cmake -DWOLFY_BUILD_HEADLESS_TEST=ON
option(WOLFY_BUILD_HEADLESS_TEST "Construire WolfyHeadlessTest" OFF)
if(WOLFY_BUILD_HEADLESS_TEST)
    add_executable(WolfyHeadlessTest tests/headless_processor_test.cpp)
    target_include_directories(WolfyHeadlessTest PRIVATE Source)
    target_link_libraries(WolfyHeadlessTest PRIVATE WolfyWave juce::juce_audio_utils juce::juce_audio_formats juce::juce_gui_basics juce::juce_recommended_config_flags)
    target_compile_definitions(WolfyHeadlessTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=0)
    add_executable(WolfyRenderUi tools/render_ui.cpp)
    target_include_directories(WolfyRenderUi PRIVATE Source)
    target_link_libraries(WolfyRenderUi PRIVATE WolfyWave juce::juce_audio_utils juce::juce_audio_formats juce::juce_gui_basics juce::juce_recommended_config_flags)
    target_compile_definitions(WolfyRenderUi PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=0)
endif()
