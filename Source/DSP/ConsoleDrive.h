#pragma once
#include "Oversampler.h"
#include <array>
#include <memory>

namespace sq
{
enum class DriveModel { British = 0, ClassA, Abbey };

/**
    Analog console saturation. Every desk is a black-box model fitted to measurements
    (British E, Class A 73, Abbey 12345), Drive 0..12,
    left and right with their own channel tolerances:

      w = (even * v^2 + odd * v|v|) / (1 + |v|) + linear * v, v = voice filter
      British E : c = clip (tone (x)),            y = out (c) + post (w), voice fed by c
      Class A   : c = clip (tone (x)),            y = out (c) + w,        voice fed by x
      Abbey     : c = clip (tone (x)),            y = last (out (c) + post (w)), voice fed by c

    While British E overloads, a slow envelope reshapes its saturation; Abbey's curve gets a slow bias from the DC of its clipper. Can run oversampled (linear-phase first stage,
    latency reported to the host). Switched off it is an exact bypass without latency.
*/
class ConsoleDrive
{
public:
    ConsoleDrive();
    ~ConsoleDrive();

    void prepare (double sampleRate, int maxBlock);
    void reset();

    /** driveDB 0..12, trimDB = gain at the very end of the stage (like TRIM on the reference), mix 0..1,
        quality 0..2 = 4x / 8x / 16x (at 44.1 / 48 kHz), 3 = off */
    void setParameters (DriveModel model, bool enabled, float driveDB, float trimDB, float mix, int quality);

    void process (float* L, float* R, int n) noexcept;

    int getLatencySamples() const noexcept;

    bool isIdle() const noexcept { return fade <= 0.0; }

    /** Peak of the stage's output (after the trim) in the last block, 0 while it is off. */
    float getPeak (int channel) const noexcept { return peak[channel]; }

private:
    struct Filter   // one biquad for left and right
    {
        Stereo b0 = 0.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
        void design (int channel, const double* section, double fs) noexcept;
    };

    struct BaseRate;                          // filters for running without oversampling
    std::unique_ptr<BaseRate> baseRate;

    int stagesFor (int quality) const noexcept;
    void activate();
    void design();
    void processCore (Stereo* s, int n) noexcept;
    template <DriveModel desk> void render (Stereo* s, int n) noexcept;
    template <int K> static void runGroup (Filter* f, Stereo* s, int n) noexcept;
    static void run (Filter* f, int count, Stereo* s, int n) noexcept;

    std::array<std::unique_ptr<Oversampler>, 5> oversamplers;   // index = number of 2x stages
    juce::AudioBuffer<double> buffer;
    std::array<Stereo, 32> padLine {};   // fractional delay that makes the oversampling latency a whole number of samples
    Stereo padIn = 0.0, padOut = 0.0;
    int padSamples = 0, padPos = 0;
    double padCoef = 0.0;

    double fs = 48000.0, osFs = 192000.0;
    DriveModel model = DriveModel::British, wantedModel = DriveModel::British;
    int stages = 2, wantedStages = 2;
    bool enabled = false;
    float peak[2] { 0.0f, 0.0f };
    double trim = 1.0, curTrim = 1.0;   // linear gain
    double driveDB = 0.0, mix = 1.0, curDrive = 0.0, curMix = 1.0, designedDrive = -1.0;
    double fade = 0.0;   // 0 = bypassed, 1 = fully in
    int warm = 0;        // samples run silently since the stage was started, before it fades in

    std::array<Filter, 6> tone;
    std::array<Filter, 5> voice;
    std::array<Filter, 4> post;
    std::array<Filter, 8> out;
    std::array<Filter, 2> last, high96;      // high96: Abbey at 88.2 and 96 kHz only
    int numTone = 0, numVoice = 0, numPost = 0, numOut = 0, numLast = 0, numHigh = 0;
    Stereo gain = 0.0, outGain = 0.0, voiceGain = 0.0, even = 0.0, odd = 0.0, linear = 0.0, clipPos = 0.0, clipNeg = 0.0, evenLift = 0.0, oddLift = 0.0, linearLift = 0.0, outLift = 0.0, liftKnee = 0.0, liftPower = 0.0;
    Stereo detectHigh = 0.0, detectScale = 0.0, weightLow = 0.0, weightHigh = 0.0, bias = 0.0;                                // overload detector
    Stereo env1 = 0.0, env2 = 0.0, excess = 0.0, bandLow = 0.0, bandHigh = 0.0, bandPower = 0.0, fullPower = 0.0, overload = 0.0;
    Stereo lag[2] {}, lagV[2] {}, low[3] {}, high[3] {};   // Abbey: slow low-pass (two sections), band filter of the weighting
    int tick = 0;
    double detectCoef = 0.0, liftCoef = 0.0, lagCoef[2] {}, weightCoef = 0.0;
};
} // namespace sq
