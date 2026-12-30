#pragma once

#include <atomic>
#include "BandDynamics.h"
#include "FilterDesign.h"
#include "TransientSplitter.h"

namespace sq
{
struct BandParams
{
    bool active = false, bypass = false;
    FilterType type = FilterType::Bell;
    float freq = 1000.0f, gain = 0.0f, q = 1.0f;
    int slope = 1;
    ChannelRoute ch = ChannelRoute::Stereo;
    Placement pl = Placement::All;
    bool dyn = false, sc = false;
    float thr = -30.0f, range = -6.0f;
    bool classic = false;                       // made before the compressor controls and the T/S settings of each band: sounds as it did
    bool autoDyn = true, below = false;
    float att = 50.0f, rel = 50.0f, ratio = 100.0f, knee = 12.0f, look = 0.0f;
    float sens = 50.0f, dur = 60.0f;            // T/S

    /** The band takes its own part of the signal. */
    bool ownSplit() const noexcept { return pl != Placement::All && ! classic; }
    bool usesLookahead() const noexcept { return dyn && typeHasGain (type) && ! classic && ! autoDyn && look > 0.0f; }

    bool operator== (const BandParams& o) const noexcept
    {
        return active == o.active && bypass == o.bypass && type == o.type
            && freq == o.freq && gain == o.gain && q == o.q && slope == o.slope
            && ch == o.ch && pl == o.pl && dyn == o.dyn && sc == o.sc && thr == o.thr && range == o.range
            && classic == o.classic && autoDyn == o.autoDyn && below == o.below && att == o.att && rel == o.rel && ratio == o.ratio
            && knee == o.knee && look == o.look && sens == o.sens && dur == o.dur;
    }
    bool operator!= (const BandParams& o) const noexcept { return ! (*this == o); }
};

FilterSpec toSpec (const BandParams& p) noexcept;

/** A dynamic band is a mix of two fixed filters, one at its gain and one at the end of its range.
    This is the share of the second one for a change of gain in dB. */
inline double dynamicShare (double change, double range) noexcept
{
    return std::abs (range) < 1.0e-3 ? 0.0
         : std::clamp ((std::pow (10.0, change / 20.0) - 1.0) / (std::pow (10.0, range / 20.0) - 1.0), -0.1, 1.1);
}

/** What the linear-phase engine needs to know about a band. */
struct LPBandSpec
{
    bool engaged = false;
    FilterSpec spec;
    double range = 0.0, change = 0.0;       // dynamic gain (see dynamicShare)
    ChannelRoute ch = ChannelRoute::Stereo;
    Placement pl = Placement::All;
    bool own = false;           // works on its own part of the signal, given by:
    float sens = 50.0f, dur = 60.0f;
};

/**
    One EQ band working on the two structural streams (transient + sustain),
    each a stereo pair. Handles parameter smoothing, routing (All / Transient /
    Sustain and Stereo / L / R / M / S) and the optional dynamic gain.
*/
class EQBand
{
public:
    void prepare (double sampleRate);
    void reset();

    void setTarget (const BandParams& p) noexcept { target = p; }
    const BandParams& getTarget() const noexcept { return target; }

    /** Processes one short chunk (<= 64 samples) in place.
        If doFilter is false only smoothing + detection run (linear phase mode).
        split: the sustain stream carries signal (T/S split on).
        mask: the part of the signal a band with its own split works on.
        aheadL/R: what the detector hears if the signal itself is delayed (lookahead). */
    void process (float* tL, float* tR, float* sL, float* sR, int n, bool doFilter, bool split,
                  const float* scL = nullptr, const float* scR = nullptr, const float* mask = nullptr,
                  const float* aheadL = nullptr, const float* aheadR = nullptr) noexcept;

    float getDynamicGainOffset() const noexcept { return dynOffset.load (std::memory_order_relaxed); }
    /** What the dynamic detector hears, in dB. */
    float getLevel() const noexcept { return level.load (std::memory_order_relaxed); }
    LPBandSpec getLPSpec() const noexcept;

private:
    void resetStates() noexcept;

    /** One complete filter: coefficients and the states of both streams and channels. */
    struct Voice
    {
        int num = 0;
        std::array<SvfCoeffs, kMaxSections> svf {};
        // [stream: 0 transient, 1 sustain][section]
        std::array<std::array<SvfState, kMaxSections>, 2> st {};

        // dynamic band: the filter at the end of the range and how much of it was mixed in last
        bool blend = false;
        int farNum = 0;
        double share = 0.0;
        std::array<SvfCoeffs, kMaxSections> farSvf {};
        std::array<std::array<SvfState, kMaxSections>, 2> farSt {};
    };

    void filterStream (Voice& voice, const double* share, float* L, float* R, int n, int si) const noexcept;
    void render (float* L, float* R, int n, int si) noexcept;

    double fs = 44100.0;
    BandParams target;

    double sFreq = 1000.0, sGain = 0.0, sQ = 1.0, sRange = 0.0;
    bool first = true, wasEngaged = false;
    ChannelRoute lastCh = ChannelRoute::Stereo;
    Placement lastPl = Placement::All;
    bool lastOwn = false, lastClassic = false;

    int designedType = -1, designedSlope = -1;
    double dF = -1.0, dG = 1.0e9, dQ = -1.0, dR = 0.0;
    // a large jump or a new shape crossfades from the previous filter instead of gliding
    Voice cur, prev;
    int fadePos = 0, fadeLen = 0;
    int sustainTail = 0;    // samples left to ring out after the split was switched off

    // dynamic detector
    BiquadCoeffs detC;
    BiquadState detS[2];
    double detF = -1.0, detQ = -1.0; int detType = -1;
    double env = 0.0, envA = 0.0, envR = 0.0;
    BandDynamics dynamics;
    double share[64] {};             // the dynamic gain of each sample of the block (see dynamicShare)
    bool liveShare = false;
    double dynF = -1.0, dynQ = -1.0; int dynType = -1;     // what its detector is set to
    double curDyn = 0.0;
    std::atomic<float> dynOffset { 0.0f }, level { -100.0f };
};
} // namespace sq
