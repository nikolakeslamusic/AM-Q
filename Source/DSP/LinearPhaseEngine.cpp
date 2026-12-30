#include "LinearPhaseEngine.h"

namespace sq
{
LinearPhaseEngine::LinearPhaseEngine()
    : juce::Thread ("StructQ Linear Phase Designer")
{
    for (int s = 0; s < 2; ++s)
    {
        for (int k = 0; k < 4; ++k)
            conv[s][k] = std::make_unique<juce::dsp::Convolution> (juce::dsp::Convolution::NonUniform { 256 }, queue);
    }
}

LinearPhaseEngine::~LinearPhaseEngine()
{
    stopThread (3000);
}

void LinearPhaseEngine::prepare (double sampleRate, int maxBlockSize)
{
    stopThread (3000);

    fs = sampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);

    if (fs <= 50000.0)       { kernelLen = 4096;  fftOrder = 12; }
    else if (fs <= 100000.0) { kernelLen = 8192;  fftOrder = 13; }
    else                     { kernelLen = 16384; fftOrder = 14; }

    fft = std::make_unique<juce::dsp::FFT> (fftOrder);
    fftBuf.assign ((size_t) (2 * kernelLen), 0.0f);
    window.resize ((size_t) kernelLen);
    for (int i = 0; i < kernelLen; ++i)
        window[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * kPi * (double) i / (double) kernelLen);

    const int bins = kernelLen / 2 + 1;
    for (auto& h : H) h.assign ((size_t) bins, 1.0f);
    mag.assign ((size_t) bins, 1.0f);

    // calibrate the inverse FFT scaling with a flat, delayed spectrum
    std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
    for (int k = 0; k < bins; ++k)
        fftBuf[(size_t) (2 * k)] = (k & 1) ? -1.0f : 1.0f;
    fft->performRealOnlyInverseTransform (fftBuf.data());
    const float peak = fftBuf[(size_t) (kernelLen / 2)];
    ifftScale = std::abs (peak) > 1.0e-12f ? 1.0f / peak : 1.0f;

    juce::dsp::ProcessSpec spec { fs, (juce::uint32) maxBlock, 1 };
    for (auto& s : conv)
        for (auto& c : s)
            c->prepare (spec);

    scratch.setSize (4, maxBlock, false, true, false);

    buildKernels (LPSnapshot {});
    loadKernels();
    startThread();
}

void LinearPhaseEngine::reset()
{
    for (auto& s : conv)
        for (auto& c : s)
            c->reset();
}

bool LinearPhaseEngine::submit (const LPSnapshot& snapshot) noexcept
{
    const juce::SpinLock::ScopedTryLockType tl (lock);
    if (! tl.isLocked())
        return false;
    pending = snapshot;
    dirty.store (true);
    return true;
}

void LinearPhaseEngine::run()
{
    while (! threadShouldExit())
    {
        if (! ready.load (std::memory_order_acquire) && dirty.exchange (false))
        {
            LPSnapshot s;
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                s = pending;
            }
            buildKernels (s);
        }
        wait (15);
    }
}

