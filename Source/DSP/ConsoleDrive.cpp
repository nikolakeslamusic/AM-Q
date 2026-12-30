#include "ConsoleDrive.h"
#include "DeskTables.h"
#include <algorithm>
#include <cmath>

namespace sq
{
namespace
{
    constexpr double kPiD = 3.14159265358979323846;
    constexpr int kSub = 16;   // samples between two filter updates while the drive moves

    // overload: detector and lift time constants; Abbey's slow low-pass: corners (Hz) and 1/Q
    constexpr double detectTime = 0.0435, liftTime = 0.049, weightTime = 0.12;
    constexpr double lagRate[] { 2.643, 4.891 }, lagDamp[] { 1.0 / 0.543, 1.0 / 0.7 };

    // British E never gets louder than this (reached at Drive 11.65)
    constexpr double britishCeiling = 2.073;

    constexpr int kMaxStep = kSub << 4;   // the same at the highest oversampling

   #if defined (__clang__)
    inline Stereo lower (Stereo a, Stereo b) noexcept  { return __builtin_elementwise_min (a, b); }
    inline Stereo higher (Stereo a, Stereo b) noexcept { return __builtin_elementwise_max (a, b); }
    inline Stereo size (Stereo a) noexcept             { return __builtin_elementwise_abs (a); }
   #else
    inline Stereo lower (Stereo a, Stereo b) noexcept  { a[0] = std::min (a[0], b[0]); a[1] = std::min (a[1], b[1]); return a; }
    inline Stereo higher (Stereo a, Stereo b) noexcept { a[0] = std::max (a[0], b[0]); a[1] = std::max (a[1], b[1]); return a; }
    inline Stereo size (Stereo a) noexcept             { a[0] = std::abs (a[0]); a[1] = std::abs (a[1]); return a; }
   #endif

    double lerp (double a, double b, double t) noexcept { return a + (b - a) * t; }

