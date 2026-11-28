#pragma once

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
    void prepare (double sampleRate);
    void reset();

    /** sensitivity 0..1, smoothingMs = release time of the transient mask. */
    void setParameters (float sensitivity, float smoothingMs);

    void process (const float* inL, const float* inR,
                  float* tL, float* tR, float* sL, float* sR, int numSamples) noexcept;

    float getMask() const noexcept { return mask; }

private:
    static float coef (double ms, double fs);

    double fs = 44100.0;
    float preRel = 0, fastAtt = 0, slowAtt = 0, envRel = 0, maskAtt = 0, maskRel = 0;
    float pre = 0, fast = 0, slow = 0, mask = 0;
    float thresholdDB = 6.0f, deadZoneDB = 3.0f;
    float lastSmoothMs = -1.0f;
};
} // namespace sq
