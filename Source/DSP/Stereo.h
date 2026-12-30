#pragma once

namespace sq
{
/** Left and right side by side: the compiler turns each operation into one vector instruction. */
#if defined (__clang__)
using Stereo = double __attribute__ ((ext_vector_type (2)));
#else
struct Stereo
{
    double v[2];
    Stereo() = default;
    Stereo (double a) noexcept : v { a, a } {}
    double& operator[] (int c) noexcept { return v[c]; }
    double operator[] (int c) const noexcept { return v[c]; }
    friend Stereo operator+ (Stereo a, Stereo b) noexcept { a.v[0] += b.v[0]; a.v[1] += b.v[1]; return a; }
    friend Stereo operator- (Stereo a, Stereo b) noexcept { a.v[0] -= b.v[0]; a.v[1] -= b.v[1]; return a; }
    friend Stereo operator* (Stereo a, Stereo b) noexcept { a.v[0] *= b.v[0]; a.v[1] *= b.v[1]; return a; }
    friend Stereo operator/ (Stereo a, Stereo b) noexcept { a.v[0] /= b.v[0]; a.v[1] /= b.v[1]; return a; }
    Stereo& operator+= (Stereo b) noexcept { return *this = *this + b; }
};
#endif
} // namespace sq
