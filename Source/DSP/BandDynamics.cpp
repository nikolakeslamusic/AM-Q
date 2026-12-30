#include "BandDynamics.h"
#include "EQBand.h"
#include "FastMath.h"
#include "FilterDesign.h"
#include <algorithm>

namespace sq
{
void BandDynamics::prepare (double sampleRate)
{
    fs = sampleRate;
    lastAttack = lastRelease = -1.0;
    FilterSpec spec;
    spec.type = FilterType::HighCut;
    spec.freq = 6500.0;
    spec.slopeIndex = 1;        // 12 dB/oct
    smooth = FilterDesign::design (spec, fs).s[0];
    size_t size = 1024;
    while (size < (size_t) (0.103 * fs) + 4) size *= 2;      // the longest hold
    queue.assign (size, 0.0);
    queuedAt.assign (size, 0);
    reset();
}

void BandDynamics::reset() noexcept
{
    z1[0] = z1[1] = z2[0] = z2[1] = 0.0;
    peak = fast = slow = 0.0;
    count = 0;
    level = 0.0;
    head = tail = now = 0;
    s1 = s2 = 0.0;
    top = 0.01;
    gain = 0.0;
    below = false;      // setParameters starts it with no change of gain
}

void BandDynamics::setDetector (const BiquadCoeffs& c, FilterType type) noexcept
{
    const double lo = 1.0 + c.a1 + c.a2, hi = 1.0 - c.a1 + c.a2;
    const double g = std::sqrt (lo / hi);
    k = 2.0 * (1.0 - c.a2) / (g * hi);
    a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    shape = type == FilterType::LowShelf ? 1 : type == FilterType::HighShelf ? 2 : 0;
}

namespace
{
/** Straight lines between the measured points. */
template <size_t N>
double between (const double (&at)[N], const double (&value)[N], double x) noexcept
{
    size_t i = 0;
    while (i + 2 < N && x > at[i + 1]) ++i;
    const double t = std::clamp ((x - at[i]) / (at[i + 1] - at[i]), 0.0, 1.0);
    return value[i] + t * (value[i + 1] - value[i]);
}
}

/** Manual, both 0..100 %. Everything counts in dB, under the threshold in parts of the range. */
void BandDynamics::setManualTimes (double attack, double rel) noexcept
{
    static constexpr double at[] { 0.0, 10.0, 25.0, 50.0, 70.0, 82.36, 90.0, 100.0 },
                            ms[] { 2.18, 4.36, 56.63, 175.3, 392.0, 760.4, 1748.6, 2172.4 };
    const double perMs = 0.001 * fs, back = between (at, ms, rel), part = 0.01 * rel;
    const double quick = std::max (0.0, 1.0 - 0.05 * attack);       // a quick attack waits before it lets go
    const auto coef = [perMs] (double t) { return 1.0 - std::exp (-1.0 / (perMs * t)); };

    cAttack = coef (0.1086 + 2.604e-6 * attack * attack * attack * attack);
    cCharge = coef (52.0 + 217.0 * quick);
    cSlow = coef (109.2 + 0.25 * back);
    window = (std::uint32_t) std::max (1L, std::lround (perMs * (0.1146 + quick * (2.0 + rel))));
    release = perMs * back;
    heavier = below ? perMs * 109.2 : 0.0;
    far0 = 1.0 - 0.7 * quick;
    far1 = quick * (below ? 2.5 : 0.07);
    lateAmount = (below ? 0.17 : 0.32) * part * (1.0 - part);
    lateLevel = below ? 0.037 : 1.3;
    nearAmount = quick * (below ? 0.033 : 0.056);
    nearLevel = below ? 0.04 : 1.0;
    near = far0;
}

/** Auto: everything follows the part of the spectrum the band works on, from 10 dB under its peak on one side to the other. */
struct BandDynamics::AutoBand
{
    double low, centre, octaves;

