#include "Oversampler.h"

namespace sq
{
namespace
{
    using Design = juce::dsp::FilterDesign<double>;

    /** Symmetric FIR over the newest samples: history holds taps - 1 old samples followed by n new ones. */
    void convolve (const std::vector<double>& half, const Stereo* history, Stereo* out, int stride, Stereo gain, int n) noexcept
    {
        const int pairs = (int) half.size(), last = 2 * pairs - 1;
        int i = 0;
        for (; i + 4 <= n; i += 4)
        {
            const Stereo* a = history + i;
            const Stereo* b = history + i + last;
            Stereo s0 = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0;
            for (int k = 0; k < pairs; ++k)
            {
                const Stereo h = half[(size_t) k];
                s0 += (a[k] + b[-k]) * h;
                s1 += (a[k + 1] + b[1 - k]) * h;
                s2 += (a[k + 2] + b[2 - k]) * h;
                s3 += (a[k + 3] + b[3 - k]) * h;
            }
            out[i * stride] = s0 * gain;
            out[(i + 1) * stride] = s1 * gain;
            out[(i + 2) * stride] = s2 * gain;
            out[(i + 3) * stride] = s3 * gain;
        }
        for (; i < n; ++i)
        {
            Stereo s = 0.0;
            for (int k = 0; k < pairs; ++k) s += (history[i + k] + history[i + last - k]) * Stereo (half[(size_t) k]);
            out[i * stride] = s * gain;
        }
    }

    /** Both all-pass paths at once, states held in registers. Each path of the design used here has K sections. */
    constexpr int K = 3;

    void allPasses (const double* c1, const double* c2, Stereo* state1, Stereo* state2,
                      const Stereo* in1, const Stereo* in2, int inStride, Stereo* out, int n) noexcept
    {
        Stereo a1[K], a2[K], z1[K], z2[K];
        for (int k = 0; k < K; ++k) { a1[k] = c1[k]; a2[k] = c2[k]; z1[k] = state1[k]; z2[k] = state2[k]; }
        for (int i = 0; i < n; ++i)
        {
            Stereo x1 = in1[i * inStride], x2 = in2[i * inStride];
            for (int k = 0; k < K; ++k)
            {
                const Stereo y1 = x1 * a1[k] + z1[k], y2 = x2 * a2[k] + z2[k];
                z1[k] = x1 - y1 * a1[k];
                z2[k] = x2 - y2 * a2[k];
                x1 = y1;
                x2 = y2;
            }
            out[2 * i] = x1;
            out[2 * i + 1] = x2;
        }
        for (int k = 0; k < K; ++k) { state1[k] = z1[k]; state2[k] = z2[k]; }
    }