void LinearPhaseEngine::buildKernels (const LPSnapshot& s)
{
    const int N = kernelLen;
    const int bins = N / 2 + 1;

    for (int si = 0; si < 2; ++si)
    {
        for (auto& h : H) std::fill (h.begin(), h.end(), 1.0f);
        bool cross = false;

        for (const auto& b : s.bands)
        {
            if (! b.engaged) continue;
            if (si == 0 && b.pl == Placement::Sustain) continue;
            if (si == 1 && b.pl == Placement::Transient) continue;

            const SectionSet ss = FilterDesign::design (b.spec, fs);
            for (int k = 0; k < bins; ++k)
                mag[(size_t) k] = (float) std::abs (ss.response (2.0 * kPi * (double) k / (double) N));

            auto mul = [&] (std::vector<float>& h) { for (int k = 0; k < bins; ++k) h[(size_t) k] *= mag[(size_t) k]; };

            switch (b.ch)
            {
                case ChannelRoute::Stereo: mul (H[0]); mul (H[1]); break;
                case ChannelRoute::Left:   mul (H[0]); break;
                case ChannelRoute::Right:  mul (H[1]); break;
                case ChannelRoute::Mid:    mul (H[2]); cross = true; break;
                case ChannelRoute::Side:   mul (H[3]); cross = true; break;
            }
        }

        for (int j = 0; j < 4; ++j)
        {
            if (! cross && (j == 1 || j == 2))
                continue;

            std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
            for (int k = 0; k < bins; ++k)
            {
                const float hm = H[2][(size_t) k], hs = H[3][(size_t) k];
                float v = 0.0f;
                switch (j)
                {
                    case 0: v = 0.5f * (hm + hs) * H[0][(size_t) k]; break; // L -> L
                    case 1: v = 0.5f * (hm - hs) * H[1][(size_t) k]; break; // R -> L
                    case 2: v = 0.5f * (hm - hs) * H[0][(size_t) k]; break; // L -> R
                    default: v = 0.5f * (hm + hs) * H[1][(size_t) k]; break; // R -> R
                }
                fftBuf[(size_t) (2 * k)] = (k & 1) ? -v : v; // linear phase delay of N/2
            }

            fft->performRealOnlyInverseTransform (fftBuf.data());

            juce::AudioBuffer<float> ir (1, N);
            auto* w = ir.getWritePointer (0);
            for (int i = 0; i < N; ++i)
                w[i] = fftBuf[(size_t) i] * ifftScale * window[(size_t) i];

            kernels[si][j] = std::move (ir);
        }

        kernelsCross[si] = cross;
    }
    ready.store (true, std::memory_order_release);
}

void LinearPhaseEngine::loadKernels() noexcept
{
    if (! ready.load (std::memory_order_acquire))
        return;

    for (int si = 0; si < 2; ++si)
    {
        for (int j = 0; j < 4; ++j)
            if (kernels[si][j].getNumSamples() > 0)
                conv[si][j]->loadImpulseResponse (std::move (kernels[si][j]), fs,
                                                  juce::dsp::Convolution::Stereo::no,
                                                  juce::dsp::Convolution::Trim::no,
                                                  juce::dsp::Convolution::Normalise::no);
        crossActive[si] = kernelsCross[si];
    }
    ready.store (false, std::memory_order_release);
}

void LinearPhaseEngine::runConv (juce::dsp::Convolution& c, float* data, int n) noexcept
{
    float* chans[1] = { data };
    juce::dsp::AudioBlock<float> block (chans, 1, (size_t) n);
    juce::dsp::ProcessContextReplacing<float> ctx (block);
    c.process (ctx);
}

void LinearPhaseEngine::process (const float* tL, const float* tR, const float* sL, const float* sR,
                                 float* outL, float* outR, int n) noexcept
{
    n = juce::jmin (n, maxBlock);
    loadKernels();
    juce::FloatVectorOperations::clear (outL, n);
    juce::FloatVectorOperations::clear (outR, n);

    float* a = scratch.getWritePointer (0);
    float* b = scratch.getWritePointer (1);
    float* c = scratch.getWritePointer (2);
    float* d = scratch.getWritePointer (3);

    for (int si = 0; si < 2; ++si)
    {
        const float* inL = si == 0 ? tL : sL;
        const float* inR = si == 0 ? tR : sR;

        juce::FloatVectorOperations::copy (a, inL, n);
        juce::FloatVectorOperations::copy (b, inR, n);
        runConv (*conv[si][0], a, n);
        runConv (*conv[si][3], b, n);
        juce::FloatVectorOperations::add (outL, a, n);
        juce::FloatVectorOperations::add (outR, b, n);

        if (crossActive[si])
        {
            juce::FloatVectorOperations::copy (c, inR, n);
            juce::FloatVectorOperations::copy (d, inL, n);
            runConv (*conv[si][1], c, n); // R -> L
            runConv (*conv[si][2], d, n); // L -> R
            juce::FloatVectorOperations::add (outL, c, n);
            juce::FloatVectorOperations::add (outR, d, n);
        }
    }
}
} // namespace sq
