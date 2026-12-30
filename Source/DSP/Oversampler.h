#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include "Stereo.h"

namespace sq
{
/** Stereo oversampling with the half-band filters of juce::dsp::Oversampling (same coefficients, same latency,
    same sound), without its per-sample memory moves. */
class Oversampler
{
public:
    void addLinearPhaseStage (float width, float stopbandDB);
    void addMinimumPhaseStage (float width, float stopbandDB);
    void prepare (int maxBlock);
    void reset();
    double getLatencyInSamples() const noexcept { return latency; }

    /** Returns n << stages samples, to be changed in place before processDown(). */
    Stereo* processUp (const double* L, const double* R, int n) noexcept;
    void processDown (double* L, double* R, int n) noexcept;

private:
    struct Stage
    {
        bool linear = false;
        std::vector<double> fir;            // linear phase: first half of the outer taps
        double centre = 0.0;
        std::vector<double> direct, delayed;   // minimum phase: all-pass coefficients
        std::vector<Stereo> upHistory, downHistory, downOdd;
        std::vector<Stereo> upDirect, upDelayed, downDirect, downDelayed;
        Stereo last = 0.0;
        std::vector<Stereo> buffer;         // output of this stage, twice its input rate
        void up (const Stereo* in, int n) noexcept;
        void down (Stereo* out, int n) noexcept;
    };
    std::vector<Stage> stages;
    std::vector<Stereo> input;
    double latency = 0.0;
};
} // namespace sq
