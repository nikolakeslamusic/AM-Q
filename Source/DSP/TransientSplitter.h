#pragma once
#include <algorithm>
#include <iterator>

namespace sq
{
/**
    Phase-coherent Transient / Sustain splitter.

    A stereo-linked dual envelope detector (fast + slow follower) produces a
    smooth per-sample "transient mask" m in [0, 1]. The signal is then split as

        transient = x * m
        sustain   = x - transient

    so transient + sustain == x exactly (no filters, no phase shift, no latency).
*/
class TransientSplitter
{
public:
    static float coef (double ms, double fs);

    void prepare (double sampleRate);
    void reset();

    /** sensitivity 0..1, smoothingMs = release time of the transient mask. */
    void setParameters (float sensitivity, float smoothingMs);

    /** How far the level jumps at each sample, in dB (0 = no hit). */
    void detect (const float* inL, const float* inR, float* onsetDB, int numSamples) noexcept;

    void process (const float* inL, const float* inR, const float* onsetDB,
                  float* tL, float* tR, float* sL, float* sR, int numSamples) noexcept;

    float getMask() const noexcept { return mask; }

private:
    double fs = 44100.0;
    float preRel = 0, fastAtt = 0, slowAtt = 0, envRel = 0, maskAtt = 0, maskRel = 0;
    float pre = 0, fast = 0, slow = 0, mask = 0;
    float thresholdDB = 6.0f, deadZoneDB = 3.0f;
    float lastSmoothMs = -1.0f;
};

/** The part of the signal one band works on: the hits, or what follows them (0 to 1 per sample).

    Two followers hear the level (the middle of L and R): one goes straight up with a hit, the other is late.
    Their distance is the gain the band has at that moment, never more than its own gain.
        transient: the late one needs `duration` to catch up; both fall alike, so an even sound does nothing
        sustain:   both go up at once and fall apart after the hit; more gain = further apart
    Sensitivity sets the level from which the band listens: 0 % = 0 dB, 100 % = -100 dB. */
class HitMask
{
public:
    void reset() noexcept { fast = slow = 0.0; std::fill (std::begin (stage), std::end (stage), 0.0); limit = goal; }

    /** sensitivity 0..1, durationMs = how long a hit / what follows it lasts, gainDB = the band's gain (a filter without one: a cut). */
    void setParameters (double sampleRate, bool sustain, float sensitivity, float durationMs, float gainDB) noexcept;
    void process (const float* inL, const float* inR, float* mask, int numSamples) noexcept;

private:
    static constexpr int numStages = 8;
    bool forSustain = false, up = true;
    double floorLevel = 0.003, limit = 1.0, goal = 1.0, glide = 0.0;
    double fastRel = 0.0, slowAtt = 0.0, slowRel = 0.0, stageAtt = 0.0;
    double fast = 0.0, slow = 0.0, stage[numStages] = {};
    double lastFs = 0.0;
    float lastDur = -1.0f, lastSens = -1.0f, lastGain = 1000.0f;
};
} // namespace sq
