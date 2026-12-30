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

    for (auto& p : parts) p = Part();     // made again for the new rate and block size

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
    for (auto& p : parts)
        if (p.used)
            for (auto& c : p.conv) c->reset();
}

bool LinearPhaseEngine::submit (const LPSnapshot& snapshot) noexcept
{
    const juce::SpinLock::ScopedTryLockType tl (lock);
    if (! tl.isLocked())
        return false;
    pending = snapshot;
    dirty.store (true);
    if (asleep.exchange (false)) notify();
    return true;
}

void LinearPhaseEngine::run()
{
    int quiet = 0;      // rounds without work; after a second the thread sleeps until there is some
    while (! threadShouldExit())
    {
        ++quiet;
        if (! ready.load (std::memory_order_acquire) && dirty.exchange (false))
        {
            LPSnapshot s;
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                s = pending;
            }
            buildKernels (s);
            quiet = 0;
        }
        if (quiet > 66)
        {
            asleep.store (true);
            if (! dirty.load()) wait (-1);
            asleep.store (false);
            quiet = 0;
            continue;
        }
        wait (15);
    }
}

void LinearPhaseEngine::buildKernels (const LPSnapshot& s)
{
    const int N = kernelLen;
    const int bins = N / 2 + 1;

    auto multiply = [&] (const LPBandSpec& b, std::vector<float>* route)
    {
        const SectionSet ss = FilterDesign::design (b.spec, fs);
        for (int k = 0; k < bins; ++k)
            mag[(size_t) k] = (float) std::abs (ss.response (2.0 * kPi * (double) k / (double) N));
        if (const double share = dynamicShare (b.change, b.range); share > 0.0)
        {
            auto spec = b.spec;
            spec.gainDB += b.range;
            const SectionSet far = FilterDesign::design (spec, fs);
            for (int k = 0; k < bins; ++k)
                mag[(size_t) k] += (float) share * ((float) std::abs (far.response (2.0 * kPi * (double) k / (double) N)) - mag[(size_t) k]);
        }

        auto mul = [&] (std::vector<float>& h) { for (int k = 0; k < bins; ++k) h[(size_t) k] *= mag[(size_t) k]; };

        switch (b.ch)
        {
            case ChannelRoute::Stereo: mul (route[0]); mul (route[1]); break;
            case ChannelRoute::Left:   mul (route[0]); break;
            case ChannelRoute::Right:  mul (route[1]); break;
            case ChannelRoute::Mid:    mul (route[2]); return true;
            case ChannelRoute::Side:   mul (route[3]); return true;
        }
        return false;
    };

    for (int si = 0; si < 2; ++si)
    {
        for (auto& h : H) std::fill (h.begin(), h.end(), 1.0f);
        bool cross = false;

        for (const auto& b : s.bands)
        {
            if (! b.engaged) continue;
            if (b.own) continue;
            if (si == 0 && b.pl == Placement::Sustain) continue;
            if (si == 1 && b.pl == Placement::Transient) continue;

            cross |= multiply (b, H);
        }

        for (int j = 0; j < 4; ++j)
            if (cross || j == 0 || j == 3)
                makeKernel (kernels[si][j], j, H, nullptr);

        kernelsCross[si] = cross;
    }

    // bands with a part of their own: all of the rest with them, minus the rest alone
    std::array<bool, kNumBands> done {};
    for (int first = 0; first < kNumBands; ++first)
    {
        const auto& lead = s.bands[(size_t) first];
        auto& part = parts[(size_t) first];
        const bool wanted = lead.engaged && lead.own && ! done[(size_t) first];
        if (! wanted && ! part.kernelsUsed) continue;

        if (! part.built)
        {
            const juce::dsp::ProcessSpec spec { fs, (juce::uint32) maxBlock, 1 };
            for (auto& c : part.conv)
            {
                c = std::make_unique<juce::dsp::Convolution> (juce::dsp::Convolution::NonUniform { 256 }, queue);
                c->prepare (spec);
            }
            part.built = true;
        }

        for (auto& h : H) std::fill (h.begin(), h.end(), 1.0f);
        bool cross = part.kernelsCross;
        for (const auto& b : s.bands)
            if (wanted && b.engaged && ! b.own && b.pl == Placement::All) cross |= multiply (b, H);
        for (int r = 0; r < 4; ++r) HP[r] = H[r];
        for (int b = first; wanted && b < kNumBands; ++b)
        {
            const auto& o = s.bands[(size_t) b];
            if (! o.engaged || ! o.own || o.pl != lead.pl || o.sens != lead.sens || o.dur != lead.dur) continue;
            done[(size_t) b] = true;
            cross |= multiply (o, HP);
        }
        for (int j = 0; j < 4; ++j)
            if (cross || j == 0 || j == 3)
                makeKernel (part.kernels[j], j, HP, H);     // a group that is gone fades to nothing and stops with the next change
        part.kernelsUsed = wanted;
        part.kernelsCross = cross;
        part.kernelsRun = true;
    }
    ready.store (true, std::memory_order_release);
}

