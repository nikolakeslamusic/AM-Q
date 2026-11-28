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

void TransientSplitter::process (const float* inL, const float* inR,
                                 float* tL, float* tR, float* sL, float* sR, int n) noexcept
{
    const float invThr = 1.0f / thresholdDB;

    for (int i = 0; i < n; ++i)
    {
        const float l = inL[i];
        const float r = inR[i];
        const float d = std::max (std::abs (l), std::abs (r));

        pre  = d > pre ? d : preRel * pre + (1.0f - preRel) * d;
        fast = pre > fast ? fastAtt * fast + (1.0f - fastAtt) * pre
                          : envRel * fast + (1.0f - envRel) * pre;
        slow = pre > slow ? slowAtt * slow + (1.0f - slowAtt) * pre
                          : envRel * slow + (1.0f - envRel) * pre;

        float target = 0.0f;
        if (fast > 1.0e-6f)
        {
            const float ratio = fast / (slow + 1.0e-9f);
            if (ratio > 1.0f)
            {
                const float db = 20.0f * std::log10 (ratio) - deadZoneDB;
                if (db > 0.0f)
                    target = std::min (1.0f, db * invThr);
            }
        }

        mask = target > mask ? maskAtt * mask + (1.0f - maskAtt) * target
                             : maskRel * mask + (1.0f - maskRel) * target;

        const float tl = l * mask;
        const float tr = r * mask;
        tL[i] = tl;  sL[i] = l - tl;
        tR[i] = tr;  sR[i] = r - tr;
    }

    if (! std::isfinite (pre) || ! std::isfinite (fast) || ! std::isfinite (slow) || ! std::isfinite (mask))
        reset();
}
} // namespace sq
