#include "SpectrumAnalyzer.h"

namespace sq
{
SpectrumAnalyzer::SpectrumAnalyzer (AnalyzerFifo& source) : fifo (source)
{
    tempL.assign ((size_t) AnalyzerFifo::kSize, 0.0f);
    tempR = tempL;
    configure (12);
}

void SpectrumAnalyzer::configure (int newOrder)
{
    if (newOrder == order) return;
    order = newOrder;
    size = 1 << order;
    fft = std::make_unique<juce::dsp::FFT> (order);

    // Gaussian window, scaled so that a sine reads its peak level
    window.resize ((size_t) size);
    double sum = 0.0;
    for (int i = 0; i < size; ++i)
    {
        const double u = ((double) i - 0.5 * (double) (size - 1)) / (0.127 * (double) size);
        window[(size_t) i] = (float) std::exp (-0.5 * u * u);
        sum += window[(size_t) i];
    }
    for (auto& w : window) w *= (float) (2.0 / sum);

    const auto bins = (size_t) (size / 2 + 1);
    ring.assign ((size_t) size, {});
    frame.assign ((size_t) size, {});
    spectrum.assign ((size_t) size, {});
    now.assign (bins, -150.0f);
    mags = peaks = octaves = now;
    octavesFs = 0.0;
    writePos = 0;
    gotData = false;
}

void SpectrumAnalyzer::analyse()
{
    for (int i = 0; i < size; ++i)
        frame[(size_t) i] = ring[(size_t) ((writePos + i) & (size - 1))] * window[(size_t) i];
    fft->perform (frame.data(), spectrum.data(), false);

    // both channels come out of one transform; the louder one counts
    for (int k = 0; k <= size / 2; ++k)
    {
        const Complex a = spectrum[(size_t) k], b = std::conj (spectrum[(size_t) ((size - k) & (size - 1))]);
        const float power = 0.25f * juce::jmax (std::norm (a + b), std::norm (a - b));
        now[(size_t) k] = 10.0f * std::log10 (power + 1.0e-20f);
    }
}

bool SpectrumAnalyzer::update (double sampleRate, const Settings& s)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    configure (10 + juce::jlimit (0, 3, s.resolution));

    if (! s.peakHold)
        std::fill (peaks.begin(), peaks.end(), s.floor);

    const double time = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const double dt = juce::jlimit (0.0, 0.1, time - lastTime);
    lastTime = time;

    // Take as much audio as time went by, so the picture flows evenly however large the host's blocks are.
    // At most one block may wait; a longer queue is worked off gradually, a very long one at once.
    const int ready = fifo.getNumReady(), step = juce::roundToInt (dt * fs), extra = ready - step - fifo.getLargestPush();
    const int wanted = step + (extra > (int) (0.1 * fs) ? extra : juce::jmax (0, extra / 8));
    const int got = fifo.pull (tempL.data(), tempR.data(), wanted);
    if (s.freeze)
        return false;

    if (got > 0)
    {
        for (int i = 0; i < got; ++i)
        {
            ring[(size_t) writePos] = { tempL[(size_t) i], tempR[(size_t) i] };
            writePos = (writePos + 1) & (size - 1);
        }
        analyse();
        gotData = true;
        lastAudio = time;
    }
    else if (time - lastAudio > 0.2)     // the host stopped sending audio
    {
        std::fill (ring.begin(), ring.end(), Complex());
        std::fill (now.begin(), now.end(), -200.0f);
    }

    if (octavesFs != fs)
    {
        octavesFs = fs;
        for (size_t k = 0; k < octaves.size(); ++k)
            octaves[k] = (float) std::log2 ((double) juce::jmax ((size_t) 1, k) * fs / (double) size / 1000.0);
    }

    // rises within 20 ms, falls exponentially (in dB); each speed step halves the time
    const float rise = 1.0f - (float) std::exp (-dt / 0.02);
    const float fall = 1.0f - (float) std::exp (-dt * (double) (1 << juce::jlimit (0, 4, s.speed)) / 3.64);
    float moved = 0.0f;
    for (size_t k = 0; k < mags.size(); ++k)
    {
        const float target = juce::jmax (s.floor, now[k] + s.tilt * octaves[k]), change = (target - mags[k]) * (target > mags[k] ? rise : fall);
        mags[k] += change;
        moved = juce::jmax (moved, std::abs (change));
        if (s.peakHold) peaks[k] = juce::jmax (peaks[k], mags[k]);
    }
    return moved > 0.01f;
}

float SpectrumAnalyzer::getLevel (double f1, double f2, bool peak) const noexcept
{
    const auto& v = peak ? peaks : mags;
    const int last = size / 2;
    const double b1 = f1 * (double) size / fs, b2 = juce::jmin ((double) last, f2 * (double) size / fs);
    if (b1 >= (double) last)
        return -150.0f;

    // smooth curve through the bins, straight on below the first one
    const auto curve = [&] (double b)
    {
        if (b < 1.0) return v[1] + (v[2] - v[1]) * (float) std::log2 (juce::jmax (b, 0.1));
        const int i = juce::jmin (last - 2, (int) b);
        const float t = (float) (b - (double) i);
        const float p0 = v[(size_t) i - 1], p1 = v[(size_t) i], p2 = v[(size_t) i + 1], p3 = v[(size_t) i + 2];
        return p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
    };

    float level = juce::jmax (curve (b1), curve (b2));
    for (int k = juce::jmax (1, (int) std::ceil (b1)); (double) k <= b2; ++k)
        level = juce::jmax (level, v[(size_t) k]);
    return level;
}
} // namespace sq
