#include "EQBand.h"
#include <algorithm>
#include <cmath>

namespace sq
{
FilterSpec toSpec (const BandParams& p) noexcept
{
    FilterSpec s;
    s.type = p.type;
    s.freq = p.freq;
    s.gainDB = p.gain;
    s.q = p.q;
    s.slopeIndex = p.slope;
    return s;
}

void EQBand::prepare (double sampleRate)
{
    fs = sampleRate;
    envA = std::exp (-1.0 / (0.003 * fs));
    envR = std::exp (-1.0 / (0.080 * fs));
    reset();
}

void EQBand::resetStates() noexcept
{
    for (auto& stream : st)
        for (auto& chan : stream)
            for (auto& s : chan)
                s.reset();
    detS[0].reset();
    detS[1].reset();
}

void EQBand::reset()
{
    resetStates();
    env = 0.0;
    curDyn = 0.0;
    dynOffset.store (0.0f);
    first = true;
    wasEngaged = false;
    designedType = -1;
    detType = -1;
}

LPBandSpec EQBand::getLPSpec() const noexcept
{
    LPBandSpec s;
    s.engaged = target.active && ! target.bypass;
    s.spec.type = target.type;
    s.spec.freq = sFreq;
    s.spec.gainDB = sGain + curDyn;
    s.spec.q = sQ;
    s.spec.slopeIndex = target.slope;
    s.ch = target.ch;
    s.pl = target.pl;
    return s;
}

void EQBand::filterMono (float* x, int n, std::array<BiquadState, kMaxSections>& s) noexcept
{
    const int ns = sections.num;
    for (int i = 0; i < n; ++i)
    {
        double v = x[i];
        for (int k = 0; k < ns; ++k)
            v = s[(size_t) k].process (v, sections.s[(size_t) k]);
        x[i] = (float) v;
    }
}

void EQBand::filterStream (float* L, float* R, int n, int si) noexcept
{
    auto& stream = st[(size_t) si];
    const int ns = sections.num;

    switch (target.ch)
    {
        case ChannelRoute::Stereo:
            filterMono (L, n, stream[0]);
            filterMono (R, n, stream[1]);
            break;

        case ChannelRoute::Left:
            filterMono (L, n, stream[0]);
            break;

        case ChannelRoute::Right:
            filterMono (R, n, stream[1]);
            break;

        case ChannelRoute::Mid:
            for (int i = 0; i < n; ++i)
            {
                double m = 0.5 * ((double) L[i] + (double) R[i]);
                const double s = 0.5 * ((double) L[i] - (double) R[i]);
                for (int k = 0; k < ns; ++k)
                    m = stream[0][(size_t) k].process (m, sections.s[(size_t) k]);
                L[i] = (float) (m + s);
                R[i] = (float) (m - s);
            }
            break;

        case ChannelRoute::Side:
            for (int i = 0; i < n; ++i)
            {
                const double m = 0.5 * ((double) L[i] + (double) R[i]);
                double s = 0.5 * ((double) L[i] - (double) R[i]);
                for (int k = 0; k < ns; ++k)
                    s = stream[0][(size_t) k].process (s, sections.s[(size_t) k]);
                L[i] = (float) (m + s);
                R[i] = (float) (m - s);
            }
            break;
    }
}

void EQBand::process (float* tL, float* tR, float* sL, float* sR, int n, bool doFilter,
                      const float* scL, const float* scR) noexcept
{
    const BandParams& p = target;

    if (! (p.active && ! p.bypass))
    {
        if (wasEngaged)
        {
            resetStates();
            wasEngaged = false;
            env = 0.0;
        }
        curDyn = 0.0;
        dynOffset.store (0.0f, std::memory_order_relaxed);
        return;
    }

    if (! wasEngaged || first)
    {
        sFreq = p.freq; sGain = p.gain; sQ = p.q;
        resetStates();
        env = 0.0;
        wasEngaged = true;
        first = false;
        lastCh = p.ch;
        lastPl = p.pl;
        designedType = -1;
    }

    if (p.ch != lastCh || p.pl != lastPl)
    {
        resetStates();
        lastCh = p.ch;
        lastPl = p.pl;
    }

    // ---- parameter smoothing (per chunk) ----
    const double k = 1.0 - std::exp (-(double) n / (fs * 0.012));
    sFreq = std::exp (std::log (sFreq) + (std::log ((double) std::max (p.freq, 1.0f)) - std::log (sFreq)) * k);
    sGain += ((double) p.gain - sGain) * k;
    sQ = std::exp (std::log (sQ) + (std::log ((double) std::max (p.q, 0.001f)) - std::log (sQ)) * k);

    if (std::abs (sGain - p.gain) < 1.0e-4) sGain = p.gain;

    // ---- dynamic EQ ----
    double dyn = 0.0;
    if (p.dyn && typeHasGain (p.type))
    {
        if (detType != (int) p.type || std::abs (detF - sFreq) > sFreq * 1.0e-4 || std::abs (detQ - sQ) > sQ * 1.0e-4)
        {
            detC = FilterDesign::detectorCoeffs (p.type, sFreq, sQ, fs);
            detF = sFreq; detQ = sQ; detType = (int) p.type;
        }

        const bool external = p.sc && scL != nullptr && scR != nullptr;
        for (int i = 0; i < n; ++i)
        {
            float l, r;
            if (external)      { l = scL[i]; r = scR[i]; }
            else switch (p.pl)
            {
                case Placement::Transient: l = tL[i]; r = tR[i]; break;
                case Placement::Sustain:   l = sL[i]; r = sR[i]; break;
                default:                   l = tL[i] + sL[i]; r = tR[i] + sR[i]; break;
            }

            double x = 0.0;
            switch (p.ch)
            {
                case ChannelRoute::Stereo:
                    x = std::max (std::abs (detS[0].process (l, detC)), std::abs (detS[1].process (r, detC)));
                    break;
                case ChannelRoute::Left:  x = std::abs (detS[0].process (l, detC)); break;
                case ChannelRoute::Right: x = std::abs (detS[1].process (r, detC)); break;
                case ChannelRoute::Mid:   x = std::abs (detS[0].process (0.5 * (l + r), detC)); break;
                case ChannelRoute::Side:  x = std::abs (detS[0].process (0.5 * (l - r), detC)); break;
            }

            env = x > env ? envA * env + (1.0 - envA) * x
                          : envR * env + (1.0 - envR) * x;
        }

        if (! std::isfinite (env)) { env = 0.0; detS[0].reset(); detS[1].reset(); }

        const double levelDB = 20.0 * std::log10 (env + 1.0e-9);
        const double over = levelDB - (double) p.thr;
        const double t = std::clamp (over / 12.0, 0.0, 1.0);
        dyn = (double) p.range * t;
    }
    else
    {
        env = 0.0;
    }

    curDyn = dyn;
    dynOffset.store ((float) dyn, std::memory_order_relaxed);

    // ---- coefficient update ----
    const double eg = sGain + dyn;
    const int tp = (int) p.type;
    const bool structural = tp != designedType || p.slope != designedSlope;

    if (structural || std::abs (sFreq - dF) > dF * 1.0e-6 || std::abs (eg - dG) > 1.0e-3 || std::abs (sQ - dQ) > dQ * 1.0e-6)
    {
        FilterSpec spec;
        spec.type = p.type;
        spec.freq = sFreq;
        spec.gainDB = eg;
        spec.q = sQ;
        spec.slopeIndex = p.slope;

        sections = FilterDesign::design (spec, fs);

        if (structural && designedType >= 0)
            resetStates();

        designedType = tp;
        designedSlope = p.slope;
        dF = sFreq; dG = eg; dQ = sQ;
    }

    if (! doFilter)
        return;

    if (p.pl != Placement::Sustain)
        filterStream (tL, tR, n, 0);
    if (p.pl != Placement::Transient)
        filterStream (sL, sR, n, 1);

    // safety against blow-ups
    if (! std::isfinite (st[0][0][0].z1) || ! std::isfinite (st[1][0][0].z1)
        || ! std::isfinite (st[0][1][0].z1) || ! std::isfinite (st[1][1][0].z1))
        resetStates();
}
} // namespace sq
