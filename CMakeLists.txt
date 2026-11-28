cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(StructQ VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(STRUCTQ_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty.nosync/JUCE" CACHE PATH "Path to JUCE")
add_subdirectory(${STRUCTQ_JUCE_DIR} JUCE)

if(APPLE)
    set(AMK_FORMATS VST3 AU)
else()
    set(AMK_FORMATS VST3)
endif()

juce_add_plugin(StructQ
    COMPANY_NAME "NK Audio"
    BUNDLE_ID "com.nkaudio.amkeq"
    PLUGIN_MANUFACTURER_CODE Nkau
    PLUGIN_CODE Stq4
    FORMATS ${AMK_FORMATS}
    PRODUCT_NAME "AMK EQ"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx EQ
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(StructQ PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/DSP/FilterDesign.cpp
    Source/DSP/TransientSplitter.cpp
    Source/DSP/EQBand.cpp
    Source/DSP/LinearPhaseEngine.cpp
    Source/UI/LookAndFeel.cpp
    Source/UI/SpectrumAnalyzer.cpp
    Source/UI/EQDisplay.cpp
    Source/UI/BandPanel.cpp
    Source/UI/Widgets.cpp
    Source/DSP/ConsoleDrive.cpp)

target_include_directories(StructQ PRIVATE Source)

target_compile_definitions(StructQ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(StructQ
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
