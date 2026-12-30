#pragma once

#include <juce_dsp/juce_dsp.h>
#include "../DSP/AnalyzerFifo.h"

namespace sq
{
/** One number for a list of values: tells whether anything changed since the last look. */
struct Fingerprint
{
    juce::uint64 value = 1469598103934665603ull;
    Fingerprint& add (float v) noexcept
    {
        juce::uint32 bits;
        std::memcpy (&bits, &v, sizeof (bits));
        value = (value ^ bits) * 1099511628211ull;
        return *this;
    }
};

/** GUI-side FFT analyzer. Window, rise, fall and the way bins become a curve follow measurements. */
class SpectrumAnalyzer
{
public:
    explicit SpectrumAnalyzer (AnalyzerFifo& source);

    struct Settings
    {
        int resolution = 2;   // 0..3  -> FFT 1024 .. 8192
        int speed = 2;        // 0..4  -> release rate
        float tilt = 4.5f;    // dB/oct around 1 kHz
        float floor = -106.0f;   // where the curve rests in silence (just below the display)
        bool peakHold = false;
        bool freeze = false;
    };

    /** Call once per picture. Returns true when the visible spectrum moved. */
    bool update (double sampleRate, const Settings&);

    /** Highest level in dB between two frequencies (tilt included). */
    float getLevel (double f1, double f2, bool peak) const noexcept;
    bool hasData() const noexcept { return gotData; }

private:
    void configure (int order);
    void analyse();

    AnalyzerFifo& fifo;
    int order = 0, size = 0;
    std::unique_ptr<juce::dsp::FFT> fft;

    using Complex = juce::dsp::Complex<float>;
    std::vector<Complex> ring, frame, spectrum;   // left = real part, right = imaginary part
    std::vector<float> window, tempL, tempR, now, mags, peaks, octaves;   // octaves: distance of each bin from 1 kHz
    int writePos = 0;
    double fs = 48000.0, lastTime = 0.0, lastAudio = 0.0, octavesFs = 0.0;
    bool gotData = false;
};
} // namespace sq