    AutoBand (FilterType type, double freq, double q) noexcept
    {
        double high = 30000.0;
        low = freq;
        if (type == FilterType::LowShelf)
        {
            low = 20.0;
            high = freq;
        }
        else if (type != FilterType::HighShelf)
        {
            const double width = type == FilterType::TiltShelf ? 2.0 * std::pow (q, 0.47) : q;
            const double side = std::exp (std::asinh (1.4138 / std::clamp (width, 0.025, 6.589)));
            low = std::max (10.0, freq / side);
            high = std::min (high, freq * side);
        }
        high = std::max (high, low);
        octaves = std::log2 (high / low);
        centre = std::sqrt (low * high);
    }

    double wide() const noexcept     { return std::clamp ((octaves - 2.0) / 6.0, 0.0, 1.0); }
    double knee() const noexcept     { return 3.0 + 3.0 * std::clamp (octaves - 3.0, 0.0, 5.0); }
    // times in ms
    double attack() const noexcept   { return 0.8595 + 4.351 * wide() + std::min (5.92, 28.26 / std::sqrt (low)); }
    double fast() const noexcept     { return 46.82 + 2597.0 / std::max (100.0, centre); }
    double charge() const noexcept   { return std::max (52.14, 104.81 - 843.2 / std::sqrt (low)); }
    double hold() const noexcept     { return 6.527 + 8.686 * std::min (1.0, wide() + 100.0 / centre); }
};

double BandDynamics::autoKnee (FilterType type, double freq, double q, double range) noexcept
{
    // the wider the band and the larger the range, the softer
    return AutoBand (type, freq, q).knee() + 0.04667 * range * range;
}

void BandDynamics::setParameters (const BandParams& p, double freq, double q) noexcept
{
    automatic = p.autoDyn;
    if (const bool b = ! automatic && p.below; b != below)
    {
        below = b;
        fast = slow = b ? 1.0 : 0.0;        // start with no change of gain
        s1 = fast * (1.0 - smooth.b0);
        s2 = fast * (smooth.b2 - smooth.a2);
        head = tail;
    }
    range = std::abs ((double) p.range);
    full = below ? 1.0 : range;
    sign = p.range < 0.0f ? -1.0 : 1.0;

    if (automatic)
    {
        // full range is reached at -40 dB, the slope is one dB per dB; a wide band and a large range get a softer knee
        thr = -40.0 - range;
        slope = 1.0;
        knee = autoKnee (p.type, freq, q, range);
        endKnee = 0.0;
    }
    else
    {
        thr = p.thr;
        knee = std::min ((double) p.knee, 30.0);
        if (below)
        {
            slope = (p.ratio - 1.0) / 36.0;
            endKnee = knee / 36.0;
            thr -= 0.5 * knee;          // the whole knee lies under the threshold
        }
        else
        {
            slope = p.ratio > 99.9f ? 1.0 : 1.0 - 1.0 / p.ratio;        // the end of the knob is a limiter
            endKnee = std::min (12.0 + 0.6 * p.knee, 30.0);
        }
    }

    if (const double e = thr + (below ? 0.5 : -0.5) * knee + (automatic ? 40.0 : 0.0); e != lastEdge)      // Auto: under the loudest peaks
    {
        lastEdge = e;
        edge = std::max (1.0e-12, std::pow (10.0, e / 20.0));
    }

    // what the times are set to; Auto: by the frequency and the width of the band, in small steps
    const auto steps24 = [] (double x) { return std::round (std::log2 (x) * 24.0) / 24.0; };
    const double oct = automatic ? steps24 (std::clamp (freq, 10.0, 30000.0)) : 0.0, width = automatic ? steps24 (std::clamp (q, 0.025, 40.0)) : 0.0;
    const double attack = automatic ? 1000.0 + oct + 100.0 * width + 5000.0 * (double) p.type : (double) p.att;
    const double release = automatic ? -2.0 : p.rel + (below ? 1000.0 : 0.0);
    if (attack != lastAttack || release != lastRelease)
    {
        lastAttack = attack;
        lastRelease = release;
        const auto coef = [this] (double ms, int samples) { return 1.0 - std::exp (-(double) samples / (0.001 * ms * fs)); };
        if (automatic)
        {
            const AutoBand t (p.type, std::exp2 (oct), std::exp2 (width));
            cAttack = coef (t.attack(), step); cFast = coef (t.fast(), step); cCharge = coef (t.charge(), step); cSlow = coef (242.85, step);
            cFall = coef (t.hold(), 1);
            cTop = coef (4390.0, 1);
        }
        else
            setManualTimes (p.att, p.rel);
    }
}

double BandDynamics::curve (double level) const noexcept
{
    const double over = below ? thr - level : level - thr, half = 0.5 * knee;
    double g = over <= -half ? 0.0 : over >= half ? over : (over + half) * (over + half) / (2.0 * knee);
    g *= slope;
    const double d = g - full, e = 0.5 * endKnee;
    if (d >= e) return full;
    if (d > -e) g -= (d + e) * (d + e) / (2.0 * endKnee);
    return std::max (0.0, g);
}

void BandDynamics::push (double l, double r) noexcept
{
    const double in[2] { l, r };
    double loud = 0.0;
    for (int c = 0; c < 2; ++c)
    {
        const double v3 = in[c] - z2[c];
        const double bp = a1 * z1[c] + a2 * v3, lp = z2[c] + a2 * z1[c] + a3 * v3;
        z1[c] = 2.0 * bp - z1[c];
        z2[c] = 2.0 * lp - z2[c];
        const double hp = in[c] - k * bp - lp;
        const double e = shape == 0 ? k * bp : shape == 1 ? lp : hp;
        loud = std::max (loud, std::abs (e));
    }
    if (! automatic)
    {
        manual (loud);
        return;
    }

    // the threshold follows the loudest peaks: up at once, down slowly. The gain holds its peaks, not the level
    peak = std::max (peak, loud);
    top = std::max (0.01, loud > top ? loud : top + (loud - top) * cTop);
    const double g = loud > edge * top ? curve (fastDB (loud / top) - 40.0) : 0.0;
    gain = g > gain ? g : gain + (g - gain) * cFall;
    if (++count >= step) advance();
}

void BandDynamics::advance() noexcept
{
    count = 0;
    if (! std::isfinite (peak + z1[0] + z1[1])) { reset(); return; }
    level = peak;
    peak = 0.0;

    const double aim = std::max (gain, slow);
    fast += (aim - fast) * (aim > fast ? cAttack : cFast);
    slow += (gain - slow) * (gain > slow ? cCharge : cSlow);
}

double BandDynamics::heldPeak (double g) noexcept
{
    const auto mask = (std::uint32_t) queue.size() - 1u;
    const auto at = [mask] (std::uint32_t i) { return (size_t) (i & mask); };
    ++now;
    while (head != tail && now - queuedAt[at (head)] >= window) ++head;
    while (head != tail && queue[at (tail - 1)] <= g) --tail;
    queue[at (tail)] = g;
    queuedAt[at (tail)] = now;
    ++tail;
    return queue[at (head)];
}

void BandDynamics::manual (double loud) noexcept
{
    if (! std::isfinite (loud + z1[0] + z1[1])) { reset(); return; }
    level = loud;

    // under the threshold the times count for the way back: a loud part opens the band with the attack,
    // a quiet part closes it with the release
    const double x = heldPeak (below ? (loud >= edge ? 1.0 : 1.0 - curve (fastDB (loud + 1.0e-9)))
                                   : (loud <= edge ? 0.0 : curve (fastDB (loud + 1.0e-9))));
    const double y = smooth.b0 * x + s1;
    s1 = smooth.b1 * x - smooth.a1 * y + s2;
    s2 = smooth.b2 * x - smooth.a2 * y;
    const double g = std::abs (y);

    const double aim = std::max (g, slow), way = fast - aim;
    if (way < 0.0)
        fast -= way * cAttack;      // a slow attack goes on after the sound is over
    else
    {
        // the last bit takes a little longer; after a quick attack a large way back too
        if ((now & 15u) == 0)
        {
            late = 1.0 + lateAmount * std::exp (-fast / lateLevel);
            near = far0 + nearAmount * std::exp (-way / nearLevel);
        }
        fast -= way / (0.5 + std::max (0.5, (release + heavier * slow) * (near + far1 * way) * late));
    }
    slow += (g - slow) * (g > slow ? cCharge : cSlow);
}
} // namespace sq