    // in-between filter coefficient: geometric, so poles and zeros that cancel keep moving together
    double between (double a, double b, double t) noexcept { return a * b > 0.0 ? a * std::pow (b / a, t) : lerp (a, b, t); }
}

// ------------------------------------------------------------------ filter
void ConsoleDrive::Filter::design (int c, const double* s, double rate) noexcept
{
    // bilinear transform; the wide top-end sections are matched at 14 kHz, the others at 0 Hz
    constexpr double fm = 14000.0;
    const double k = s[3] > 4.0e6 ? fm / std::tan (kPiD * fm / rate) : rate / kPiD;
    const double kk = k * k, d = 1.0 / (kk + s[2] * k + s[3]);
    b0[c] = (kk + s[0] * k + s[1]) * d;
    b1[c] = 2.0 * (s[1] - kk) * d;
    b2[c] = (kk - s[0] * k + s[1]) * d;
    a1[c] = 2.0 * (s[3] - kk) * d;
    a2[c] = (kk - s[2] * k + s[3]) * d;
}

// ------------------------------------------------------------------ without oversampling
struct Fit { double b0, b1, b2, a1, a2; };

static double analogLevel (const double* s, double hz) noexcept     // |H|^2 of a table section
{
    const double h = hz * hz, n = s[1] - h, m = s[3] - h;
    return (n * n + s[0] * s[0] * h) / (m * m + s[2] * s[2] * h);
}

/** Best biquad at the project's own sample rate for a table section: many sections reach past half the sample rate,
    where a transform would bend them. Tries a number of poles and zeros, keeps the one closest in level, above all up to 20 kHz. */
static Fit fitSection (const double* s, double rate) noexcept
{
    constexpr double pi = kPiD;
    constexpr int points = 14, all = 18;     // up to 20 kHz, and the rest above it
    double x[all], y[all], want[all];     // sin^2 (w / 2) and what follows from it
    const double top = std::min (20000.0, 0.455 * rate);
    for (int i = 0; i < all; ++i)
    {
        const double hz = i < points ? top * (0.03 + 0.97 * i / (points - 1.0)) : top + (0.495 * rate - top) * (i - points + 1.0) / (all - points);
        x[i] = std::pow (std::sin (pi * hz / rate), 2.0);
        y[i] = 4.0 * x[i] * (1.0 - x[i]);
        want[i] = analogLevel (s, hz);
    }
    const double above = rate > 60000.0 ? 0.05 : 0.1;     // how much the part above 20 kHz counts
    Fit best {};
    double bestError = 1.0e30;
    auto consider = [&] (const Fit& f)
    {
        const double n0 = std::pow (f.b0 + f.b1 + f.b2, 2.0), n1 = std::pow (f.b0 - f.b1 + f.b2, 2.0), n2 = -4.0 * f.b0 * f.b2;
        const double d0 = std::pow (1.0 + f.a1 + f.a2, 2.0),  d1 = std::pow (1.0 - f.a1 + f.a2, 2.0),  d2 = -4.0 * f.a2;
        double worst = 0.0;
        for (int i = 0; i < all && worst < bestError; ++i)
            worst = std::max (worst, (i < points ? 1.0 : above) * std::abs (std::log ((n0 * (1.0 - x[i]) + n1 * x[i] + n2 * y[i]) / ((d0 * (1.0 - x[i]) + d1 * x[i] + d2 * y[i]) * want[i]))));
        if (worst < bestError) { bestError = worst; best = f; }
    };
    auto bilinear = [&] (double fm)
    {
        const double k = fm / std::tan (pi * fm / rate), kk = k * k, d = 1.0 / (kk + s[2] * k + s[3]);
        consider ({ (kk + s[0] * k + s[1]) * d, 2.0 * (s[1] - kk) * d, (kk - s[0] * k + s[1]) * d, 2.0 * (s[3] - kk) * d, (kk - s[2] * k + s[3]) * d });
    };
    // given poles; the zeros give the right level at 0 Hz and at two points above
    auto matched = [&] (double p1, double p2)
    {
        const double d0 = std::pow (1.0 + p1 + p2, 2.0), d1 = std::pow (1.0 - p1 + p2, 2.0), d2 = -4.0 * p2, n0 = d0 * analogLevel (s, 0.0);
        auto need = [&] (int i) { return want[i] * (d0 * (1.0 - x[i]) + d1 * x[i] + d2 * y[i]) - n0 * (1.0 - x[i]); };
        for (int i : { 5, 9, 12 })
            for (int j : { 12, 13, 14, 15, 16, 17 })
            {
                if (j <= i) continue;
                const double ri = need (i), rj = need (j), det = x[i] * y[j] - x[j] * y[i];
                const double n1 = (ri * y[j] - rj * y[i]) / det, n2 = (x[i] * rj - x[j] * ri) / det;
                if (n1 < 0.0) continue;
                const double r0 = std::sqrt (n0), r1 = std::sqrt (n1), sum = 0.5 * (r0 + r1), under = sum * sum + n2;
                if (under < 0.0) continue;
                const double b0 = 0.5 * (sum + std::sqrt (under));
                if (b0 > 1.0e-9) consider ({ b0, 0.5 * (r0 - r1), -n2 / (4.0 * b0), p1, p2 });
            }
    };
    for (double fm : { 20.0, 5000.0, 10000.0, 14000.0, 18000.0 }) bilinear (std::min (fm, 0.45 * rate));
    const double t = 2.0 * pi / rate, half = 0.5 * s[2], root = half * half - s[3], e = std::exp (-half * t), w = std::sqrt (std::abs (root)) * t;
    if (root >= 0.0 || w < 0.97 * pi) matched (-2.0 * e * (root < 0.0 ? std::cos (w) : std::cosh (w)), e * e);
    if (std::sqrt (s[3]) > 0.3 * rate)     // poles near or above half the sample rate: the best ones that exist here
        for (double angle : { 0.8, 0.9, 1.0 })
            for (double r = 0.0; r < 0.96; r += angle == 1.0 ? 0.05 : 0.1) matched (-2.0 * r * std::cos (angle * pi), r * r);
    return best;
}

static bool reachesHigh (const double* s) noexcept { return std::max (s[1], s[3]) > 4.0e6; }

struct ConsoleDrive::BaseRate
{
    double rate = 0.0;
    Fit fit[3][2][13][27] {};     // desk, channel, drive step, section in the order of design()

