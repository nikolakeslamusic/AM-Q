#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/FilterTypes.h"

namespace sq
{
namespace ID
{
    inline juce::String band (int b, const char* name) { return "b" + juce::String (b) + "_" + name; }

    static constexpr const char* outGain    = "out_gain";
    static constexpr const char* autoGain   = "auto_gain";
    static constexpr const char* invert     = "invert";
    static constexpr const char* phaseMode  = "phase_mode";
    static constexpr const char* tsSens     = "ts_sens";
    static constexpr const char* tsSmooth   = "ts_smooth";
    static constexpr const char* tsBalance  = "ts_balance";
    static constexpr const char* anaMode    = "ana_mode";
    static constexpr const char* anaTilt    = "ana_tilt";
    static constexpr const char* anaHold    = "ana_hold";
    static constexpr const char* dispRange  = "disp_range";
    static constexpr const char* gainScale  = "gain_scale";
    static constexpr const char* driveAmt   = "drive_amt";
    static constexpr const char* driveType  = "drive_type";
    static constexpr const char* driveTrim  = "drive_trim";
    static constexpr const char* driveMix   = "drive_mix";
    static constexpr const char* anaRes     = "ana_res";
    static constexpr const char* anaSpeed   = "ana_speed";
    static constexpr const char* anaFreeze  = "ana_freeze";
    static constexpr const char* anaRange   = "ana_range";
    static constexpr const char* analogEq   = "analog_eq";
    static constexpr const char* satOrder   = "sat_order";
    static constexpr const char* satQuality = "sat_os";
    static constexpr const char* tsOn       = "ts_on";
}

juce::StringArray filterTypeNames();
juce::StringArray slopeNames();
juce::StringArray channelNames();
juce::StringArray placementNames();
juce::StringArray driveTypeNames();

juce::String freqToString (float hz);
float stringToFreq (const juce::String& text);

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
} // namespace sq
