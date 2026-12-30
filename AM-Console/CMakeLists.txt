cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(AMConsole VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The saturation is not a copy: both plugins compile the same files of AM-Q, so they always sound the same.
set(AMQ "${CMAKE_CURRENT_SOURCE_DIR}/.." CACHE PATH "Path to AM-Q")
add_subdirectory(${AMQ}/ThirdParty.nosync/JUCE JUCE)

if(APPLE)
    set(FORMATS VST3 AU)
else()
    set(FORMATS VST3)
endif()

juce_add_plugin(AMConsole
    COMPANY_NAME "Onder Yigit Turk"
    BUNDLE_ID "com.nkaudio.amconsole"
    PLUGIN_MANUFACTURER_CODE Nkau
    PLUGIN_CODE Amcn
    FORMATS ${FORMATS}
    PRODUCT_NAME "AM Console"
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(AMConsole PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    ${AMQ}/Source/DSP/ConsoleDrive.cpp
    ${AMQ}/Source/DSP/Oversampler.cpp
    ${AMQ}/Source/UI/LookAndFeel.cpp
    ${AMQ}/Source/UI/Widgets.cpp)

target_include_directories(AMConsole PRIVATE Source ${AMQ}/Source)

target_compile_definitions(AMConsole PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(AMConsole
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
