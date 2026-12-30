#pragma once

#include <juce_dsp/juce_dsp.h>
#include "EQBand.h"

namespace sq
{
struct LPSnapshot
{
    std::array<LPBandSpec, kNumBands> bands {};
};

/**
    Linear-phase EQ engine.

    For each structural stream (transient / sustain) the magnitude responses of all
    bands targeting it are multiplied together per channel route (L, R, M, S) and
    folded into a 2x2 stereo kernel matrix (LL, LR, RL, RR). Kernels are designed on a
    background thread (frequency sampling + window) and run by juce::dsp::Convolution,
    which cross-fades between kernel updates. Latency = kernelLength / 2.

    A band with its own transient / sustain part has a convolution of its own: it gets that part of the signal
    and adds what the band changes. Bands with the same part share one.
*/
class LinearPhaseEngine : private juce::Thread
{
public:
    LinearPhaseEngine();
    ~LinearPhaseEngine() override;

    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    int getLatencySamples() const noexcept { return kernelLen / 2; }

    /** Audio thread: hands a new band snapshot to the designer thread. Returns false if busy. */
    bool submit (const LPSnapshot& snapshot) noexcept;

    /** Audio thread: n must be <= maxBlockSize given to prepare(). */
    void process (const float* tL, const float* tR, const float* sL, const float* sR,
                  const juce::AudioBuffer<float>& masks, float* outL, float* outR, int n) noexcept;

private:
    void run() override;
    void buildKernels (const LPSnapshot& s);
    void loadKernels() noexcept;
    static void runConv (juce::dsp::Convolution& c, float* data, int n) noexcept;

    double fs = 48000.0;
    int kernelLen = 4096, fftOrder = 12, maxBlock = 512;

    juce::SpinLock lock;
    LPSnapshot pending;
    std::atomic<bool> dirty { false }, asleep { false };

    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> fftBuf, window;
    float ifftScale = 1.0f;
    std::vector<float> H[4];
    std::vector<float> mag;

    juce::dsp::ConvolutionMessageQueue queue;
    std::unique_ptr<juce::dsp::Convolution> conv[2][4]; // [stream][LL, LR, RL, RR]
    bool crossActive[2] { false, false };

    // Convolution must be loaded and run on one thread: the designer leaves finished kernels here, the audio thread loads them
    juce::AudioBuffer<float> kernels[2][4];
    bool kernelsCross[2] { false, false };
    std::atomic<bool> ready { false };
    juce::AudioBuffer<float> scratch;

    struct Part
    {
        std::unique_ptr<juce::dsp::Convolution> conv[4];
        juce::AudioBuffer<float> kernels[4];
        bool built = false, kernelsUsed = false, kernelsRun = false, used = false, kernelsCross = false, cross = false;
    };
    std::array<Part, kNumBands> parts;      // [first band of the group], made when needed by the designer thread
    std::vector<float> HP[4];
    void makeKernel (juce::AudioBuffer<float>& target, int j, const std::vector<float>* with, const std::vector<float>* without);
};
} // namespace sq
