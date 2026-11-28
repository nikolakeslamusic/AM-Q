#pragma once

#include <array>
#include <complex>
#include <cmath>
#include "FilterTypes.h"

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