    void prepare (double fs) noexcept
    {
        if (rate == fs) return;
        rate = fs;
        for (int m = 0; m < 3; ++m)
            for (int c = 0; c < 2; ++c)
                for (int d = 0; d < 13; ++d)
                {
                    int at = 0;
                    auto all = [&] (const auto& sections)
                    {
                        for (const auto& s : sections)
                        {
                            if (s[3] > 0.0 && reachesHigh (s)) fit[m][c][d][at] = fitSection (s, fs);
                            ++at;
                        }
                    };
                    const auto& p = desk::tables[m][c][d];
                    all (p.tone); all (p.voice); all (p.post); all (p.out); all (p.last);
                    if (m == (int) DriveModel::Abbey && fs > 80000.0) all (desk::highRate[fs > 92000.0 ? 1 : 0][c][d]);
                }
    }
};

ConsoleDrive::ConsoleDrive() = default;
ConsoleDrive::~ConsoleDrive() = default;

/** K filters in series over a whole block. Two samples are worked out at once from the same old state (the biquad's
    recursion written out one step further), so the processor does not have to wait for the previous sample. */
template <int K>
void ConsoleDrive::runGroup (Filter* f, Stereo* s, int n) noexcept
{
    struct Step { Stereo b0, e1, e2, d1, g1, g2, h1, a1, a2; } q[K];
    Stereo z1[K], z2[K];
    for (int k = 0; k < K; ++k)
    {
        const Stereo none = 0.0, a1 = none - f[k].a1, a2 = none - f[k].a2;
        const Stereo e1 = f[k].b1 + a1 * f[k].b0, e2 = f[k].b2 + a2 * f[k].b0;
        q[k] = { f[k].b0, e1, e2, e2 + a1 * e1, a1 * a1 + a2, a2 * e1, a2 * a1, a1, a2 };
        z1[k] = f[k].z1;
        z2[k] = f[k].z2;
    }
    int i = 0;
    for (; i + 2 <= n; i += 2)
    {
        Stereo x0 = s[i], x1 = s[i + 1];
        for (int k = 0; k < K; ++k)
        {
            const auto& c = q[k];
            const Stereo u = z1[k], w = z2[k];
            const Stereo y0 = c.b0 * x0 + u, y1 = (c.b0 * x1 + c.e1 * x0 + w) + c.a1 * u;
            z1[k] = (c.e1 * x1 + c.d1 * x0) + c.a1 * w + c.g1 * u;
            z2[k] = (c.e2 * x1 + c.g2 * x0) + c.a2 * w + c.h1 * u;
            x0 = y0;
            x1 = y1;
        }
        s[i] = x0;
        s[i + 1] = x1;
    }
    for (; i < n; ++i)
        for (int k = 0; k < K; ++k)
        {
            const Stereo x = s[i], u = z1[k];
            s[i] = q[k].b0 * x + u;
            z1[k] = q[k].e1 * x + q[k].a1 * u + z2[k];
            z2[k] = q[k].e2 * x + q[k].a2 * u;
        }
    for (int k = 0; k < K; ++k) { f[k].z1 = z1[k]; f[k].z2 = z2[k]; }
}

void ConsoleDrive::run (Filter* f, int count, Stereo* s, int n) noexcept
{
    if (count == 5)      { runGroup<5> (f, s, n); return; }
    for (; count > 4; count -= 4, f += 4) runGroup<4> (f, s, n);
    if (count == 4)      runGroup<4> (f, s, n);
    else if (count == 3) runGroup<3> (f, s, n);
    else if (count == 2) runGroup<2> (f, s, n);
    else if (count == 1) runGroup<1> (f, s, n);
}

// ------------------------------------------------------------------ setup
int ConsoleDrive::stagesFor (int quality) const noexcept
{
    if (quality >= 3) return 0;
    const int s = std::max (quality, 0) + 2;
    return std::max (fs > 150000.0 ? 0 : 1, s - (fs > 150000.0 ? 2 : fs > 80000.0 ? 1 : 0));
}

void ConsoleDrive::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate;
    buffer.setSize (2, maxBlock);
    if (baseRate == nullptr) baseRate = std::make_unique<BaseRate>();
    if (fs < 150000.0) baseRate->prepare (fs);
    for (int i = 0; i < (int) oversamplers.size(); ++i)
    {
        auto os = std::make_unique<Oversampler>();
        for (int s = 0; s < i; ++s)
        {
            // first stage linear phase (the audible top end keeps its phase, as in the reference), the others are far above it
            if (s <= 1) os->addLinearPhaseStage (s == 0 ? 0.06f : 0.25f, -95.0f);
            else        os->addMinimumPhaseStage (0.12f, -100.0f);
        }
        os->prepare (maxBlock);
        oversamplers[(size_t) i] = std::move (os);
    }
    wantedStages = 0;
    fade = 0.0;
    activate();
}