    void clear (std::vector<Stereo>& v) { std::fill (v.begin(), v.end(), Stereo (0.0)); }
}

void Oversampler::addLinearPhaseStage (float width, float stopbandDB)
{
    const auto design = Design::designFIRLowpassHalfBandEquirippleMethod (width, stopbandDB);
    const size_t taps = design->getFilterOrder() + 1;
    const double* c = design->getRawCoefficients();
    Stage s;
    s.linear = true;
    for (size_t k = 0; k < taps / 2; k += 2) s.fir.push_back (c[k]);
    s.centre = c[taps / 2];
    latency += (double) (taps - 1) / (double) ((size_t) 2 << stages.size());
    stages.push_back (std::move (s));
}

void Oversampler::addMinimumPhaseStage (float width, float stopbandDB)
{
    auto design = Design::designIIRLowpassHalfBandPolyphaseAllpassMethod (width, stopbandDB);
    Stage s;
    double delay = 0.5;     // group delay at 0 Hz, up and down together, in samples of this stage's input rate
    for (auto* f : design.directPath)                     s.direct.push_back (f->coefficients[0]);
    for (int i = 1; i < design.delayedPath.size(); ++i)   s.delayed.push_back (design.delayedPath.getObjectPointer (i)->coefficients[0]);
    jassert (s.direct.size() == K && s.delayed.size() == K);
    s.direct.resize (K); s.delayed.resize (K);
    for (auto* path : { &s.direct, &s.delayed })
        for (double a : *path) delay += (1.0 - a) / (1.0 + a);
    latency += delay / (double) ((size_t) 1 << stages.size());
    stages.push_back (std::move (s));
}

void Oversampler::prepare (int maxBlock)
{
    size_t n = (size_t) maxBlock;
    input.resize (n);
    for (auto& s : stages)
    {
        const size_t old = s.fir.empty() ? 0 : 2 * s.fir.size() - 1;
        s.upHistory.resize (old + n);
        s.downHistory.resize (old + n);
        s.downOdd.resize (s.fir.size() + n);
        s.upDirect.resize (s.direct.size());    s.downDirect.resize (s.direct.size());
        s.upDelayed.resize (s.delayed.size());  s.downDelayed.resize (s.delayed.size());
        n *= 2;
        s.buffer.resize (n);
    }
    reset();
}

void Oversampler::reset()
{
    for (auto& s : stages)
    {
        for (auto* v : { &s.upHistory, &s.downHistory, &s.downOdd, &s.upDirect, &s.upDelayed, &s.downDirect, &s.downDelayed, &s.buffer }) clear (*v);
        s.last = 0.0;
    }
}

void Oversampler::Stage::up (const Stereo* in, int n) noexcept
{
    Stereo* out = buffer.data();
    if (linear)
    {
        const int old = 2 * (int) fir.size() - 1, middle = (int) fir.size();
        Stereo* h = upHistory.data();
        std::copy (in, in + n, h + old);
        convolve (fir, h, out, 2, 2.0, n);
        const Stereo g = 2.0 * centre;
        for (int i = 0; i < n; ++i) out[2 * i + 1] = h[i + middle] * g;
        std::copy (h + n, h + n + old, h);
        return;
    }
    allPasses (direct.data(), delayed.data(), upDirect.data(), upDelayed.data(), in, in, 1, out, n);
}

void Oversampler::Stage::down (Stereo* out, int n) noexcept
{
    Stereo* in = buffer.data();
    if (linear)
    {
        const int old = 2 * (int) fir.size() - 1, wait = (int) fir.size();
        Stereo* h = downHistory.data();
        Stereo* o = downOdd.data();
        for (int i = 0; i < n; ++i) { h[old + i] = in[2 * i]; o[wait + i] = in[2 * i + 1]; }
        convolve (fir, h, out, 1, 1.0, n);
        const Stereo g = centre;
        for (int i = 0; i < n; ++i) out[i] += o[i] * g;
        std::copy (h + n, h + n + old, h);
        std::copy (o + n, o + n + wait, o);
        return;
    }
    allPasses (direct.data(), delayed.data(), downDirect.data(), downDelayed.data(), in, in + 1, 2, in, n);
    for (int i = 0; i < n; ++i)
    {
        out[i] = (last + in[2 * i]) * Stereo (0.5);
        last = in[2 * i + 1];
    }
}

Stereo* Oversampler::processUp (const double* L, const double* R, int n) noexcept
{
    for (int i = 0; i < n; ++i) { input[(size_t) i][0] = L[i]; input[(size_t) i][1] = R[i]; }
    Stereo* p = input.data();
    for (auto& s : stages) { s.up (p, n); p = s.buffer.data(); n *= 2; }
    return p;
}

void Oversampler::processDown (double* L, double* R, int n) noexcept
{
    for (size_t k = stages.size(); k-- > 0;)
        stages[k].down (k == 0 ? input.data() : stages[k - 1].buffer.data(), n << k);
    for (int i = 0; i < n; ++i) { L[i] = input[(size_t) i][0]; R[i] = input[(size_t) i][1]; }
}
} // namespace sq
