#pragma once
#include <array>

#include "Biquad.h"

namespace sq
{
enum class DriveModel { SSL = 0, Neve, EMI, Tape };

/**
    Analog console / tape drive stage.

    Each model = pre-emphasis EQ -> anti-aliased (1st-order ADAA) waveshaper -> de-emphasis
    + model colour EQ -> DC blocker. The output is calibrated so a -18 dBFS (0 VU) sine keeps
    its level; all colour EQ scales with the drive amount, so at
    0 dB drive the stage is bypassed exactly. Zero latency.

      SSL  : clean until the knee, then a firm symmetric clip (odd harmonics)
      Neve : even-order rich, transformer lows saturate first, silky top
      EMI  : germanium "thick" asymmetric curve (2nd), presence lift, rounded top
      Tape : symmetric (3rd/5th), HF compression + level-dependent HF loss, head bump
*/
class ConsoleDrive
{
public:
    void prepare (double sampleRate);
    void reset();

    /** driveDB 0..24, mix 0..1 */
    void setParameters (DriveModel model, float driveDB, float mix);

    /** true (default): output level is kept (used by the Analog EQ colour stage).
        false: the drive works like a console INPUT GAIN - the level rises with the gain
        and the signal hits the console curve harder (used by the preamp). */
    void setLevelCompensation (bool on) noexcept { compensate = on; }

    void process (float* L, float* R, int n) noexcept;

    bool isActive() const noexcept { return driveDB > 0.001f || curDriveDB > 0.001f; }

private:
    struct Channel
    {
        std::array<BiquadState, 4> pre {}, post {};
        double xPrev = 0.0, fPrev = 0.0;
        double dcX = 0.0, dcY = 0.0;
        double tapeEnv = 0.0, tapeLp = 0.0;
    };

    void design();
    double shape (double x) const noexcept;
    double antiderivative (double x) const noexcept;
    double slope (double x) const noexcept;
    double processSample (double x, Channel& c) noexcept;

    double fs = 48000.0;
    DriveModel model = DriveModel::SSL, designedModel = DriveModel::SSL;
    float driveDB = 0.0f, mix = 1.0f;
    bool compensate = true;
    double curDriveDB = 0.0, designedDrive = -1.0;
    double tapeEnvRel = 0.999, tapeLpBase = 0.0, driveT = 0.0;
    static constexpr int kTableN = 24;
    static constexpr double kTableLo = -42.0;
    std::array<double, kTableN> makeupTable {};
    double tableDrive = -1.0, env = 0.0, makeupTarget = 1.0;
    DriveModel tableModel = DriveModel::Tape;
    double gainIn = 1.0, makeup = 1.0, sslM = 0.0, sslMo = 0.0, bias = 0.0, biasOut = 0.0, dcR = 0.999;

    SectionSet preEq, postEq;
    Channel ch[2];
};
} // namespace sq