void ConsoleDrive::activate()
{
    model = wantedModel;
    stages = wantedStages;
    osFs = fs * (double) (1 << stages);
    curDrive = driveDB;
    curMix = mix;
    curTrim = trim;
    designedDrive = -1.0;
    warm = 0;
    reset();
}

void ConsoleDrive::reset()
{
    auto clear = [] (Filter& f) { f.z1 = 0.0; f.z2 = 0.0; };
    for (auto& f : tone)  clear (f);
    for (auto& f : voice) clear (f);
    for (auto& f : post)  clear (f);
    for (auto& f : out)   clear (f);
    for (auto& f : last)  clear (f);
    for (auto& f : high96) clear (f);
    lag[0] = lag[1] = lagV[0] = lagV[1] = 0.0;
    for (int k = 0; k < 3; ++k) low[k] = high[k] = 0.0;
    env1 = env2 = excess = bandLow = bandHigh = bandPower = fullPower = overload = 0.0;
    tick = 0;
    if (auto& os = oversamplers[(size_t) stages])
    {
        os->reset();
        const double latency = stages == 0 ? 0.0 : os->getLatencyInSamples();
        const double pad = (std::ceil (latency) - latency) * (double) (1 << stages);
        padSamples = std::max (0, (int) (pad - 0.5));
        const double fraction = pad - padSamples;
        padCoef = (1.0 - fraction) / (1.0 + fraction);
    }
    padPos = 0;
    padIn = padOut = 0.0;
    for (auto& p : padLine) p = 0.0;
}

void ConsoleDrive::setParameters (DriveModel m, bool on, float dDB, float tDB, float mx, int quality)
{
    wantedModel = m;
    wantedStages = stagesFor (quality);
    enabled = on;
    driveDB = std::clamp ((double) dDB, 0.0, 12.0);
    trim = std::pow (10.0, 0.05 * std::clamp ((double) tDB, -12.0, 12.0));
    mix = std::clamp ((double) mx, 0.0, 1.0);
    if (isIdle() && enabled && (model != wantedModel || stages != wantedStages))
        activate();
}

int ConsoleDrive::getLatencySamples() const noexcept
{
    if (! enabled && isIdle()) return 0;
    return stages == 0 ? 0 : (int) std::ceil (oversamplers[(size_t) stages]->getLatencyInSamples());
}

