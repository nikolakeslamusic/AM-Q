#include "ConsoleDrive.h"
#include "FilterDesign.h"
#include <algorithm>
#include <cmath>

namespace sq
{
namespace
{
    constexpr double kAtanK = kPi * 0.5;
    constexpr double kLn2 = 0.69314718055994530942;

    inline double logCosh (double u) noexcept
    {
        const double a = std::abs (u);
        return a + std::log1p (std::exp (-2.0 * a)) - kLn2;
    }

    // soft arctan curve with unity slope at 0: (2/pi) atan(pi/2 u)
    inline double softAtan (double u) noexcept { return (2.0 / kPi) * std::atan (kAtanK * u); }
    inline double softAtanSlope (double u) noexcept { return 1.0 / (1.0 + kAtanK * kAtanK * u * u); }
    inline double softAtanInt (double u) noexcept
    {
        return (2.0 / kPi) * (u * std::atan (kAtanK * u) - std::log1p (kAtanK * kAtanK * u * u) / (2.0 * kAtanK));
    }

    BiquadCoeffs section (FilterType t, double f, double g, double q, double fs, int slope = 1)
    {
        FilterSpec s;
        s.type = t; s.freq = f; s.gainDB = g; s.q = q; s.slopeIndex = slope;
        const auto set = FilterDesign::design (s, fs);
        return set.num > 0 ? set.s[0] : BiquadCoeffs {};
    }
}

void ConsoleDrive::prepare (double sampleRate)
{
    fs = sampleRate;
    tapeEnvRel = std::exp (-1.0 / (0.05 * fs));
    tapeLpBase = std::exp (-2.0 * kPi * std::min (30000.0, 0.45 * fs) / fs);
    dcR = std::exp (-2.0 * kPi * 2.0 / fs);   // DC blocker at 2 Hz: no audible low-end loss
    designedDrive = -1.0;
    reset();
}

void ConsoleDrive::reset()
{
    for (auto& c : ch)
    {
        for (auto& s : c.pre) s.reset();
        for (auto& s : c.post) s.reset();
        c.xPrev = c.fPrev = 0.0;
        c.dcX = c.dcY = 0.0;
        c.tapeEnv = 0.0;
        c.tapeLp = 0.0;
    }
}

void ConsoleDrive::setParameters (DriveModel m, float dDB, float mx)
{
    if (m != model)
    {
        model = m;
        reset();
        designedDrive = -1.0;
    }
    driveDB = std::clamp (dDB, 0.0f, 24.0f);
    mix = std::clamp (mx, 0.0f, 1.0f);
}

void ConsoleDrive::design()
{
    const double t = std::clamp (curDriveDB / 24.0, 0.0, 1.0);
    driveT = t;
    preEq = SectionSet {};
    postEq = SectionSet {};

    switch (model)
    {
        case DriveModel::SSL:
            // measured curve (Waves NLS, Spike, DRIVE 0..12) - no extra colour EQ
            bias = 0.0;
            break;

        case DriveModel::Neve:
            // measured curve (Scheps 73, LINE mode) - no extra colour EQ: the reference keeps
            // its harmonic levels when its EQ is moved, the EQ sits after the preamp
            bias = 0.0;
            break;

        case DriveModel::EMI:
            // measured curve (Waves NLS, Mike, DRIVE 0..12) - no extra colour EQ
            bias = 0.0;
            break;

        case DriveModel::Tape:
            // symmetric magnetic saturation -> mostly 3rd (+5th), pre/de-emphasis HF compression
            bias = 0.015;
            preEq.add  (section (FilterType::HighShelf, 3000.0,  5.0 * t, 0.7, fs));
            postEq.add (section (FilterType::HighShelf, 3000.0, -5.0 * t, 0.7, fs));
            postEq.add (section (FilterType::Bell, 65.0, 2.0 * t, 1.0, fs));
            postEq.add (section (FilterType::HighCut, std::min (22000.0 - 9000.0 * t, 0.45 * fs), 0.0, 0.7071, fs, 0));
            break;
    }

    // value of the curve at the bias point (removed so silence stays silent)
    if (model == DriveModel::SSL) bias = 0.0;
    biasOut = (model == DriveModel::EMI) ? softAtan (bias) : std::tanh (bias);

    designedDrive = curDriveDB;
    designedModel = model;
}

// SSL ("British E"): soft rational curve fitted to PluginDoctor measurements of a
// 4000 E console emulation (117 Hz sine, black-box input/output only):
//   -10.3 dBFS : H2 -84.7 dBc, H3 -67.4 dBc (THD ~0.045 %)
//   +20 dBFS   : THD ~ -34 dB (~2 %)  -> harmonics plateau instead of hard clipping
//   f(x) = x - a x^3 / (1 + b x^2) + c x^2 / (1 + b x^2)
// mostly 3rd harmonic with a trace of 2nd; never clips, gain tends to (1 - a/b) ~ 0.81.
static constexpr double kSslA = 0.017894, kSslB = 0.095757, kSslC = 0.0003741;

// Spike (Waves NLS, DRIVE 0..12): mostly even harmonics (soft |x| term) whose amount
// grows with drive, plus a small odd u|u| term; the level into the stage rises 0.53 dB/unit
static constexpr double kSpikeE = 0.0556416, kSpikeK = 0.0491448, kSpikeKo = 0.0244183,
                        kSpikeA = 1.0131906, kSpikeB = 0.4212781, kSpikeG = 0.53;
static inline double sslShape (double x, double m, double mo) noexcept
{
    return x + m * (std::sqrt (x * x + kSpikeE * kSpikeE) - kSpikeE) + mo * x * std::abs (x);
}

static inline double sslSlope (double x) noexcept
{
    const double x2 = x * x, d = 1.0 + kSslB * x2;
    return 1.0 - kSslA * (3.0 * x2 + kSslB * x2 * x2) / (d * d) + kSslC * 2.0 * x / (d * d);
}

static inline double sslInt (double x) noexcept
{
    const double x2 = x * x, sb = std::sqrt (kSslB);
    return 0.5 * x2
         - kSslA * (x2 / (2.0 * kSslB) - std::log1p (kSslB * x2) / (2.0 * kSslB * kSslB))
         + kSslC * (x / kSslB - std::atan (sb * x) / (kSslB * sb));
}

// Class A 73: curve fitted to PluginDoctor measurements of a 1073-style preamp in LINE mode
// (117 Hz, -17.3 dBFS, LINE -10 / -15 / -20):
//   H2 -87.6 / -77.7 / -67.8 dBc, H3 -96.7 / -86.7 / -78.0 dBc, H4 -104 / -93 / -84 dBc
// -> 2nd harmonic dominant, every harmonic rises ~2 dB per dB of gain, long even tail.
//   f(x) = x + e x^2|x| + o x^3 + q x^4|x|   (fit error < 1 dB)
// Our Drive 0 dB ~ LINE -10, Drive +10 dB ~ LINE -20 (at -17 dBFS in).
static constexpr double kNeveE = 0.0043746, kNeveO = 0.00297127, kNeveQ = 0.00037977, kNeveLim = 2.5;

static inline double neveRaw (double x) noexcept
{
    const double a = std::abs (x), x2 = x * x;
    return x + kNeveE * x2 * a + kNeveO * x2 * x + kNeveQ * x2 * x2 * a;
}

static inline double neveShape (double x) noexcept
{
    // beyond the measured range: odd part continues linearly, even part holds (no runaway)
    const double a = std::abs (x);
    if (a <= kNeveLim) return neveRaw (x);
    const double l = kNeveLim, l2 = l * l;
    const double oddLim = l + kNeveO * l2 * l, oddSlope = 1.0 + 3.0 * kNeveO * l2;
    const double evenLim = kNeveE * l2 * l + kNeveQ * l2 * l2 * l;
    return std::copysign (oddLim + (a - l) * oddSlope, x) + evenLim;
}

// Abbey 12345: fitted to PluginDoctor measurements of a summing-console emulation
// (Waves NLS, DRIVE 0..12, 117 Hz, -17.3 dBFS):
//   DRIVE 0: H2 -83 / H3 -74 / H5 -100 dBc ... DRIVE 12: H2 -54 / H3 -45 / H5 -70 dBc
// -> 3rd harmonic dominant, H2 ~9 dB below, all harmonics rise together with a long tail:
//   a homogeneous (power-law) curve  f(x) = x + ao sign(x)|x|^p + ae |x|^p, p = 3.4
// Our Drive 0..10 dB ~ NLS DRIVE 0..~10. Beyond |x| = 1.5 the curve continues linearly.
static constexpr double kEmiP = 3.4, kEmiAo = 0.0873578, kEmiAe = 0.0164929, kEmiLim = 1.5;

static inline double emiRaw (double x) noexcept
{
    const double a = std::abs (x), ap = std::pow (a, kEmiP);
    return x + kEmiAo * std::copysign (ap, x) + kEmiAe * ap;
}

static inline double emiShape (double x) noexcept
{
    const double a = std::abs (x);
    if (a <= kEmiLim) return emiRaw (x);
    const double lp = std::pow (kEmiLim, kEmiP);
    const double oddLim = kEmiLim + kEmiAo * lp, oddSlope = 1.0 + kEmiAo * kEmiP * lp / kEmiLim;
    return std::copysign (oddLim + (a - kEmiLim) * oddSlope, x) + kEmiAe * lp;
}

double ConsoleDrive::shape (double x) const noexcept
{
    if (model == DriveModel::EMI)
        return emiShape (x);

    if (model == DriveModel::Neve)
        return neveShape (x);

    if (model == DriveModel::SSL)
        return sslShape (x, sslM, sslMo);

    if (model == DriveModel::EMI)
        return (softAtan (x + bias) - biasOut) / softAtanSlope (bias);

    const double th = std::tanh (bias);
    return (std::tanh (x + bias) - th) / (1.0 - th * th);
}

double ConsoleDrive::slope (double x) const noexcept
{
    if (model == DriveModel::SSL)
        return sslSlope (x);

    if (model == DriveModel::EMI)
        return softAtanSlope (x + bias) / softAtanSlope (bias);

    const double th = std::tanh (bias), t = std::tanh (x + bias);
    return (1.0 - t * t) / (1.0 - th * th);
}

double ConsoleDrive::antiderivative (double x) const noexcept
{
    if (model == DriveModel::SSL)
        return sslInt (x);

    if (model == DriveModel::EMI)
        return (softAtanInt (x + bias) - biasOut * x) / softAtanSlope (bias);

    const double th = std::tanh (bias);
    return (logCosh (x + bias) - th * x) / (1.0 - th * th);
}

double ConsoleDrive::processSample (double x, Channel& c) noexcept
{
    for (int k = 0; k < preEq.num; ++k)
        x = c.pre[(size_t) k].process (x, preEq.s[(size_t) k]);

    const double u = x * gainIn;
    double y;
    if (model == DriveModel::SSL || model == DriveModel::Neve || model == DriveModel::EMI)
    {
        // the measured curves are gentle enough that aliasing is negligible: shape directly
        // (no ADAA correction term, which would add harmonics of its own)
        y = shape (u);
        c.xPrev = u;
        c.fPrev = antiderivative (u);
    }
    else
    {
    // 1st order anti-derivative anti-aliasing
    const double F = antiderivative (u);
    const double du = u - c.xPrev;
    const double mid = 0.5 * (u + c.xPrev);
    y = std::abs (du) > 1.0e-6 ? (F - c.fPrev) / du : shape (mid);
    // ADAA behaves like a half-sample average: restore the linear part with a
    // slope-weighted correction (exact in the linear region, vanishes when clipping)
    double w = slope (mid);
    w *= w; w *= w; w *= w;   // ^8: keep the correction out of the knee to preserve anti-aliasing
    y += w * 0.5 * du;
    c.xPrev = u;
    c.fPrev = F;
    }
    y *= makeup;

    if (model == DriveModel::Tape)
    {
        // high-level HF saturation: the louder the tape is driven, the more top it loses
        c.tapeEnv = std::max (std::abs (u), c.tapeEnv * tapeEnvRel);
        const double sat = std::clamp ((c.tapeEnv - 0.7) * 0.4, 0.0, 0.35);
        const double a = driveT * (tapeLpBase + (1.0 - tapeLpBase) * sat);   // more smoothing when hot, none at 0 drive
        c.tapeLp += (1.0 - a) * (y - c.tapeLp);
        y = c.tapeLp;
    }

    for (int k = 0; k < postEq.num; ++k)
        y = c.post[(size_t) k].process (y, postEq.s[(size_t) k]);

    // DC blocker (asymmetric curves generate DC)
    const double dc = y - c.dcX + dcR * c.dcY;
    c.dcX = y;
    c.dcY = dc;
    return dc;
}

void ConsoleDrive::process (float* L, float* R, int n) noexcept
{
    if (driveDB <= 0.001f && curDriveDB <= 0.001)
    {
        if (curDriveDB != 0.0) { curDriveDB = 0.0; reset(); }
        return;
    }

    const double k = 1.0 - std::exp (-(double) n / (fs * 0.03));
    curDriveDB += ((double) driveDB - curDriveDB) * k;
    if (std::abs (curDriveDB - driveDB) < 0.01) curDriveDB = driveDB;

    if (std::abs (curDriveDB - designedDrive) > 0.05 || designedModel != model)
        design();

    gainIn = std::pow (10.0, curDriveDB / 20.0);
    if (model == DriveModel::SSL)
    {
        gainIn = std::pow (10.0, kSpikeG * curDriveDB / 20.0);
        sslM   = kSpikeK  * std::pow (10.0, kSpikeA * curDriveDB / 20.0);
        sslMo  = kSpikeKo * std::pow (10.0, kSpikeB * curDriveDB / 20.0);
    }
    if (! compensate)
        // input-gain behaviour, same level rise for every desk: +0.53 dB per drive dB (as measured on NLS)
        makeup = (model == DriveModel::SSL) ? 1.0 : std::pow (10.0, -0.47 * curDriveDB / 20.0);
    else
    {
        // level-matched at every input level: the fundamental gain of the curve is measured for
        // a sine at 24 levels (-42..+4 dBFS) and the inverse is applied from a peak envelope,
        // so every desk stays at unity level (only the harmonics differ)
        if (std::abs (curDriveDB - tableDrive) > 0.05 || tableModel != model)
        {
            for (int t = 0; t < kTableN; ++t)
            {
                const double a = std::pow (10.0, (kTableLo + 2.0 * t) / 20.0);
                double re = 0.0, im = 0.0;
                for (int j = 0; j < 64; ++j)
                {
                    const double ph = 2.0 * kPi * (j + 0.5) / 64.0;
                    const double y = shape (gainIn * a * std::sin (ph));
                    re += y * std::sin (ph); im += y * std::cos (ph);
                }
                const double fund = std::sqrt (re * re + im * im) / 32.0;
                makeupTable[(size_t) t] = fund > 1.0e-12 ? a / fund : 1.0;
            }
            tableDrive = curDriveDB;
            tableModel = model;
        }
        double peak = 0.0;
        for (int i = 0; i < n; ++i) peak = std::max (peak, (double) std::max (std::abs (L[i]), std::abs (R[i])));
        const double rel = std::exp (-(double) n / (fs * 0.25));
        env = std::max (peak, env * rel);
        const double pos = std::clamp ((20.0 * std::log10 (std::max (env, 1.0e-6)) - kTableLo) / 2.0, 0.0, (double) (kTableN - 1));
        const int i0 = std::min ((int) pos, kTableN - 2);
        makeupTarget = makeupTable[(size_t) i0] + (makeupTable[(size_t) i0 + 1] - makeupTable[(size_t) i0]) * (pos - i0);
    }
    const double wet = mix, dry = 1.0 - mix;
    const double m0 = compensate ? makeup : makeup, m1 = compensate ? makeupTarget : makeup;

    for (int i = 0; i < n; ++i)
    {
        makeup = m0 + (m1 - m0) * (double) (i + 1) / (double) n;   // ramp: no zipper noise
        const double l = L[i], r = R[i];
        L[i] = (float) (dry * l + wet * processSample (l, ch[0]));
        R[i] = (float) (dry * r + wet * processSample (r, ch[1]));
    }

    for (auto& c : ch)
        if (! std::isfinite (c.dcY) || ! std::isfinite (c.fPrev))
            reset();
}
} // namespace sq
