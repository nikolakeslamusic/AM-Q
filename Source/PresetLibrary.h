#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace sq
{
/** A preset file found on this computer. */
struct Preset
{
    juce::File file;
    juce::String id;        // "product/folder/name"
    bool exact = false;     // false: uses something AM-Q has no control for, the rest is loaded
    juce::String name() const { return id.fromLastOccurrenceOf ("/", false, false); }
};

/** All presets found, in menu order (read once, on first use). */
const std::vector<Preset>& presetLibrary();

/** Sets the EQ and the output from a preset; console, analyzer and display are left alone. */
bool loadPreset (const Preset&, juce::AudioProcessorValueTreeState&);
} // namespace sq