void ConsoleDrive::design()
{
    const int i = std::min ((int) curDrive, 11);
    const double t = curDrive - i;
    const auto& desk = desk::tables[(int) model];

    for (int c = 0; c < 2; ++c)
    {
        const auto& a = desk[c][i];
        const auto& b = desk[c][i + 1];
        auto set = [&] (Filter& f, const double* p, const double* q)
        {
            double s[4];
            for (int k = 0; k < 4; ++k) s[k] = between (p[k], q[k], t);
            f.design (c, s, osFs);
        };
        int first = 0;     // number of the group's first section in the fitted table
        auto setAll = [&] (auto& filters, const auto& p, const auto& q)
        {
            int used = 0;
            for (; used < (int) filters.size() && p[used][3] > 0.0; ++used)
            {
                auto& f = filters[(size_t) used];
                if (stages == 0 && fs < 150000.0 && reachesHigh (p[used]) && reachesHigh (q[used]))
                {
                    const auto& u = baseRate->fit[(int) model][c][i][first + used];
                    const auto& w = baseRate->fit[(int) model][c][i + 1][first + used];
                    f.b0[c] = lerp (u.b0, w.b0, t);  f.b1[c] = lerp (u.b1, w.b1, t);  f.b2[c] = lerp (u.b2, w.b2, t);
                    f.a1[c] = lerp (u.a1, w.a1, t);  f.a2[c] = lerp (u.a2, w.a2, t);
                }
                else set (f, p[used], q[used]);
            }
            first += (int) filters.size();
            return used;
        };
        numTone  = setAll (tone,  a.tone,  b.tone);
        numVoice = setAll (voice, a.voice, b.voice);
        numPost  = setAll (post,  a.post,  b.post);
        numOut   = setAll (out,   a.out,   b.out);
        numLast  = setAll (last,  a.last,  b.last);
        numHigh  = 0;
        if (model == DriveModel::Abbey && fs > 80000.0)
        {
            const auto& extra = desk::highRate[fs > 92000.0 ? 1 : 0][c];
            numHigh = setAll (high96, extra[i], extra[i + 1]);
        }

        auto level = [t] (double p, double q) { return p * std::pow (q / p, t); };   // dB-linear, like the reference
        gain[c]      = level (a.gain, b.gain);
        voiceGain[c] = level (a.voiceGain, b.voiceGain);
        even[c]      = level (a.even, b.even);
        odd[c]       = level (a.odd, b.odd);
        linear[c]    = between (a.linear, b.linear, t);
        outGain[c]   = level (a.outGain, b.outGain);
        clipPos[c]   = level (a.clipPos, b.clipPos);
        clipNeg[c]   = level (a.clipNeg, b.clipNeg);
        if (model == DriveModel::British) clipNeg[c] = std::min (clipNeg[c], britishCeiling / outGain[c]);
        evenLift[c]   = lerp (a.evenLift, b.evenLift, t);
        oddLift[c]    = lerp (a.oddLift, b.oddLift, t);
        linearLift[c] = lerp (a.linearLift, b.linearLift, t);
        outLift[c]    = lerp (a.outLift, b.outLift, t);
        if (model != DriveModel::ClassA)
        {
            auto onePole = [&] (double p, double q) { return 1.0 - std::exp (-2.0 * kPiD * level (p, q) / osFs); };
            weightLow[c]   = onePole (a.weightLow, b.weightLow);
            weightHigh[c]  = onePole (a.weightHigh, b.weightHigh);
        }
        if (model == DriveModel::Abbey) bias[c] = level (a.bias, b.bias);
        if (model == DriveModel::British)
        {
            liftKnee[c]    = level (a.liftKnee, b.liftKnee);
            liftPower[c]   = lerp (a.liftPower, b.liftPower, t);
            detectHigh[c]  = 1.0 - std::exp (-2.0 * kPiD * level (a.detectHigh, b.detectHigh) / osFs);
            detectScale[c] = 1.0 / std::sqrt (clipPos[c] * clipNeg[c]);
        }
    }

    if (model != DriveModel::ClassA)
    {
        detectCoef = 1.0 - std::exp (-1.0 / (detectTime * osFs));
        liftCoef = 1.0 - std::exp (-1.0 / (liftTime * osFs));
        for (int k = 0; k < 2; ++k) lagCoef[k] = 2.0 * kPiD * lagRate[k] / osFs;
        weightCoef = 1.0 - std::exp (-1.0 / (weightTime * osFs));
    }
    designedDrive = curDrive;
}

