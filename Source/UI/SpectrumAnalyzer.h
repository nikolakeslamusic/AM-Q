#pragma once

#include <juce_dsp/juce_dsp.h>
#include "../DSP/AnalyzerFifo.h"

namespace sq
{
/** GUI-side FFT analyzer: pulls samples from an AnalyzerFifo and keeps a smoothed dB spectrum. */
class SpectrumAnalyzer
{
public:
    explicit SpectrumAnalyzer (AnalyzerFifo& source);

    struct Settings
    {
        int resolution = 2;   // 0..3  -> FFT 2048 .. 16384
        int speed = 2;        // 0..4  -> release rate
        float tilt = 4.5f;    // dB/oct around 1 kHz
        bool peakHold = false;
        bool freeze = false;
    };

    void update (double sampleRate, const Settings&);

    /** Level in dB for the frequency span [f1, f2] (power average over bins, or interpolated). */
    float getLevel (double f1, double f2, bool peak) const noexcept;
    bool hasData() const noexcept { return gotData; }

private:
    void configure (int order);

    AnalyzerFifo& fifo;
    int order = 0, size = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::unique_ptr<juce::dsp::WindowingFunction<float>> window;

    std::vector<float> ring, fftData, mags, peaks, temp;
    int writePos = 0;
    double fs = 48000.0;
    bool gotData = false;
};
} // namespace sq
