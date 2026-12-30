#include "EQBand.h"
#include "FastMath.h"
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
    dynamics.prepare (fs);
    reset();
}

void EQBand::resetStates() noexcept
{
    cur.st = cur.farSt = {};
    fadeLen = 0;
    detS[0].reset();
    detS[1].reset();
    dynamics.reset();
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
    detType = dynType = -1;
}

LPBandSpec EQBand::getLPSpec() const noexcept
{
    LPBandSpec s;
    s.engaged = target.active && ! target.bypass;
    s.spec.type = target.type;
    s.spec.freq = sFreq;
    const bool blend = target.dyn && ! target.classic && typeHasGain (target.type);
    s.spec.gainDB = blend ? sGain : sGain + curDyn;
    if (blend) { s.range = sRange; s.change = curDyn; }
    s.spec.q = sQ;
    s.spec.slopeIndex = target.slope;
    s.ch = target.ch;
    s.pl = target.pl;
    s.own = target.ownSplit();
    s.sens = target.sens;
    s.dur = target.dur;
    return s;
}

void EQBand::filterStream (Voice& voice, const double* share, float* L, float* R, int n, int si) const noexcept
{
    auto& states = voice.st[(size_t) si];
    const auto run = [&] (Stereo* x)
    {
        Stereo y[64];
        if (voice.blend)
        {
            std::copy (x, x + n, y);
            for (int k = 0; k < voice.farNum; ++k)
                voice.farSt[(size_t) si][(size_t) k].process (y, n, voice.farSvf[(size_t) k]);
        }
        for (int k = 0; k < voice.num; ++k)
            states[(size_t) k].process (x, n, voice.svf[(size_t) k]);
        if (voice.blend)
        {
            for (int i = 0; i < n; ++i)
                x[i] = x[i] + Stereo (share != nullptr ? share[i] : voice.share) * (y[i] - x[i]);
        }
    };
    Stereo x[64];

    if (target.ch == ChannelRoute::Mid || target.ch == ChannelRoute::Side)
    {
        const bool mid = target.ch == ChannelRoute::Mid;
        double other[64];
        for (int i = 0; i < n; ++i)
        {
            const double m = 0.5 * ((double) L[i] + (double) R[i]), s = 0.5 * ((double) L[i] - (double) R[i]);
            x[i] = mid ? m : s;
            other[i] = mid ? s : m;
        }
        run (x);
        for (int i = 0; i < n; ++i)
        {
            const double y = x[i][0];
            L[i] = (float) (y + other[i]);
            R[i] = (float) (mid ? y - other[i] : other[i] - y);
        }
        return;
    }

    for (int i = 0; i < n; ++i) { x[i][0] = L[i]; x[i][1] = R[i]; }
    run (x);
    if (target.ch != ChannelRoute::Right) for (int i = 0; i < n; ++i) L[i] = (float) x[i][0];
    if (target.ch != ChannelRoute::Left)  for (int i = 0; i < n; ++i) R[i] = (float) x[i][1];
}

void EQBand::render (float* L, float* R, int n, int si) noexcept
{
    if (fadeLen == 0)
    {
        filterStream (cur, liveShare ? share : nullptr, L, R, n, si);
        return;
    }

    float oldL[64], oldR[64];
    std::copy (L, L + n, oldL);
    std::copy (R, R + n, oldR);
    filterStream (prev, nullptr, oldL, oldR, n, si);
    filterStream (cur, liveShare ? share : nullptr, L, R, n, si);

    for (int i = 0; i < n; ++i)
    {
        const float t = std::min (1.0f, (float) (fadePos + i) / (float) fadeLen);
        const float g = t * t * (3.0f - 2.0f * t);
        L[i] = oldL[i] + g * (L[i] - oldL[i]);
        R[i] = oldR[i] + g * (R[i] - oldR[i]);
    }
}