// ------------------------------------------------------------------ audio
template <DriveModel desk>
void ConsoleDrive::render (Stereo* s, int n) noexcept
{
    constexpr bool classA = desk == DriveModel::ClassA, abbey = desk == DriveModel::Abbey, british = ! classA && ! abbey;
    Stereo y[kMaxStep], v[kMaxStep], push[kMaxStep];   // push: what the overload detector sends to the curve

    for (int i = 0; i < n; ++i) y[i] = s[i] * gain;
    run (tone.data(), numTone, y, n);

    const Stereo top = clipPos, bottom = Stereo (0.0) - clipNeg;
    if constexpr (classA)
        for (int i = 0; i < n; ++i) y[i] = lower (higher (y[i], bottom), top);
    else if constexpr (abbey)
    {
        // what the clipper cuts off reaches the saturation curve through a slow low-pass and pushes it off centre
        // (less so when the signal sits outside the middle of the spectrum)
        const Stereo cl = weightLow, ch = weightHigh, cw = weightCoef;
        Stereo l0 = low[0], l1 = low[1], l2 = low[2], h0 = high[0], h1 = high[1], h2 = high[2], bp = bandPower, fp = fullPower, o = overload;
        const Stereo k0 = lagCoef[0], k1 = lagCoef[1], d0 = 1.0 - lagDamp[0] * lagCoef[0], d1 = 1.0 - lagDamp[1] * lagCoef[1];
        Stereo g0 = lag[0], g1 = lag[1], v0 = lagV[0], v1 = lagV[1];
        for (int i = 0; i < n; ++i)
        {
            const Stereo z = lower (higher (y[i], bottom), top);
            l0 += (z - l0) * cl;   h0 += (z - l0 - h0) * ch;
            l1 += (h0 - l1) * cl;  h1 += (h0 - l1 - h1) * ch;
            l2 += (h1 - l2) * cl;  h2 += (h1 - l2 - h2) * ch;
            bp += (h2 * h2 - bp) * cw;
            fp += (z * z - fp) * cw;
            if (tick == 0)
                for (int c = 0; c < 2; ++c) o[c] = std::cbrt (std::sqrt (bp[c] / (fp[c] + 1.0e-20)));
            tick = (tick + 1) & 15;

            v0 = (v0 * d0 + (z - y[i]) * o * k0) - g0 * k0;
            g0 += v0 * k0;
            v1 = (v1 * d1 + g0 * k1) - g1 * k1;
            g1 += v1 * k1;
            push[i] = g1;
            y[i] = z;
        }
        low[0] = l0; low[1] = l1; low[2] = l2; high[0] = h0; high[1] = h1; high[2] = h2; bandPower = bp; fullPower = fp; overload = o;
        lag[0] = g0; lag[1] = g1; lagV[0] = v0; lagV[1] = v1;
    }
    else
    {
        // overload detector: what the clipper cuts off, weighted by where the signal sits in the spectrum
        const Stereo cl = weightLow, ch = weightHigh, cd = detectHigh, k = detectCoef, kl = liftCoef;
        Stereo bl = bandLow, bh = bandHigh, bp = bandPower, fp = fullPower, ex = excess, e1 = env1, e2 = env2, o = overload;
        for (int i = 0; i < n; ++i)
        {
            const Stereo z = lower (higher (y[i], bottom), top);
            bl += (z - bl) * cl;
            bh += (z - bl - bh) * ch;
            bp += (bh * bh - bp) * k;
            fp += (z * z - fp) * k;
            ex += (y[i] - z - ex) * cd;
            e1 += (size (ex) * detectScale - e1) * k;
            if (tick == 0)
                for (int c = 0; c < 2; ++c)
                {
                    const double e = e1[c] > 1.0e-7 ? std::pow (e1[c], liftPower[c]) : 0.0;
                    o[c] = e / (e + liftKnee[c]) * std::sqrt (bp[c] / (fp[c] + 1.0e-20));
                }
            tick = (tick + 1) & 15;
            e2 += (o - e2) * kl;
            push[i] = e2;
            y[i] = z;
        }
        bandLow = bl; bandHigh = bh; bandPower = bp; fullPower = fp; excess = ex; env1 = e1; env2 = e2; overload = o;
    }

    const Stereo one = 1.0;
    for (int i = 0; i < n; ++i) v[i] = (classA ? s[i] : y[i]) * voiceGain;
    run (voice.data(), numVoice, v, n);
    for (int i = 0; i < n; ++i)
    {
        Stereo x = v[i], e = even, o = odd, l = linear;
        if constexpr (abbey) x += bias * push[i];
        if constexpr (british)
        {
            e = e * (one + evenLift * push[i]);
            o = o * (one + oddLift * push[i]);
            l += linearLift * push[i];
        }
        const Stereo a = size (x);
        v[i] = a / (one + a) * (e * a + o * x) + l * x;
    }
    run (post.data(), numPost, v, n);

    run (out.data(), numOut, y, n);
    if constexpr (abbey) run (high96.data(), numHigh, y, n);
    for (int i = 0; i < n; ++i)
    {
        Stereo g = outGain;
        if constexpr (british) g = g * (one + outLift * push[i]);
        y[i] = y[i] * g + v[i];
    }
    if constexpr (abbey) run (last.data(), numLast, y, n);

    const Stereo wet = curMix;
    for (int i = 0; i < n; ++i) s[i] += wet * (y[i] - s[i]);
}

