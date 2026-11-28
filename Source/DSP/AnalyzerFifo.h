#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include <cstring>

namespace sq
{
/** Lock-free single-producer / single-consumer sample FIFO for the spectrum analyzer. */
class AnalyzerFifo
{
public:
    AnalyzerFifo() : fifo (kSize) { buffer.resize ((size_t) kSize, 0.0f); }

    void push (const float* data, int n) noexcept
    {
        int s1, z1, s2, z2;
        fifo.prepareToWrite (n, s1, z1, s2, z2);
        if (z1 > 0) std::memcpy (buffer.data() + s1, data, sizeof (float) * (size_t) z1);
        if (z2 > 0) std::memcpy (buffer.data() + s2, data + z1, sizeof (float) * (size_t) z2);
        fifo.finishedWrite (z1 + z2);
    }

    int pull (float* dest, int maxN) noexcept
    {
        int s1, z1, s2, z2;
        fifo.prepareToRead (juce::jmin (maxN, fifo.getNumReady()), s1, z1, s2, z2);
        if (z1 > 0) std::memcpy (dest, buffer.data() + s1, sizeof (float) * (size_t) z1);
        if (z2 > 0) std::memcpy (dest + z1, buffer.data() + s2, sizeof (float) * (size_t) z2);
        fifo.finishedRead (z1 + z2);
        return z1 + z2;
    }

    static constexpr int kSize = 1 << 15;

private:
    juce::AbstractFifo fifo;
    std::vector<float> buffer;
};
} // namespace sq
