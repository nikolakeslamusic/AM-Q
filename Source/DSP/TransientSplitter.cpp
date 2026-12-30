#include "TransientSplitter.h"
#include <cmath>
#include <algorithm>

namespace sq
{
float TransientSplitter::coef (double ms, double sampleRate)
{
    return (float) std::exp (-1.0 / (0.001 * std::max (ms, 0.001) * sampleRate));
}

void TransientSplitter::prepare (double sampleRate)
{
    fs = sampleRate;
    preRel  = coef (15.0, fs);   // peak-hold pre envelope (bridges waveform cycles)
    fastAtt = coef (0.1, fs);
    slowAtt = coef (15.0, fs);
    envRel  = coef (120.0, fs);  // identical release -> no false transients in steady state
    maskAtt = coef (0.4, fs);
    maskRel = coef (60.0, fs);
    lastSmoothMs = -1.0f;
    reset();
}

void TransientSplitter::reset()
{
    pre = fast = slow = mask = 0.0f;
}

void TransientSplitter::setParameters (float sensitivity, float smoothingMs)
{
    sensitivity = std::clamp (sensitivity, 0.0f, 1.0f);
    // 0 % -> 24 dB needed for a full transient, 100 % -> 1 dB
    thresholdDB = 24.0f * std::pow (1.0f / 24.0f, sensitivity);
    deadZoneDB  = 6.0f - 5.5f * sensitivity;

    if (smoothingMs != lastSmoothMs)
    {
        lastSmoothMs = smoothingMs;
        maskRel = coef (smoothingMs, fs);
    }
}

void TransientSplitter::detect (const float* inL, const float* inR, float* onsetDB, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const float d = std::max (std::abs (inL[i]), std::abs (inR[i]));

        pre  = d > pre ? d : preRel * pre + (1.0f - preRel) * d;
        fast = pre > fast ? fastAtt * fast + (1.0f - fastAtt) * pre
                          : envRel * fast + (1.0f - envRel) * pre;
        slow = pre > slow ? slowAtt * slow + (1.0f - slowAtt) * pre
                          : envRel * slow + (1.0f - envRel) * pre;

        onsetDB[i] = 0.0f;
        if (fast > 1.0e-6f)
        {
            const float ratio = fast / (slow + 1.0e-9f);
            if (ratio > 1.0f)
                onsetDB[i] = 20.0f * std::log10 (ratio);
        }
    }

    if (! std::isfinite (pre) || ! std::isfinite (fast) || ! std::isfinite (slow))
    {
        reset();
        std::fill (onsetDB, onsetDB + n, 0.0f);
    }
}

void TransientSplitter::process (const float* inL, const float* inR, const float* onsetDB,
                                 float* tL, float* tR, float* sL, float* sR, int n) noexcept
{
    const float invThr = 1.0f / thresholdDB;

    for (int i = 0; i < n; ++i)
    {
        const float l = inL[i];
        const float r = inR[i];

        float target = 0.0f;
        const float db = onsetDB[i] - deadZoneDB;
        if (db > 0.0f)
            target = std::min (1.0f, db * invThr);

        mask = target > mask ? maskAtt * mask + (1.0f - maskAtt) * target
                             : maskRel * mask + (1.0f - maskRel) * target;

        const float tl = l * mask;
        const float tr = r * mask;
        tL[i] = tl;  sL[i] = l - tl;
        tR[i] = tr;  sR[i] = r - tr;
    }

    if (! std::isfinite (mask))
        reset();
}

// ------------------------------------------------------------------ HitMask
void HitMask::setParameters (double fs, bool sustain, float sens, float durMs, float gainDB) noexcept
{
    if (sustain == forSustain && fs == lastFs && sens == lastSens && durMs == lastDur && gainDB == lastGain) return;
    const auto pole = [fs] (double ms) { return std::exp (-1000.0 / (ms * fs)); };
    const bool first = lastFs == 0.0 || sustain != forSustain;

    goal = std::pow (10.0, gainDB / 20.0);
    floorLevel = std::pow (10.0, -5.0 * std::clamp (sens, 0.0f, 1.0f));
    glide = pole (10.0);
    if (sustain)
    {
        const double amount = std::clamp (gainDB / 24.0, -1.0, 1.0);
        const double apart = amount < 0.0 ? std::pow (10.0, -amount) : std::pow (20.0, 0.5 * amount);
        fastRel = pole (durMs / apart);
        slowRel = pole (durMs * apart);
    }
    else
    {
        fastRel = slowRel = pole (50.0);
        slowAtt  = pole (1.0253 * durMs);
        stageAtt = pole (0.3597 * durMs);
    }
    forSustain = sustain; lastFs = fs; lastSens = sens; lastDur = durMs; lastGain = gainDB;
    if (first) reset();
}

void HitMask::process (const float* inL, const float* inR, float* mask, int n) noexcept
{
    const auto fall = [] (double state, double x, double rel) { return x > state ? x : x + (state - x) * rel; };
    for (int i = 0; i < n; ++i)
    {
        const double x = 0.5 * std::abs ((double) inL[i] + inR[i]);
        limit = goal + (limit - goal) * glide;
        if (! forSustain && (limit > 1.0) != up)   // the other follower takes over where nothing is changed
        {
            up = ! up;
            slow = fast;
            std::fill (std::begin (stage), std::end (stage), fast);
        }

        fast = fall (fast, x, fastRel);
        double late = 0.0;
        if (forSustain)
            late = slow = fall (slow, x, slowRel);
        else if (up)
            late = slow = x + (slow - x) * (x > slow ? slowAtt : slowRel);
        else
        {
            late = x;
            for (int k = 0; k < numStages; ++k)   // a cut stays whole for the hit, then lets go in one move
            {
                auto& s = stage[k];
                s = late > s ? late + (s - late) * stageAtt : k == 0 ? late + (s - late) * slowRel : late;
                late = s;
            }
        }

        const double over = std::max (fast, late) + floorLevel, under = std::min (fast, late) + floorLevel;
        const double gain = limit > 1.0 ? std::min (limit, over / under) : std::max (limit, under / over);
        mask[i] = std::abs (limit - 1.0) < 1.0e-4 ? 0.0f : (float) ((gain - 1.0) / (limit - 1.0));
    }
    if (! std::isfinite (fast) || ! std::isfinite (slow) || ! std::isfinite (stage[0]) || ! std::isfinite (stage[numStages - 1])) reset();
}
} // namespace sq