void EQBand::process (float* tL, float* tR, float* sL, float* sR, int n, bool doFilter, bool split,
                      const float* scL, const float* scR, const float* mask,
                      const float* aheadL, const float* aheadR) noexcept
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
        sFreq = p.freq; sGain = p.gain; sQ = p.q; sRange = p.range;
        resetStates();
        env = 0.0;
        wasEngaged = true;
        first = false;
        lastCh = p.ch;
        lastPl = p.pl;
        lastOwn = p.ownSplit();
        lastClassic = p.classic;
        designedType = -1;
    }

    if (p.ch != lastCh || p.pl != lastPl || p.ownSplit() != lastOwn)
    {
        resetStates();
        lastOwn = p.ownSplit();
        lastCh = p.ch;
        lastPl = p.pl;
    }

    // ---- parameter smoothing (per chunk) ----
    // Small moves glide. A large jump or a new shape fades over from the previous filter:
    // sweeping a steep filter across the spectrum would ring far above the signal.
    const bool newShape = designedType >= 0 && ((int) p.type != designedType || p.slope != designedSlope);
    const bool moving = std::abs (p.freq - sFreq) > 1.0e-7 * sFreq || std::abs (p.q - sQ) > 1.0e-7 * sQ;
    const bool bigJump = (moving && (std::abs (std::log (p.freq / sFreq)) > 0.12 || std::abs (std::log (p.q / sQ)) > 0.25))
                      || std::abs (p.gain - sGain) > 6.0;
    const bool startFade = doFilter && fadeLen == 0 && designedType >= 0 && (newShape || bigJump);
    const bool holdOld = doFilter && fadeLen > 0 && (newShape || bigJump);      // next fade starts when this one is done

    if (moving || sGain != p.gain || sRange != p.range)
    {
        const double k = startFade ? 1.0 : holdOld ? 0.0 : 1.0 - std::exp (-(double) n / (fs * 0.012));
        sGain += ((double) p.gain - sGain) * k;
        sRange += ((double) p.range - sRange) * k;
        if (moving)
        {
            sFreq = std::exp (std::log (sFreq) + (std::log ((double) std::max (p.freq, 1.0f)) - std::log (sFreq)) * k);
            sQ = std::exp (std::log (sQ) + (std::log ((double) std::max (p.q, 0.001f)) - std::log (sQ)) * k);
        }
    }

    if (std::abs (sGain - p.gain) < 1.0e-4) sGain = p.gain;
    if (std::abs (sRange - p.range) < 1.0e-4) sRange = p.range;

    // ---- dynamic EQ ----
    double dyn = 0.0;
    if (p.dyn && typeHasGain (p.type))
    {
        if (detType != (int) p.type || std::abs (detF - sFreq) > sFreq * 1.0e-4 || std::abs (detQ - sQ) > sQ * 1.0e-4)
        {
            detC = FilterDesign::detectorCoeffs (p.type, sFreq, sQ, fs);
            detF = sFreq; detQ = sQ; detType = (int) p.type;
        }

        const bool external = p.sc && scL != nullptr && scR != nullptr, own = p.ownSplit() && mask != nullptr;
        if (p.classic != lastClassic) { lastClassic = p.classic; dynamics.reset(); env = 0.0; }
        if (! p.classic)
        {
            if (detF != dynF || detQ != dynQ || detType != dynType)
            {
                dynamics.setDetector (FilterDesign::dynamicsDetector (p.type, sFreq, sQ, fs), p.type);
                dynF = detF; dynQ = detQ; dynType = detType;
            }
            dynamics.setParameters (p, sFreq, sQ);
        }
        const double part = std::abs (sRange) < 1.0e-3 ? 0.0 : 1.0 / (fastGain (sRange) - 1.0);       // see dynamicShare
        double lastGain = 0.0, lastShare = 0.0;
        for (int i = 0; i < n; ++i)
        {
            float l, r;
            if (external)      { l = scL[i]; r = scR[i]; }
            else if (aheadL != nullptr) { l = aheadL[i]; r = aheadR[i]; }
            else if (own)      { l = (tL[i] + sL[i]) * mask[i]; r = (tR[i] + sR[i]) * mask[i]; }
            else switch (p.pl)
            {
                case Placement::Transient: l = tL[i]; r = tR[i]; break;
                case Placement::Sustain:   l = sL[i]; r = sR[i]; break;
                default:                   l = tL[i] + sL[i]; r = tR[i] + sR[i]; break;
            }

            if (! p.classic)
            {
                switch (p.ch)
                {
                    case ChannelRoute::Stereo: dynamics.push (l, r); break;
                    case ChannelRoute::Left:   dynamics.push (l, 0.0); break;
                    case ChannelRoute::Right:  dynamics.push (0.0, r); break;
                    case ChannelRoute::Mid:    dynamics.push (0.5 * (l + r), 0.0); break;
                    case ChannelRoute::Side:   dynamics.push (0.5 * (l - r), 0.0); break;
                }
                if (const double g = dynamics.getGain(); g != lastGain)
                {
                    lastGain = g;
                    lastShare = std::clamp ((fastGain (g) - 1.0) * part, -0.1, 1.1);
                }
                share[i] = lastShare;
                continue;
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

        const double levelDB = p.classic ? 20.0 * std::log10 (env + 1.0e-9) : dynamics.getLevelDB();
        level.store ((float) levelDB, std::memory_order_relaxed);
        const double over = levelDB - (double) p.thr;
        const double t = std::clamp (over / 12.0, 0.0, 1.0);
        dyn = p.classic ? (double) p.range * t : dynamics.getGain();
    }
    else
    {
        env = 0.0;
    }

    curDyn = dyn;
    dynOffset.store ((float) dyn, std::memory_order_relaxed);

    // ---- coefficient update ----
    const bool blend = p.dyn && ! p.classic && typeHasGain (p.type);
    const double eg = blend ? sGain : sGain + dyn;
    const int tp = (int) p.type;
    const bool structural = tp != designedType || p.slope != designedSlope || startFade;

    if (! holdOld && (structural || std::abs (sFreq - dF) > dF * 1.0e-6 || std::abs (eg - dG) > 1.0e-3 || std::abs (sQ - dQ) > dQ * 1.0e-6
                       || blend != cur.blend || (blend && std::abs (sRange - dR) > 1.0e-3)))
    {
        FilterSpec spec;
        spec.type = p.type;
        spec.freq = sFreq;
        spec.gainDB = eg;
        spec.q = sQ;
        spec.slopeIndex = p.slope;

        if (startFade)
        {
            prev = cur;
            fadePos = 0;
            fadeLen = (int) (fs * 0.02);
        }

        const SectionSet sections = FilterDesign::design (spec, fs);
        cur.num = sections.num;
        for (int i = 0; i < sections.num; ++i)
            cur.svf[(size_t) i] = SvfCoeffs (sections.s[(size_t) i]);
        if (blend)
        {
            spec.gainDB = sGain + sRange;
            const SectionSet far = FilterDesign::design (spec, fs);
            cur.farNum = far.num;
            for (int i = 0; i < far.num; ++i)
                cur.farSvf[(size_t) i] = SvfCoeffs (far.s[(size_t) i]);
        }

        if (structural)
            cur.st = {};
        if (structural || blend != cur.blend)
        {
            cur.farSt = {};
            cur.share = 0.0;
        }
        cur.blend = blend;

        designedType = tp;
        designedSlope = p.slope;
        dF = sFreq; dG = eg; dQ = sQ; dR = sRange;
    }
    liveShare = blend && cur.blend;
    if (liveShare) cur.share = share[n - 1];

    if (! doFilter)
        return;

    if (p.ownSplit())
    {
        // only the masked part goes through the filter, the change goes back into the signal
        if (mask == nullptr) return;
        float pL[64], pR[64], inL[64], inR[64];
        for (int i = 0; i < n; ++i)
        {
            pL[i] = inL[i] = (tL[i] + sL[i]) * mask[i];
            pR[i] = inR[i] = (tR[i] + sR[i]) * mask[i];
        }
        render (pL, pR, n, 0);
        for (int i = 0; i < n; ++i) { tL[i] += pL[i] - inL[i]; tR[i] += pR[i] - inR[i]; }
    }
    else if (p.pl != Placement::Sustain)
        render (tL, tR, n, 0);
    sustainTail = split ? (int) fs : std::max (0, sustainTail - n);
    if (p.pl != Placement::Transient && ! p.ownSplit() && sustainTail > 0)
        render (sL, sR, n, 1);

    if (fadeLen > 0 && (fadePos += n) >= fadeLen)
        fadeLen = 0;

    // safety against blow-ups
    const auto bad = [] (const auto& streams, int num)
    {
        for (const auto& stream : streams)
            if (num > 0 && ! std::isfinite (stream[(size_t) (num - 1)].z1[0] + stream[(size_t) (num - 1)].z1[1])) return true;
        return false;
    };
    if (bad (cur.st, cur.num) || (cur.blend && bad (cur.farSt, cur.farNum)))
        resetStates();
}
} // namespace sq
