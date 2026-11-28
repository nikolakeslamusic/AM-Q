#include "SpectrumAnalyzer.h"

namespace sq
{
SpectrumAnalyzer::SpectrumAnalyzer (AnalyzerFifo& source) : fifo (source)
{
    temp.assign ((size_t) AnalyzerFifo::kSize, 0.0f);
    configure (13);
}

void SpectrumAnalyzer::configure (int newOrder)
{
    if (newOrder == order) return;
    order = newOrder;
    size = 1 << order;
    fft = std::make_unique<juce::dsp::FFT> (order);
    window = std::make_unique<juce::dsp::WindowingFunction<float>> ((size_t) size, juce::dsp::WindowingFunction<float>::blackmanHarris, false);

    ring.assign ((size_t) size, 0.0f);
    fftData.assign ((size_t) (2 * size), 0.0f);
    mags.assign ((size_t) (size / 2 + 1), -150.0f);
    peaks.assign ((size_t) (size / 2 + 1), -150.0f);
    writePos = 0;
    gotData = false;
}

void SpectrumAnalyzer::update (double sampleRate, const Settings& s)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    configure (11 + juce::jlimit (0, 3, s.resolution));

    const int bins = size / 2 + 1;
    if (! s.peakHold)
        std::fill (peaks.begin(), peaks.end(), -150.0f);

    const int got = fifo.pull (temp.data(), (int) temp.size());
    if (s.freeze)
        return;

    static const float fall[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };     // dB per frame
    static const float attack[] = { 0.25f, 0.4f, 0.6f, 0.8f, 1.0f };   // rise smoothing
    const float fallDB = fall[juce::jlimit (0, 4, s.speed)];
    const float att = attack[juce::jlimit (0, 4, s.speed)];

    if (got <= 0)
    {
        for (auto& m : mags) m = juce::jmax (-150.0f, m - fallDB);
        return;
    }

    for (int i = 0; i < got; ++i)
    {
        ring[(size_t) writePos] = temp[(size_t) i];
        writePos = (writePos + 1) & (size - 1);
    }

    for (int i = 0; i < size; ++i)
        fftData[(size_t) i] = ring[(size_t) ((writePos + i) & (size - 1))];
    std::fill (fftData.begin() + size, fftData.end(), 0.0f);

    window->multiplyWithWindowingTable (fftData.data(), (size_t) size);
    fft->performFrequencyOnlyForwardTransform (fftData.data());

    const float norm = 2.0f / ((float) size * 0.35875f); // Blackman-Harris coherent gain
    for (int k = 1; k < bins; ++k)
    {
        const double f = (double) k * fs / (double) size;
        const float db = juce::Decibels::gainToDecibels (fftData[(size_t) k] * norm, -150.0f)
                       + s.tilt * (float) std::log2 (f / 1000.0);
        auto& m = mags[(size_t) k];
        m = db > m ? m + (db - m) * att : juce::jmax (db, m - fallDB);
        if (s.peakHold)
            peaks[(size_t) k] = juce::jmax (peaks[(size_t) k], m);
    }
    mags[0] = mags[1];
    peaks[0] = peaks[1];
    gotData = true;
}

float SpectrumAnalyzer::getLevel (double f1, double f2, bool peak) const noexcept
{
    const auto& v = peak ? peaks : mags;
    const int bins = size / 2 + 1;
    const double b1 = f1 * (double) size / fs;
    const double b2 = f2 * (double) size / fs;

    if (b1 >= (double) (bins - 1))
        return -150.0f;

    if (b2 - b1 < 1.0)
    {
        // cubic-ish (Catmull-Rom) interpolation for a smooth low end
        const int i1 = juce::jlimit (1, bins - 3, (int) b1);
        const float t = (float) juce::jlimit (0.0, 1.0, b1 - (double) i1);
        const float p0 = v[(size_t) i1 - 1], p1 = v[(size_t) i1], p2 = v[(size_t) i1 + 1], p3 = v[(size_t) i1 + 2];
        return p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
    }

    // power average over the span -> smooth high end
    double sum = 0.0;
    int count = 0;
    const int i1 = juce::jlimit (0, bins - 1, (int) std::ceil (b1));
    const int i2 = juce::jlimit (0, bins - 1, (int) std::floor (b2));
    for (int i = i1; i <= i2; ++i, ++count)
        sum += std::pow (10.0, v[(size_t) i] / 10.0);
    return count > 0 ? (float) (10.0 * std::log10 (sum / count + 1.0e-30)) : -150.0f;
}
} // namespace sq
