#include "PluginProcessor.h"
#include "PluginEditor.h"

// Ranges, defaults and texts are those of the console section in AM-Q.
static juce::AudioProcessorValueTreeState::ParameterLayout parameters()
{
    using namespace juce;
    const auto dB = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (std::abs (v) < 0.05f ? 0.0f : v, 1); });
    const auto percent = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "desk", 1 }, "Console", StringArray { "British E", "Class A 73", "Abbey 12345" }, 0));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "drive", 1 }, "Drive", NormalisableRange<float> (0.0f, 12.0f, 0.01f), 0.0f, dB));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "trim", 1 }, "Trim", NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, dB));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, percent));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "quality", 1 }, "Oversampling", StringArray { "4x", "8x", "16x", "Off" }, 3));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

AMConsoleProcessor::AMConsoleProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      apvts (*this, nullptr, "AMConsole", parameters())
{
    pDesk    = apvts.getRawParameterValue ("desk");
    pDrive   = apvts.getRawParameterValue ("drive");
    pTrim    = apvts.getRawParameterValue ("trim");
    pMix     = apvts.getRawParameterValue ("mix");
    pQuality = apvts.getRawParameterValue ("quality");
    pBypass  = apvts.getRawParameterValue ("bypass");
}

void AMConsoleProcessor::updateDrive()
{
    drive.setParameters ((sq::DriveModel) juce::jlimit (0, 2, juce::roundToInt (pDesk->load())), pBypass->load() < 0.5f,
                         pDrive->load(), pTrim->load(), pMix->load() / 100.0f, juce::roundToInt (pQuality->load()));
    if (drive.getLatencySamples() != getLatencySamples()) setLatencySamples (drive.getLatencySamples());
}

void AMConsoleProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    chunkCap = juce::jlimit (64, 8192, samplesPerBlock > 0 ? samplesPerBlock : 512);
    right.setSize (1, chunkCap);
    drive.prepare (sampleRate, chunkCap);
    updateDrive();
}

bool AMConsoleProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

void AMConsoleProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), channels = getMainBusNumInputChannels();
    if (n == 0 || channels == 0) return;
    updateDrive();

    float* L = buffer.getWritePointer (0);
    float* R = channels > 1 ? buffer.getWritePointer (1) : nullptr;
    float in = buffer.getMagnitude (0, 0, n);
    if (R != nullptr) in = juce::jmax (in, buffer.getMagnitude (1, 0, n));
    for (int off = 0; off < n; off += chunkCap)
    {
        const int len = juce::jmin (chunkCap, n - off);
        float* r = R != nullptr ? R + off : right.getWritePointer (0);
        if (R == nullptr) juce::FloatVectorOperations::copy (r, L + off, len);
        drive.process (L + off, r, len);
        for (int c = 0; c < 2; ++c)
            if (drive.getPeak (c) > peak[c].load (std::memory_order_relaxed)) peak[c].store (drive.getPeak (c), std::memory_order_relaxed);
    }

    // the same safety as in AM-Q: broken output, or output left after 2 s of silence, starts the stage afresh
    bool bad = false;
    float out = 0.0f;
    for (int c = 0; c < channels; ++c)
    {
        const float* d = buffer.getReadPointer (c);
        for (int i = 0; i < n && ! bad; ++i)
        {
            bad = ! std::isfinite (d[i]);
            out = juce::jmax (out, std::abs (d[i]));
        }
    }
    silent = in < 1.0e-7f ? silent + n : 0;
    if (bad || (silent > (juce::int64) (getSampleRate() * 2.0) && out > 1.0e-6f)) { drive.reset(); buffer.clear(); }
}

void AMConsoleProcessor::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void AMConsoleProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* AMConsoleProcessor::createEditor() { return new AMConsoleEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AMConsoleProcessor(); }
