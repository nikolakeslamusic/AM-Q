#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace sq
{
/** 20 log10 (x) for a normal x > 0, exact to a millionth of a dB. */
inline double fastDB (double x) noexcept
{
    std::uint64_t bits;
    std::memcpy (&bits, &x, sizeof (bits));
    // x = m * 2^e with m between sqrt (1/2) and sqrt (2)
    const std::uint64_t shifted = bits - 0x3fe6a09e667f3bcdull;
    const std::int64_t e = (std::int64_t) shifted >> 52;
    bits -= (std::uint64_t) e << 52;
    double m;
    std::memcpy (&m, &bits, sizeof (m));
    const double s = (m - 1.0) / (m + 1.0), s2 = s * s;
    return (double) e * 6.020599913279624
         + s * (17.371779276130074 + s2 * (5.790593092043358 + s2 * (3.474355855226015 + s2 * (2.4816827537328677 + s2 * 1.9301976973477860))));
}

/** The factor for a gain in dB, exact to 1e-9 of itself. */
inline double fastGain (double dB) noexcept
{
    const double x = dB * 0.16609640474436813, n = std::floor (x + 0.5), y = (x - n) * 0.6931471805599453;
    const std::uint64_t bits = (std::uint64_t) ((std::int64_t) n + 1023) << 52;
    double scale;
    std::memcpy (&scale, &bits, sizeof (scale));
    return scale * (1.0 + y * (1.0 + y * (0.5 + y * (1.0 / 6.0 + y * (1.0 / 24.0 + y * (1.0 / 120.0 + y * (1.0 / 720.0 + y * (1.0 / 5040.0 + y * (1.0 / 40320.0)))))))));
}
} // namespace sq
