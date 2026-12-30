#pragma once

#include <array>
#include <complex>
#include <cmath>
#include "FilterTypes.h"
#include "Stereo.h"

namespace sq
{
struct BiquadCoeffs
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    std::complex<double> response (double w) const noexcept
    {
        const std::complex<double> z1 = std::polar (1.0, -w);
        const std::complex<double> z2 = z1 * z1;
        return (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
    }
};

struct BiquadState
{
    double z1 = 0.0, z2 = 0.0;

    inline double process (double x, const BiquadCoeffs& c) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }

    void reset() noexcept { z1 = z2 = 0.0; }
};

/** The same transfer function as a state-variable filter: its states do not depend on the
    coefficients, so fast parameter changes stay free of bursts. */
struct SvfCoeffs
{
    double a1 = 0.0, a2 = 0.0, a3 = 0.0, m0 = 1.0, m1 = 0.0, m2 = 0.0;

    SvfCoeffs() = default;
    explicit SvfCoeffs (const BiquadCoeffs& c) noexcept
    {
        const double lo = 1.0 + c.a1 + c.a2, hi = 1.0 - c.a1 + c.a2;
        const double g = std::sqrt (lo / hi), k = 2.0 * (1.0 - c.a2) / (g * hi);
        const double hp = (c.b0 - c.b1 + c.b2) / hi, bp = 2.0 * (c.b0 - c.b2) / (g * hi), lp = (c.b0 + c.b1 + c.b2) / lo;
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
        m0 = hp; m1 = bp - k * hp; m2 = lp - hp;
    }
};

struct SvfState     // two channels side by side
{
    Stereo z1 = 0.0, z2 = 0.0;

    /** Two samples are worked out at once from the same old state (the recursion written out one step further),
        so the processor does not have to wait for the previous sample. */
    void process (Stereo* s, int n, const SvfCoeffs& c) noexcept
    {
        // z' = A z + b x,  y = p z + d x
        const double a11 = 2.0 * c.a1 - 1.0, a12 = -2.0 * c.a2, a21 = 2.0 * c.a2, a22 = 1.0 - 2.0 * c.a3;
        const double b1 = 2.0 * c.a2, b2 = 2.0 * c.a3;
        const double p1 = c.m1 * c.a1 + c.m2 * c.a2, p2 = c.m2 * (1.0 - c.a3) - c.m1 * c.a2;
        const Stereo d = c.m0 + c.m1 * c.a2 + c.m2 * c.a3;
        const Stereo B1 = b1, B2 = b2, P1 = p1, P2 = p2;
        const Stereo A11 = a11 * a11 + a12 * a21, A12 = a12 * (a11 + a22), A21 = a21 * (a11 + a22), A22 = a22 * a22 + a12 * a21;
        const Stereo c1 = a11 * b1 + a12 * b2, c2 = a21 * b1 + a22 * b2;
        const Stereo q1 = p1 * a11 + p2 * a21, q2 = p1 * a12 + p2 * a22, e = p1 * b1 + p2 * b2;

        Stereo u = z1, w = z2;
        int i = 0;
        for (; i + 2 <= n; i += 2)
        {
            const Stereo x0 = s[i], x1 = s[i + 1], u0 = u, w0 = w;
            s[i]     = d * x0 + (P1 * u0 + P2 * w0);
            s[i + 1] = (d * x1 + e * x0) + (q1 * u0 + q2 * w0);
            u = (B1 * x1 + c1 * x0) + A12 * w0 + A11 * u0;
            w = (B2 * x1 + c2 * x0) + A21 * u0 + A22 * w0;
        }
        if (i < n)
        {
            const Stereo x = s[i], u0 = u, w0 = w;
            s[i] = d * x + P1 * u0 + P2 * w0;
            u = B1 * x + Stereo (a11) * u0 + Stereo (a12) * w0;
            w = B2 * x + Stereo (a21) * u0 + Stereo (a22) * w0;
        }
        z1 = u;
        z2 = w;
    }
};

constexpr int kMaxSections = 16;

struct SectionSet
{
    int num = 0;
    std::array<BiquadCoeffs, kMaxSections> s {};

    void add (const BiquadCoeffs& c) noexcept
    {
        if (num < kMaxSections)
            s[(size_t) num++] = c;
    }

    std::complex<double> response (double w) const noexcept
    {
        std::complex<double> h (1.0, 0.0);
        for (int i = 0; i < num; ++i)
            h *= s[(size_t) i].response (w);
        return h;
    }

    double magnitude (double freqHz, double fs) const noexcept
    {
        return std::abs (response (2.0 * kPi * freqHz / fs));
    }
};
} // namespace sq
