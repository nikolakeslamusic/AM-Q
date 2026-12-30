#pragma once

#include <atomic>
#include "FilterDesign.h"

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

    bool operator== (const BandParams& o) const noexcept
    {
        return active == o.active && bypass == o.bypass && type == o.type
            && freq == o.freq && gain == o.gain && q == o.q && slope == o.slope
            && ch == o.ch && pl == o.pl && dyn == o.dyn && sc == o.sc && thr == o.thr && range == o.range;
    }
    bool operator!= (const BandParams& o) const noexcept { return ! (*this == o); }
};

FilterSpec toSpec (const BandParams& p) noexcept;

/** What the linear-phase engine needs to know about a band. */
struct LPBandSpec
{
    bool engaged = false;
    FilterSpec spec;
    ChannelRoute ch = ChannelRoute::Stereo;
    Placement pl = Placement::All;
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
        split: the sustain stream carries signal (T/S split on). */
    void process (float* tL, float* tR, float* sL, float* sR, int n, bool doFilter, bool split,
                  const float* scL = nullptr, const float* scR = nullptr) noexcept;

    float getDynamicGainOffset() const noexcept { return dynOffset.load (std::memory_order_relaxed); }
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
    };

    void filterStream (Voice& voice, float* L, float* R, int n, int si) const noexcept;
    void render (float* L, float* R, int n, int si) noexcept;

    double fs = 44100.0;
    BandParams target;

    double sFreq = 1000.0, sGain = 0.0, sQ = 1.0;
    bool first = true, wasEngaged = false;
    ChannelRoute lastCh = ChannelRoute::Stereo;
    Placement lastPl = Placement::All;

    int designedType = -1, designedSlope = -1;
    double dF = -1.0, dG = 1.0e9, dQ = -1.0;
    // a large jump or a new shape crossfades from the previous filter instead of gliding
    Voice cur, prev;
    int fadePos = 0, fadeLen = 0;
    int sustainTail = 0;    // samples left to ring out after the split was switched off

    // dynamic detector
    BiquadCoeffs detC;
    BiquadState detS[2];
    double detF = -1.0, detQ = -1.0; int detType = -1;
    double env = 0.0, envA = 0.0, envR = 0.0;
    double curDyn = 0.0;
    std::atomic<float> dynOffset { 0.0f };
};
} // namespace sq
