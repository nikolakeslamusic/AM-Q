#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "DSP/ConsoleDrive.h"

/** The console saturation of AM-Q on its own. */
class AMConsoleProcessor : public juce::AudioProcessor
{
public:
    AMConsoleProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override { drive.reset(); }
    void reset() override { drive.reset(); silent = 0; }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    /** The host's bypass: the stage fades out and is an exact bypass. */
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    /** Highest output level since the last call (linear). */
    float takePeak (int ch) noexcept { return peak[ch].exchange (0.0f); }

    juce::AudioProcessorValueTreeState apvts;

private:
    void updateDrive();

    std::atomic<float> *pDrive, *pDesk, *pTrim, *pMix, *pQuality, *pBypass;
    sq::ConsoleDrive drive;
    juce::AudioBuffer<float> right;      // second channel of a mono track
    int chunkCap = 512;
    juce::int64 silent = 0;              // samples of silence at the input so far
    std::atomic<float> peak[2] { { 0.0f }, { 0.0f } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AMConsoleProcessor)
};