void LinearPhaseEngine::makeKernel (juce::AudioBuffer<float>& target, int j, const std::vector<float>* with, const std::vector<float>* without)
{
    const int N = kernelLen;
    const auto value = [j] (const std::vector<float>* h, size_t k)
    {
        const float hm = h[2][k], hs = h[3][k];
        switch (j)
        {
            case 0:  return 0.5f * (hm + hs) * h[0][k]; // L -> L
            case 1:  return 0.5f * (hm - hs) * h[1][k]; // R -> L
            case 2:  return 0.5f * (hm - hs) * h[0][k]; // L -> R
            default: return 0.5f * (hm + hs) * h[1][k]; // R -> R
        }
    };
    std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
    for (int k = 0; k <= N / 2; ++k)
    {
        const float v = value (with, (size_t) k) - (without != nullptr ? value (without, (size_t) k) : 0.0f);
        fftBuf[(size_t) (2 * k)] = (k & 1) ? -v : v; // linear phase delay of N/2
    }

    fft->performRealOnlyInverseTransform (fftBuf.data());

    juce::AudioBuffer<float> ir (1, N);
    auto* w = ir.getWritePointer (0);
    for (int i = 0; i < N; ++i)
        w[i] = fftBuf[(size_t) i] * ifftScale * window[(size_t) i];
    target = std::move (ir);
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
    for (auto& p : parts)
    {
        const bool run = std::exchange (p.kernelsRun, false);
        if (run && ! p.used && p.built)
            for (auto& c : p.conv) c->reset();
        p.used = run;
        p.cross = p.kernelsCross;
        for (int j = 0; j < 4 && run; ++j)
            if (p.kernels[j].getNumSamples() > 0)
                p.conv[j]->loadImpulseResponse (std::move (p.kernels[j]), fs, juce::dsp::Convolution::Stereo::no,
                                                juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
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
                                 const juce::AudioBuffer<float>& masks, float* outL, float* outR, int n) noexcept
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

    for (int g = 0; g < kNumBands; ++g)
    {
        auto& p = parts[(size_t) g];
        if (! p.used) continue;
        const float* m = masks.getReadPointer (g);
        for (int i = 0; i < n; ++i)
        {
            a[i] = d[i] = (tL[i] + sL[i]) * m[i];
            b[i] = c[i] = (tR[i] + sR[i]) * m[i];
        }
        runConv (*p.conv[0], a, n);
        runConv (*p.conv[3], b, n);
        juce::FloatVectorOperations::add (outL, a, n);
        juce::FloatVectorOperations::add (outR, b, n);
        if (p.cross)
        {
            runConv (*p.conv[1], c, n); // R -> L
            runConv (*p.conv[2], d, n); // L -> R
            juce::FloatVectorOperations::add (outL, c, n);
            juce::FloatVectorOperations::add (outR, d, n);
        }
    }
}
} // namespace sq