void ConsoleDrive::processCore (Stereo* s, int n) noexcept
{
    const int step = kSub << stages;
    const double k = 1.0 - std::exp (-(double) kSub / (fs * 0.02));
    for (int off = 0; off < n; off += step)
    {
        const int len = std::min (step, n - off);
        curDrive += (driveDB - curDrive) * k;
        if (std::abs (curDrive - driveDB) < 0.002) curDrive = driveDB;
        curMix += (mix - curMix) * k;
        if (std::abs (curMix - mix) < 0.0005) curMix = mix;
        if (curDrive != designedDrive) design();

        if (model == DriveModel::British)       render<DriveModel::British>  (s + off, len);
        else if (model == DriveModel::ClassA) render<DriveModel::ClassA> (s + off, len);
        else                                render<DriveModel::Abbey>  (s + off, len);
    }
}

void ConsoleDrive::process (float* L, float* R, int n) noexcept
{
    const bool pending = model != wantedModel || stages != wantedStages;
    const double target = enabled && ! pending ? 1.0 : 0.0;
    peak[0] = peak[1] = 0.0f;
    if (isIdle() && target <= 0.0)
    {
        warm = 0;
        return;
    }

    double* d[2] = { buffer.getWritePointer (0), buffer.getWritePointer (1) };
    for (int i = 0; i < n; ++i) { d[0][i] = L[i]; d[1][i] = R[i]; }

    auto& os = *oversamplers[(size_t) stages];
    Stereo* up = os.processUp (d[0], d[1], n);
    const int count = n << stages;
    processCore (up, count);

    // pad the latency to whole samples up here, where it leaves the phase of the top end alone
    if (stages > 0)
    {
        const Stereo k = padCoef;
        Stereo in = padIn, out = padOut;
        int pos = padPos;
        for (int i = 0; i < count; ++i)
        {
            padLine[(size_t) pos] = up[i];
            const Stereo x = padLine[(size_t) ((pos - padSamples) & 31)];
            pos = (pos + 1) & 31;
            out = (k * x + in) - k * out;
            in = x;
            up[i] = out;
        }
        padIn = in; padOut = out; padPos = pos;
    }
    os.processDown (d[0], d[1], n);

    const double inc = 1.0 / (fs * 0.015);   // 15 ms fade in / out: no clicks when switching
    const int settle = (int) (fs * 0.01);     // the filters start from zero: let them settle first
    const double glide = 1.0 - std::exp (-1.0 / (fs * 0.02));
    for (int i = 0; i < n; ++i)
    {
        curTrim += (trim - curTrim) * glide;
        if (isIdle())
        {
            if (target <= 0.0) { warm = 0; continue; }
            if (warm < settle) { ++warm; continue; }
        }
        fade = target > fade ? std::min (target, fade + inc) : std::max (target, fade - inc);
        const double g = fade * fade * (3.0 - 2.0 * fade);
        L[i] = (float) (L[i] + g * (d[0][i] * curTrim - L[i]));
        R[i] = (float) (R[i] + g * (d[1][i] * curTrim - R[i]));
        peak[0] = std::max (peak[0], std::abs (L[i]));
        peak[1] = std::max (peak[1], std::abs (R[i]));
    }

    if (n > 0 && ! (std::isfinite (d[0][n - 1]) && std::isfinite (d[1][n - 1])))
        reset();
}
} // namespace sq
