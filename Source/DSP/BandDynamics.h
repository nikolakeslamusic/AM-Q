#pragma once

#include "Biquad.h"
#include "FilterTypes.h"
#include <cstdint>
#include <vector>

namespace sq
{
struct BandParams;

/**
    The dynamic gain of one band: a band-limited level, a static curve and the timing.

    The timing works on the gain in dB, so it is the same for small and large ranges. The release has two
    stages: after a long loud part it is slow, after a short hit most of it is over quickly.
*/
class BandDynamics
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;

    /** detector: the band filter of FilterDesign::dynamicsDetector. */
    void setDetector (const BiquadCoeffs& detector, FilterType type) noexcept;
    void setParameters (const BandParams&, double freq, double q) noexcept;

    /** One sample of the signal the band listens to; for one channel only, r = 0. */
    void push (double l, double r) noexcept;
    /** The change of the band gain now, in dB. */
    double getGain() const noexcept { return sign * (below ? range * (1.0 - fast) : fast); }
    double getLevelDB() const noexcept { return 20.0 * std::log10 (level + 1.0e-9); }

    /** The curve: change of gain for a level, 0 to range; under the threshold 0 to 1. */
    double curve (double level) const noexcept;

    static double autoKnee (FilterType type, double freq, double q, double range) noexcept;

private:
    struct AutoBand;
    static constexpr int step = 2;      // the timing runs once in 2 samples
    void advance() noexcept;
    void manual (double loud) noexcept;
    double heldPeak (double g) noexcept;
    void setManualTimes (double attack, double release) noexcept;

    double fs = 48000.0;
    // detector: state-variable form of the band filter
    double a1 = 0.0, a2 = 0.0, a3 = 0.0, k = 1.0;
    int shape = 0;                      // 0 band, 1 low, 2 high
    double z1[2] {}, z2[2] {};
    double peak = 0.0;
    double top = 0.01, gain = 0.0;      // Auto: the loudest peaks, the held gain of the curve
    // manual: the highest gain of the last moment, as a queue of falling values
    std::vector<double> queue;
    std::vector<std::uint32_t> queuedAt;
    std::uint32_t head = 0, tail = 0, now = 0, window = 1;
    BiquadCoeffs smooth;                // manual: rounds off the steps of the gain
    double s1 = 0.0, s2 = 0.0;
    int count = 0;

    bool automatic = true, below = false;
    double thr = -30.0, range = 0.0, full = 0.0, sign = 1.0, slope = 1.0, knee = 12.0, endKnee = 0.0;
    double cAttack = 1.0, cFast = 1.0, cSlow = 1.0, cCharge = 1.0, cFall = 1.0, cTop = 0.0;
    // manual: how the band lets go, times in samples; far: how much slower a large way back is
    double release = 1.0, heavier = 0.0, far0 = 1.0, far1 = 0.0, lateAmount = 0.0, lateLevel = 1.0, late = 1.0, nearAmount = 0.0, nearLevel = 1.0, near = 1.0;
    double lastAttack = -1.0, lastRelease = -1.0;

    double fast = 0.0, slow = 0.0, level = 0.0;
    double edge = 0.0, lastEdge = 1.0e9;    // the level where the curve begins: on its far side there is nothing to work out
};
} // namespace sq
