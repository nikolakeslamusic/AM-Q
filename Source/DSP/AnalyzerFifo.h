#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include <atomic>
#include <cstring>

namespace sq
{
/** Lock-free single-producer / single-consumer stereo sample FIFO for the spectrum analyzer. */
class AnalyzerFifo
{
public:
    AnalyzerFifo() : fifo (kSize) { for (auto& b : buffer) b.resize ((size_t) kSize, 0.0f); }

    void push (const float* left, const float* right, int n) noexcept
    {
        if (n > largestPush.load (std::memory_order_relaxed)) largestPush.store (n, std::memory_order_relaxed);
        int s1, z1, s2, z2;
        fifo.prepareToWrite (n, s1, z1, s2, z2);
        const float* data[2] { left, right };
        for (int c = 0; c < 2; ++c)
        {
            if (z1 > 0) std::memcpy (buffer[c].data() + s1, data[c], sizeof (float) * (size_t) z1);
            if (z2 > 0) std::memcpy (buffer[c].data() + s2, data[c] + z1, sizeof (float) * (size_t) z2);
        }
        fifo.finishedWrite (z1 + z2);
    }

    int pull (float* left, float* right, int maxN) noexcept
    {
        int s1, z1, s2, z2;
        fifo.prepareToRead (juce::jmin (maxN, fifo.getNumReady()), s1, z1, s2, z2);
        float* dest[2] { left, right };
        for (int c = 0; c < 2; ++c)
        {
            if (z1 > 0) std::memcpy (dest[c], buffer[c].data() + s1, sizeof (float) * (size_t) z1);
            if (z2 > 0) std::memcpy (dest[c] + z1, buffer[c].data() + s2, sizeof (float) * (size_t) z2);
        }
        fifo.finishedRead (z1 + z2);
        return z1 + z2;
    }

    int getNumReady() const noexcept { return fifo.getNumReady(); }
    int getLargestPush() const noexcept { return largestPush.load (std::memory_order_relaxed); }

    static constexpr int kSize = 1 << 15;

private:
    juce::AbstractFifo fifo;
    std::vector<float> buffer[2];
    std::atomic<int> largestPush { 0 };
};
} // namespace sq
