#include "FilterDesign.h"
#include <algorithm>
#include <array>
#include <complex>

namespace sq
{
namespace
{
    using cd = std::complex<double>;

    /** Analog section H(s) = (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0), s normalised to the band frequency. */
    struct Proto
    {
        double n2, n1, n0, d2, d1, d0;
        double mag2 (double W) const noexcept
        {
            const double W2 = W * W, a = n0 - n2 * W2, b = d0 - d2 * W2;
            return (a * a + n1 * n1 * W2) / (b * b + d1 * d1 * W2);
        }
    };

    BiquadCoeffs bilinear (const Proto& p, double x0)
    {
        const double at = std::min (x0, 0.95), k = 1.0 / std::tan (0.5 * kPi * at), k2 = k * k;
        const double a0 = 1.0 / (p.d2 * k2 + p.d1 * k + p.d0);
        BiquadCoeffs s;
        s.b0 = (p.n2 * k2 + p.n1 * k + p.n0) * a0;  s.b1 = 2.0 * (p.n0 - p.n2 * k2) * a0;  s.b2 = (p.n2 * k2 - p.n1 * k + p.n0) * a0;
        s.a1 = 2.0 * (p.d0 - p.d2 * k2) * a0;       s.a2 = (p.d2 * k2 - p.d1 * k + p.d0) * a0;
        return s;
    }

    /** Every matched section passes through here: should a match ever fail numerically (extreme Q at the
        band edges), the section falls back to the bilinear transform, which is always stable. */
    BiquadCoeffs checked (const BiquadCoeffs& c, const Proto& p, double x0)
    {
        const bool stable = std::abs (c.a2) < 1.0 && 1.0 + c.a2 - std::abs (c.a1) > 1.0e-12;      // false for NaN
        // cuts use the inverse, so sections with damped zeros must be invertible as well
        const bool invertible = p.n0 * p.n1 * p.n2 == 0.0 || (std::abs (c.b2) < std::abs (c.b0) && std::abs (c.b0 + c.b2) - std::abs (c.b1) > 1.0e-12 * std::abs (c.b0));
        if (stable && invertible && std::isfinite (c.b0) && std::isfinite (c.b1) && std::isfinite (c.b2)
            && std::abs (c.b0) + std::abs (c.b1) + std::abs (c.b2) < 1.0e5)
            return c;
        return bilinear (p, x0);
    }

    /**
        Digital biquad whose power response passes through the analog one at a few chosen frequencies
        (no bilinear cramping). With t = sin^2(w/2) both |B|^2 and |A|^2 are linear in the basis
        1-t, t, 4t(1-t), so the match is a small linear system; the coefficients follow by spectral
        factorisation. Frequencies are given relative to Nyquist (x = 1), x0 is the band frequency.
    */
    class Match
    {
    public:
        Match (const Proto& proto, double bandX) : p (proto), x0 (bandX)
        {
            B[0] = p.mag2 (0.0);
            noDC = B[0] == 0.0;
        }

        double H (double x) const { return p.mag2 (x / x0); }

        void at (double x)                    { value (x, H (x)); }
        void value (double x, double h)
        {
            const double s = std::sin (0.5 * kPi * x), t = s * s;
            row (1.0 - t, t, 4.0 * t * (1.0 - t), h, 0.0, 0.0, 0.0, 0.0);
        }
        void slopeAt (double x)
        {
            const double e = 1.0e-5, s = std::sin (0.5 * kPi * x), t = s * s;
            const double dt = 0.5 * kPi * std::sin (kPi * x), dh = (H (x * (1.0 + e)) - H (x * (1.0 - e))) / (2.0 * e * x);
            row (-dt, dt, 4.0 * (1.0 - 2.0 * t) * dt, H (x), 1.0 - t, t, 4.0 * t * (1.0 - t), dh);
        }
        /** Nyquist is matched to h; when that has no real solution, to the smallest larger value that has one. */
        BiquadCoeffs solve (double h, double margin = 1.0e-6)
        {
            if (! trySolve (h))
            {
                double bad = 1.0, good = 0.0;
                for (double r = 1.004; r < 40.0 && good == 0.0; r *= 1.004)
                {
                    if (trySolve (h * r))      good = r;
                    else if (trySolve (h / r)) good = 1.0 / r;
                    else continue;
                    bad = good > 1.0 ? r / 1.004 : 1.004 / r;
                }
                if (good > 0.0)
                {
                    for (int i = 0; i < 22; ++i)
                    {
                        const double mid = 0.5 * (bad + good);
                        (trySolve (h * mid) ? good : bad) = mid;
                    }
                    if (! trySolve (h * good * (good > 1.0 ? 1.0 + margin : 1.0 - margin))) trySolve (h * good);
                }
                else trySolve (h);
            }
            BiquadCoeffs c;
            double a0, a1, a2;
            factor (A, a0, a1, a2);
            factor (B, c.b0, c.b1, c.b2);
            c.b0 /= a0; c.b1 /= a0; c.b2 /= a0; c.a1 = a1 / a0; c.a2 = a2 / a0;
            return checked (c, p, x0);
        }
        /** double zero at DC: |B|^2 = k t^2 = k (t - 4t(1-t)/4) */
        void doubleZero() { double* m = M[n++]; m[0] = 1.0; m[1] = 4.0; m[2] = m[3] = m[4] = 0.0; }

    private:
        const Proto p;
        const double x0;
        bool noDC = false;
        double M[4][5] {}, A[3] { 1.0, 0.0, 0.0 }, B[3] {};
        int n = 0;

        // N - h D = 0  (and its derivative); unknowns B1 B2 A1 A2, A0 = 1
        void row (double f0, double f1, double f2, double h, double g0, double g1, double g2, double dh)
        {
            double* m = M[n++];
            m[0] = f1; m[1] = f2;
            m[2] = -h * f1 - dh * g1;
            m[3] = -h * f2 - dh * g2;
            m[4] = h * f0 + dh * g0 - B[0] * f0;
        }

        bool trySolve (double h)
        {
            double S[4][5], v[4];
            std::copy (&M[0][0], &M[0][0] + 20, &S[0][0]);
            const int keep = n;
            value (1.0, h);
            gauss (v);
            std::copy (&S[0][0], &S[0][0] + 20, &M[0][0]);
            n = keep;
            B[1] = v[0]; B[2] = v[1]; A[1] = v[2]; A[2] = v[3];
            auto real = [] (const double* P)
            {
                if (! (P[1] >= 0.0)) return false;
                const double W = 0.5 * (std::sqrt (P[0]) + std::sqrt (P[1]));
                return W * W + P[2] >= -1.0e-9 * W * W;
            };
            return real (A) && real (B);
        }

        void gauss (double* v)
        {
            for (int i = 0; i < 4; ++i)
            {
                double big = 0.0;
                for (double k : { M[i][0], M[i][1], M[i][2], M[i][3] }) big = std::max (big, std::abs (k));
                for (auto& k : M[i]) k /= big + 1.0e-300;
            }
            for (int i = 0; i < 4; ++i)
            {
                int best = i;
                for (int j = i + 1; j < 4; ++j) if (std::abs (M[j][i]) > std::abs (M[best][i])) best = j;
                if (best != i) for (int k = 0; k < 5; ++k) std::swap (M[i][k], M[best][k]);
                for (int j = i + 1; j < 4; ++j)
                {
                    const double r = M[j][i] / M[i][i];
                    for (int k = i; k < 5; ++k) M[j][k] -= r * M[i][k];
                }
            }
            for (int i = 3; i >= 0; --i)
            {
                v[i] = M[i][4];
                for (int k = i + 1; k < 4; ++k) v[i] -= M[i][k] * v[k];
                v[i] /= M[i][i];
            }
        }

        static void factor (const double* P, double& c0, double& c1, double& c2)
        {
            const double s0 = std::sqrt (std::max (0.0, P[0])), s1 = std::sqrt (std::max (0.0, P[1])), W = 0.5 * (s0 + s1);
            c0 = 0.5 * (W + std::sqrt (std::max (0.0, W * W + P[2])));
            c1 = 0.5 * (s0 - s1);
            c2 = c0 > 1.0e-30 ? -P[2] / (4.0 * c0) : 0.0;
        }
    };

    /** First-order section (n1 s + n0) / (d1 s + d0): W^2 is replaced by a fixed rational function. */
    BiquadCoeffs first (const Proto& p, double x0)
    {
        // measured: zeros 1, -0.585786; poles -0.09104, -0.66716
        static const double z[3] = { 1.0, 0.585786 - 1.0, -0.585786 }, q[3] = { 1.0, 0.09104 + 0.66716, 0.09104 * 0.66716 };
        auto spec = [] (const double* c, double* P)
        {
            const double s = c[0] + c[1] + c[2], d = c[0] - c[1] + c[2];
            P[0] = s * s; P[1] = d * d; P[2] = -4.0 * c[0] * c[2];
        };
        double Z[3], Q[3];
        spec (z, Z); spec (q, Q);
        const double k = Q[1] / Z[1] / (x0 * x0);       // W^2 at Nyquist
        double N[3], D[3];
        for (int i = 0; i < 3; ++i)
        {
            N[i] = p.n1 * p.n1 * k * Z[i] + p.n0 * p.n0 * Q[i];
            D[i] = p.d1 * p.d1 * k * Z[i] + p.d0 * p.d0 * Q[i];
        }
        auto fac = [] (const double* P, double* c)
        {
            const double s0 = std::sqrt (P[0]), s1 = std::sqrt (P[1]), W = 0.5 * (s0 + s1);
            c[0] = 0.5 * (W + std::sqrt (std::max (0.0, W * W + P[2])));
            c[1] = 0.5 * (s0 - s1);
            c[2] = -P[2] / (4.0 * c[0]);
        };
        double b[3], a[3];
        fac (N, b); fac (D, a);
        BiquadCoeffs c;
        c.b0 = b[0] / a[0]; c.b1 = b[1] / a[0]; c.b2 = b[2] / a[0]; c.a1 = a[1] / a[0]; c.a2 = a[2] / a[0];
        return c;
    }

    BiquadCoeffs matchBell (const Proto& p, double x0, double centre, double q, double ny = 0.0)
    {
        const double t = std::clamp ((centre - 0.8) / 0.2, 0.0, 1.0);
        const double L = std::clamp (1.0 - 1.0 / q - 0.25 * t * t * t * t, 0.2, 0.9), c = std::min (centre, 1.0);
        Match m (p, x0);
        m.at (L * c);
        m.at (std::min (0.975, (1.0 - 0.05 * (1.0 - L)) * c));
        m.at (std::min (centre, 0.98));
        return m.solve (m.H (ny > 0.0 ? ny : std::clamp (1.2 * centre, 0.9, 1.0)));
    }

    BiquadCoeffs matchLowPass (const Proto& p, double x0, double q)       // q: 1 = Butterworth
    {
        const double fp = x0 * std::sqrt (std::max (1.0 - 1.0 / (q * q), 0.25));
        Match m (p, x0);
        m.at (std::min (0.5, 0.5 * fp));
        m.at (std::min (0.975, fp));
        m.at (std::min (x0, 0.98));
        return m.solve (m.H (1.0), std::min (0.0014, 0.0007 / (x0 * x0 * x0 * x0 * x0)));
    }

    BiquadCoeffs matchBandPass (const Proto& p, double x0, double band = 0.0)
    {
        const bool split = band > 0.0;
        Match m (p, x0);
        if (split && x0 >= 1.0) x0 = band;               // poles above Nyquist: the band frequency takes over
        const double invQ = p.d1 / std::sqrt (p.d0 * p.d2);
        const double L = split ? std::clamp (1.0 - 0.98 * (invQ - 1.104), 0.5, 0.999) : 0.999;
        m.at (std::min (0.975, L * x0));
        m.at (std::min (0.98, x0));
        m.at (0.01 * std::min (1.0, x0));
        return m.solve (m.H (split ? std::clamp (1.5 * x0, 0.9, 0.99) : std::clamp (1.25 * x0, 0.85, 1.0)));
    }

    BiquadCoeffs matchHighPass (const Proto& p, double x0, double q)
    {
        const double cq = 1.0 / (q * q), c = std::min (1.0, cq), r = std::sqrt (1.0 - c);
        double f1 = x0 / (c + (1.0 - c) * r);
        const double pk = r > 1.0e-6 ? x0 / r : 1.0e6;
        if (f1 > 1.0) f1 = std::max (0.7, 2.0 - f1);
        f1 = std::min ({ f1, 1.0 - 0.3 * c, 0.98 });
        Match m (p, x0);
        m.doubleZero();
        m.at (f1);
        m.at (f1 * std::clamp (0.2 - 0.0257 * (cq - 4.0), 0.02, 0.2));
        double ny = 1.0;
        if (pk < 1.0) { const double e = pk - 0.3; ny = std::max (pk, 0.785 + (e > 0.0 ? e * e / 2.592 : 0.0)); }
        return m.solve (m.H (ny));
    }

    /** Frequencies (relative to Nyquist) of the two extremes of |H|; false when there are none. */
    bool extremes (const Proto& p, double x0, double& x1, double& x2)
    {
        const double A = p.n2 * p.n2, Bq = p.n1 * p.n1 - 2.0 * p.n0 * p.n2, C = p.n0 * p.n0;
        const double D = p.d2 * p.d2, E = p.d1 * p.d1 - 2.0 * p.d0 * p.d2, F = p.d0 * p.d0;
        const double a = A * E - Bq * D, b = 2.0 * (A * F - C * D), c = Bq * F - C * E, disc = b * b - 4.0 * a * c;
        if (! (disc > 0.0) || std::abs (a) < 1.0e-14) return false;
        const double r = std::sqrt (disc);
        double u1 = (-b + r) / (2.0 * a), u2 = (-b - r) / (2.0 * a);
        if (u1 > u2) std::swap (u1, u2);
        if (! (u1 > 0.0)) { x2 = u2 > 0.0 ? x0 * std::sqrt (u2) : 0.0; return false; }   // x2 = u2
        x1 = x0 * std::sqrt (u1); x2 = x0 * std::sqrt (u2);
        return true;
    }

    /** Resonant section with a peak and a dip (shelves, and the split pairs of steep bells). invQ: its 1/Q. */
    BiquadCoeffs matchPeakDip (const Proto& p, double x0, double x1, double x2, double invQ, bool useUpper = true)
    {
        Match m (p, x0);
        const double t = std::clamp ((x2 - 0.8) / 0.2, 0.0, 1.0);
        const double L = std::clamp (1.0 - invQ - 0.25 * t * t * t * t, 0.2, 0.9), near = 1.0 - 0.05 * (1.0 - L);
        x1 = std::min (x1, 0.98);
        if (x2 < 0.95 && useUpper)
        {
            m.at (near * x1); m.at (x1); m.at (std::min (x2, std::max (0.83, 0.9996 + 0.4697 * x1 - 0.4670 * x2)));
            return m.solve (m.H (std::min (1.0, 0.770024 + 0.193364 * x2 * x2)));
        }
        m.at (L * x1); m.at (near * x1); m.at (x1);
        return m.solve (m.H (1.0));
    }

    BiquadCoeffs matchShelf (const Proto& p, double x0, double q, bool tilt)
    {
        double x1 = 0.0, x2 = 0.0;
        if (q > 1.0 && extremes (p, x0, x1, x2))
            return matchPeakDip (p, x0, x1, x2, 1.0 / (std::sqrt (2.0) * std::pow (q, 0.46975)), ! tilt);
        if (! tilt) return matchBell (p, x0, 0.5 * x0, 0.5, 1.0);
        Match m (p, x0);
        m.at (std::min (0.03, 0.05 * x0)); m.at (std::min (0.3, 0.5 * x0)); m.at (std::min (0.6, x0));
        return m.solve (m.H (1.0));
    }

    /** Largest ratio between the digital and the analog |H|^2 below 0.8 Nyquist (notch floors excluded). */
    double deviation (const BiquadCoeffs& c, const Proto& p, double x0)
    {
        const double fp = x0 * std::sqrt (p.d0 / p.d2), fz = p.n2 > 0.0 && p.n0 > 0.0 ? x0 * std::sqrt (p.n0 / p.n2) : fp;
        double worst = 1.0;
        auto test = [&] (double x)
        {
            const double h = p.mag2 (x / x0), s = std::sin (0.5 * kPi * x), t = s * s, u = 4.0 * t * (1.0 - t);
            if (h < 1.0e-4 && x <= 0.8) return;
            const double n0 = c.b0 + c.b1 + c.b2, n1 = c.b0 - c.b1 + c.b2, d0 = 1.0 + c.a1 + c.a2, d1 = 1.0 - c.a1 + c.a2;
            const double g = (n0 * n0 * (1.0 - t) + n1 * n1 * t - 4.0 * c.b0 * c.b2 * u) / (d0 * d0 * (1.0 - t) + d1 * d1 * t - 4.0 * c.a2 * u);
            if (x > 0.8)        // up here only a notch that boosts counts as wrong
            {
                if (! (g < 1.6 * std::max ({ h, p.mag2 (0.0), 1.0 }))) worst = std::max (worst, 2.0 + g);
                else if (p.n0 * p.n1 > 0.0 && ! (1.6 * g > std::min ({ h, p.mag2 (0.0), 1.0 }))) worst = std::max (worst, 2.0 + 1.0 / g);
                return;
            }
            const double r = g / h;
            worst = r > 0.0 ? std::max ({ worst, r, 1.0 / r }) : 1.0e9;     // NaN ends up here as well
        };
        for (double x : { fp, 0.9 * fp, 1.1 * fp, fz, std::sqrt (fp * fz), 0.3 * std::min (fp, fz), 3.0 * std::max (fp, fz), 0.03, 0.1, 0.25, 0.45, 0.6, 0.7, 0.8 })
            if (x <= 0.8) test (x);
        // where the digital section itself resonates
        auto own = [&] (double c0, double c1, double c2)
        {
            const double k = -c1 * (c0 + c2) / (4.0 * c0 * c2);
            if (c0 * c2 > 0.0 && std::abs (k) < 1.0) { const double x = std::acos (k) / kPi; if (x <= 0.97) test (x); }
        };
        if (p.n1 == 0.0 && p.n0 > 0.0)
            for (double x : { 0.86, 0.92, 0.96, 0.985, 1.0 }) test (x);
        own (1.0, c.a1, c.a2);
        own (c.b0, c.b1, c.b2);
        return worst;
    }

    BiquadCoeffs circleNotch (const Proto& p, double x0, double xa, double xb, double hb = -1.0);

    /** A section whose match points turned out badly conditioned is matched again at plainer points. */
    BiquadCoeffs guarded (const BiquadCoeffs& c, const Proto& p, double x0, double trust)
    {
        double best = deviation (c, p, x0);
        if (best < trust) return c;
        BiquadCoeffs r = c;
        const double fp = x0 * std::sqrt (p.d0 / p.d2), fz = p.n2 > 0.0 && p.n0 > 0.0 ? x0 * std::sqrt (p.n0 / p.n2) : fp;
        const double lo = std::min ({ fp, fz, 0.9 }), hi = std::min (std::max (fp, fz), 0.95), mid = std::sqrt (lo * hi);
        if (p.n1 == 0.0 && p.n0 > 0.0)
        {
            const double pairs[][2] = { { 0.5 * lo, 0.8 * lo }, { 0.5 * fp, fp }, { 0.7 * fp, 1.4 * fp }, { 0.5 * lo, 0.5 * (lo + 0.95) }, { lo, 1.0 }, { 0.5 * fp, 1.0 }, { 0.3 * x0, 0.7 * x0 }, { 0.4 * x0, 1.0 } };
            for (const auto& t : pairs)
            {
                if (t[0] >= 0.98 || t[1] > 1.0 || std::abs (t[0] / x0 - 1.0) < 0.02 || std::abs (t[1] / x0 - 1.0) < 0.02) continue;
                const auto n = circleNotch (p, x0, t[0], t[1]);
                const double d = deviation (n, p, x0);
                if (d < best) { best = d; r = n; }
            }
            return r;
        }
        const double pts[][3] = { { lo, mid, hi }, { 0.5 * lo, lo, hi }, { 0.3 * lo, 0.6 * lo, lo }, { 0.5 * lo, mid, std::min (0.95, 1.5 * hi) },
                                  { 0.8 * lo, std::min (0.95, 1.2 * lo), hi }, { 0.1 * lo, lo, std::max (lo + 0.02, 0.6) }, { 0.3 * lo, std::min (lo, 0.5), 0.8 } };
        for (const auto& t : pts)
        {
            if (t[1] - t[0] < 1.0e-6 || t[2] - t[1] < 1.0e-6) continue;
            Match m (p, x0);
            m.at (t[0]); m.at (t[1]); m.at (t[2]);
            const auto n = m.solve (m.H (1.0));
            const double d = deviation (n, p, x0);
            if (d < best) { best = d; r = n; }
        }
        const auto n = bilinear (p, x0);
        return best > 2.0 && deviation (n, p, x0) < best ? n : r;
    }

    // Nyquist target and third match point of a peak-dip section
    constexpr double kUpNear[7] { 0.83239486, -0.12469734, 0.36339092, -0.066502596, -0.080798083, 0.048570102, -5.647427e-05 };
    constexpr double kUpOne[15] { 0.71671, 0.12807, -0.097967, 0.046916, -0.0065533, 0.35285, -0.38528, 0.14436, -0.036678, -0.62087, 0.59752, -0.053481, 0.66379, -0.33738, -0.11307 };     // one extreme only: over its frequency and B
    constexpr double kLoOne[15] { 0.85097, -0.088068, 0.10436, -0.056897, 0.0086479, -0.20286, 0.16059, -0.12512, 0.045279, 0.29518, 0.079501, 0.0191, -0.031551, -0.14318, 0.086069 };
    constexpr double kUpFar[7] { 0.72884542, 0.60857059, -0.51327069, -0.62874634, 0.8575197, -0.052924657, 0.00076186576 };
    constexpr double kUpDip[13] { -1.1023892, 5.0798349, -5.0048483, 2.492335, -1.7043943, 7.1663125, -9.5839861, -3.6545135, 10.566435, -3.2592099, -0.020149323, 0.011322237, 0.020399348 };
    constexpr double kLoNear[13] { 0.80710333, -0.066480295, 0.79088462, -0.54924576, 0.020324855, -1.4541719, 1.2561276, 0.75273339, -0.17330722, -0.41879624, -0.00074508033, 0.0015152484, -0.00046891829 };
    constexpr double kLoFar[13] { 1.5975725, -4.5740118, 8.612178, -4.7642076, 1.7298544, -5.5768255, 3.287919, 0.21604695, 1.213966, -0.73656521, 0.0014625025, -0.003539025, 0.0018632124 };
    constexpr double kLoDip[13] { 0.92289209, -4.4949377, 10.336293, -6.2312867, 2.2075943, -5.3286423, 2.6969038, -1.7305713, 3.7599743, -1.0689943, 0.0064691977, -0.0062925326, -0.0098734736 };
    constexpr double kLoTop[13] { 12.196753, -4.969806, -34.16703, 28.722708, -30.214723, 74.359147, -45.980173, -3.9811498, 5.4764863, -0.44549767, 0.091653865, -0.14688884, 0.051192355 };
    constexpr double kLoTopDip[13] { 7.2551198, -11.46337, -5.6750303, 12.410702, -16.925088, 58.185032, -48.324444, -14.902836, 24.124806, -3.6912302, -0.025340619, 0.042331877, -0.018954037 };

    template <size_t N>
    double fitted (const double (&c)[N], double a, double b, double h)
    {
        const int deg = N == 7 ? 2 : N == 13 ? 3 : 4;
        size_t i = 0;
        double sum = 0.0;
        for (int top = deg; i < N; top -= 2)
        {
            const double k = top == deg ? 1.0 : h;
            double pa = k;
            for (int u = 0; u <= top; ++u, pa *= a)
            {
                double pb = pa;
                for (int v = 0; v <= top - u; ++v, pb *= b) sum += c[i++] * pb;
            }
        }
        return sum;
    }

    /** One quadratic section of a steep bell, notch or band-pass. The match points follow the
        bandwidth B in octaves; upper: the section whose poles lie above the band frequency. */
    BiquadCoeffs matchSplit (const Proto& p, double x0, double B, bool upper, bool wide)
    {
        double x1 = 0.0, x2 = 0.0;
        Match m (p, x0);
        const bool ext = extremes (p, x0, x1, x2);
        const double o = std::max (std::sqrt (0.1), std::pow (2.0, -0.25 * B));     // a quarter of the bandwidth
        if (ext && x2 < 0.985 && (upper || ! wide))
        {
            const bool far = x2 > 0.7;
            const double h = std::clamp (std::log (p.d1 / std::sqrt (p.d0 * p.d2) * std::sqrt (p.n0 * p.n2) / p.n1), -0.95, 0.95);
            const double third = far ? std::min (x2, upper ? fitted (kUpDip, x1, x2, h) : x2 > 0.865 ? fitted (kLoTopDip, x1, x2, h) : fitted (kLoDip, x1, x2, h)) : x2;
            const double ny = upper ? (far ? fitted (kUpFar, x1, x2, h) : fitted (kUpNear, x1, x2, h))
                                    : (x2 > 0.865 ? fitted (kLoTop, x1, x2, h) : far ? fitted (kLoFar, x1, x2, h) : fitted (kLoNear, x1, x2, h));
            m.at (x1); m.slopeAt (x1); m.at (third);
            return m.solve (m.H (std::clamp (ny, 0.7, upper ? 1.2 : 1.0)));
        }
        if (upper)
        {
            const double main = ext ? x1 : x2 > 0.0 ? x2 : x0 / o, low = 0.1 / o * std::min (x0, 1.0);
            if (main >= 0.98 || (! ext && x2 <= 0.0)) { m.at (low); m.at (std::min (0.75, main)); m.at (std::min (0.95, main / o)); }
            else if (B > 1.0)  { m.at (o * o * o * main); m.at (o * main); m.at (main); }
            else               { m.at (o * o * o * o * main); m.at (main); m.slopeAt (main); }
            return m.solve (m.H (! ext && x2 > 0.0 && B < 1.0 ? std::min (1.0, fitted (kUpOne, main, B, 0.0)) : 1.0));
        }
        if (B < 1.0 && x2 > 0.0 && x2 < 0.985)          // 18 dB: one extreme, or a very shallow second one
        {
            m.at (o * o * o * o * x2); m.at (x2); m.slopeAt (x2);
            return m.solve (m.H (ext ? 1.0 : fitted (kLoOne, x2, B, 0.0)));
        }
        const double main = o * o * std::min (x0, 1.0);
        m.at (0.01 * main); m.at (0.1 * main); m.at (main);
        return m.solve (m.H (1.0));
    }

    /** 1 / H (cuts are the exact mirror of the matching boost). The numerator is minimum phase by construction. */
    BiquadCoeffs invert (const BiquadCoeffs& c)
    {
        BiquadCoeffs r;
        const double k = 1.0 / c.b0;
        r.b0 = k; r.b1 = c.a1 * k; r.b2 = c.a2 * k;
        r.a1 = c.b1 * k; r.a2 = c.b2 * k;
        return r;
    }

    /** Second-order pair with damping d = 1/Q (d = sqrt 2: Butterworth, no peak). */
    BiquadCoeffs lp2 (double x0, double q) { return matchLowPass ({ 0.0, 0.0, 1.0, 1.0, 1.0 / q, 1.0 }, x0, q * std::sqrt (2.0)); }
    BiquadCoeffs hp2 (double x0, double q) { return matchHighPass ({ 1.0, 0.0, 0.0, 1.0, 1.0 / q, 1.0 }, x0, q * std::sqrt (2.0)); }
    BiquadCoeffs bp2 (double x0, double q) { return matchBandPass ({ 0.0, 1.0 / q, 0.0, 1.0, 1.0 / q, 1.0 }, x0); }

    /** 1/Q of the 2nd-order pairs of a Butterworth filter; the last one is the most resonant. */
    int butterworth (int order, std::array<double, 8>& d)
    {
        const int pairs = order / 2;
        for (int k = 0; k < pairs; ++k)
            d[(size_t) k] = 2.0 * std::cos (order % 2 != 0 ? kPi * (k + 1.0) / order : kPi * (2.0 * k + 1.0) / (2.0 * order));
        return pairs;
    }

    /** resonance: 1 = Butterworth (Q scale). */
    void addCut (SectionSet& set, bool highPass, double x0, double resonance, int order)
    {
        std::array<double, 8> d;
        const int pairs = butterworth (order, d);
        if (order % 2 != 0)
            set.add (first (highPass ? Proto { 0.0, 1.0, 0.0, 0.0, 1.0, 1.0 } : Proto { 0.0, 0.0, 1.0, 0.0, 1.0, 1.0 }, x0));
        for (int i = 0; i < pairs; ++i)
        {
            const double qq = i + 1 == pairs ? std::clamp (resonance / d[(size_t) i], 0.01, 28.284) : 1.0 / d[(size_t) i];
            set.add (highPass ? hp2 (x0, qq) : lp2 (x0, qq));
        }
    }

    /** Butterworth shelf of the given order; Q acts on its most resonant pair, with a compressed scale. */
    void addShelf (SectionSet& set, bool high, double x0, double qUser, double g, int order, double level = 1.0, bool tilt = false)
    {
        std::array<double, 8> d;
        const int pairs = butterworth (order, d), count = pairs + order % 2;
        const double R = std::pow (10.0, std::abs (g) / (40.0 * order)), R2 = R * R;   // zeros at R, poles at 1/R
        if (pairs > 0) d[(size_t) pairs - 1] /= std::pow (qUser, 0.46975);
        const double G = std::pow (10.0, g / 20.0), k = std::pow (high ? G * level : level, 1.0 / count);
        // a low shelf; the high shelf is G / (low shelf) and a cut the inverse of the boost. The tilt is matched as a high shelf.
        const bool flip = (high != (g < 0.0)) && ! tilt;
        auto add = [&] (const Proto& p, double q, bool pair)
        {
            auto c = pair ? matchShelf (p, x0, q, tilt) : first (p, x0);
            if (tilt ? g < 0.0 : flip) c = invert (c);
            const double s = tilt ? std::pow (level, 1.0 / count) : k;
            c.b0 *= s; c.b1 *= s; c.b2 *= s;
            set.add (c);
        };
        if (order % 2 != 0)
            add (tilt ? Proto { 0.0, R2, R, 0.0, 1.0, R } : Proto { 0.0, 1.0, R, 0.0, 1.0, 1.0 / R }, 1.0, false);
        for (int i = 0; i < pairs; ++i)
        {
            const double q = d[(size_t) i], qEff = std::pow (std::sqrt (2.0) / q, 1.0 / 0.46975);
            add (tilt ? Proto { R2 * R2, q * R2 * R, R2, 1.0, q * R, R2 } : Proto { 1.0, q * R, R2, 1.0, q / R, 1.0 / R2 }, qEff, true);
        }
    }

    /** Band shapes: a low-pass prototype in p, turned into a band around the centre with p = (s^2 + 1) / (B s).
        Splits the pole (or zero) pair of p^2 + d r p + r^2 into two s-domain quadratics { s^1, s^0 } (s^2 = 1). */
    std::array<std::array<double, 2>, 2> splitPair (double d, double r, double B)
    {
        const cd x (-0.5 * d * r, r * std::sqrt (std::max (0.0, 1.0 - 0.25 * d * d)));
        const cd disc = std::sqrt (x * x * B * B - 4.0);
        cd s = 0.5 * (x * B + disc);
        if (std::abs (s) < 1.0) s = 0.5 * (x * B - disc);
        const cd t = 1.0 / s;
        return { { { -2.0 * s.real(), std::norm (s) }, { -2.0 * t.real(), std::norm (t) } } };
    }

    /** Piecewise linear table { x, y }, held at its ends. */
    template <size_t N>
    double lookup (const double (&t)[N][2], double x)
    {
        size_t i = 0;
        while (i + 2 < N && x > t[i + 1][0]) ++i;
        return t[i][1] + std::clamp ((x - t[i][0]) / (t[i + 1][0] - t[i][0]), 0.0, 1.0) * (t[i + 1][1] - t[i][1]);
    }

    /** Which of its two solutions Q4 takes for the lower section of an 18 or 24 dB bell (scanned over Q and gain). */
    bool wide18 (double q, double g)
    {
        static const double t[][2] = { { 2.0, 6.2 }, { 2.6, 4.8 }, { 3.0, 4.5 }, { 4.0, 3.85 }, { 5.0, 3.6 }, { 6.0, 3.3 }, { 12.0, 3.3 }, { 14.0, 3.6 }, { 16.0, 3.9 }, { 18.0, 4.35 }, { 20.0, 4.9 }, { 21.5, 5.7 }, { 23.0, 6.75 }, { 25.0, 7.3 }, { 27.0, 9.0 } };
        return q < ((g > 0.0 ? g < 2.5 : g > -2.0) ? 2.05 : lookup (t, std::abs (g)));
    }

    bool wide24 (double q, double g)
    {
        static const double boost[][2] = { { 3.0, 1.6 }, { 3.5, 1.27 }, { 4.0, 1.12 }, { 4.5, 0.98 }, { 5.0, 0.92 }, { 6.0, 0.835 }, { 7.0, 0.775 }, { 8.0, 0.705 }, { 10.0, 0.65 }, { 12.0, 0.6 } };
        static const double cut[][2] = { { 2.0, 1.6 }, { 3.0, 1.1 }, { 4.0, 0.905 }, { 5.0, 0.8 }, { 6.0, 0.72 }, { 7.0, 0.69 }, { 8.0, 0.635 }, { 10.0, 0.6 } };
        static const double top[][2] = { { 3.5, 1.43 }, { 5.0, 1.37 }, { 6.0, 1.29 }, { 7.0, 1.22 }, { 8.0, 1.2 }, { 10.0, 1.15 }, { 20.0, 1.15 }, { 22.0, 1.19 }, { 25.0, 1.26 }, { 30.0, 1.35 } };
        static const double from[][2] = { { 2.0, 0.69 }, { 3.0, 0.65 }, { 4.0, 0.62 }, { 7.0, 0.61 } };
        const double a = std::abs (g);
        return q < lookup (top, a) && (q < lookup (from, a) || q > (g > 0.0 ? lookup (boost, a) : lookup (cut, a)));
    }

    /** The same choice for the pairs of a steeper bell (pair 0: the most damped one). */
    bool wideSteep (int k, int pair, double q, double g)
    {
        static const double k4[][2] = { { 8.0, 13.0 }, { 9.0, 10.5 }, { 11.0, 8.5 }, { 14.0, 8.5 }, { 17.0, 7.6 }, { 20.0, 6.9 }, { 23.0, 6.8 }, { 27.0, 6.2 } };
        static const double k6[][2] = { { 1.5, 7.6 }, { 2.5, 6.9 }, { 3.5, 6.2 } };
        static const double k6from[][2] = { { 1.5, 0.85 }, { 3.0, 0.72 }, { 6.0, 0.67 }, { 10.0, 0.67 }, { 12.0, 0.62 } };
        static const double k6lo[][2] = { { 10.0, 1.2 }, { 12.0, 1.08 }, { 15.0, 0.93 }, { 18.0, 0.85 }, { 21.0, 0.79 }, { 25.0, 0.72 } };
        static const double k6hi[][2] = { { 11.0, 1.44 }, { 14.0, 1.42 }, { 15.0, 1.39 }, { 18.0, 1.28 }, { 21.0, 1.25 }, { 25.0, 1.17 } };
        static const double k8[][2] = { { 1.5, 13.0 }, { 2.5, 11.6 }, { 3.5, 10.4 }, { 5.0, 9.4 }, { 7.0, 9.4 }, { 9.0, 8.5 } };
        static const double k8b[][2] = { { 11.0, 4.1 }, { 14.0, 3.7 }, { 17.0, 3.3 }, { 20.0, 3.3 }, { 23.0, 3.0 } };
        const double a = std::abs (g);
        if (k == 4 && pair == 0) return a < 4.3 || (g > 0.0 && g < 5.8) ? q < 3.65 || (g > 4.3 && q > 6.9) : a < 8.0 || q < lookup (k4, a);
        if (k == 6 && pair == 0) return a > 8.0 || q < lookup (k6, a);
        if (k == 6 && pair == 1) return q < lookup (k6from, a) || (a > 9.5 && q > lookup (k6lo, a) && q < lookup (k6hi, a));
        if (k == 8 && pair == 0) return a > 10.0 || q < lookup (k8, a);
        if (k == 8 && pair == 1) return q < 1.97 || (a > 10.0 && q < lookup (k8b, a) && (a > 12.5 || q > 2.4));
        return false;
    }

    void addBell (SectionSet& set, double x0, double B, double g, int slope)
    {
        const int k = std::max (1, slope / 12);
        const bool half = slope == 18;
        const double R = std::pow (10.0, std::abs (g) / (40.0 * (half ? 2 : k)));
        auto add = [&] (const BiquadCoeffs& c) { set.add (g < 0.0 ? invert (c) : c); };
        // which of its two solutions Q4 takes for the lower section (measured)
        const double q = std::sqrt (2.0) / B;
        auto pair = [&] (double d, bool wide)
        {
            const auto z = splitPair (d, R, B), p = splitPair (d, 1.0 / R, B);
            for (size_t i = 0; i < 2; ++i)
                if (x0 * std::sqrt (std::min (p[i][1], z[i][1])) > 1.0e-5)        // below 0.2 Hz it is a constant 1
                    {
                    const Proto s { 1.0, z[i][0], z[i][1], 1.0, p[i][0], p[i][1] };
                    const auto m = matchSplit (s, x0, B, i == 0, wide);
                    add (guarded (m, s, x0, x0 < 0.2 ? 1.3 : x0 < 0.87 ? 3.0 : 1.5));     // the rare match that breaks down
                }
        };
        if (half) { pair (1.6811 + g * g * (3.475e-4 - 8.6e-9 * g * g), wide18 (q, g)); return; }
        std::array<double, 8> d;
        const int pairs = butterworth (k, d);
        if (k % 2 != 0) add (matchBell ({ 1.0, B * R, 1.0, 1.0, B / R, 1.0 }, x0, x0, std::sqrt (2.0) / B));
        for (int i = 0; i < pairs; ++i) pair (d[(size_t) i], k == 2 ? wide24 (q, g) : wideSteep (k, i, q, g));
    }

    /** Notch section with its zeros on the unit circle: DC exact, |H| matched at xa and xb. */
    BiquadCoeffs circleNotch (const Proto& p, double x0, double xa, double xb, double hb)
    {
        auto t = [] (double x) { const double s = std::sin (0.5 * kPi * x); return s * s; };
        const double s0 = t (x0 * std::sqrt (p.n0 / p.n2)), dc = p.mag2 (0.0);
        double m[2][3];
        int i = 0;
        for (double x : { xa, xb })
        {
            const double s = t (x), num = dc * (s - s0) * (s - s0) / (s0 * s0);
            m[i][0] = s; m[i][1] = 4.0 * s * (1.0 - s); m[i][2] = num / (i == 1 && hb >= 0.0 ? hb : p.mag2 (x / x0)) - (1.0 - s);
            ++i;
        }
        const double det = m[0][0] * m[1][1] - m[0][1] * m[1][0];
        const double A1 = std::max (1.0e-6, (m[0][2] * m[1][1] - m[0][1] * m[1][2]) / det), A2 = (m[0][0] * m[1][2] - m[0][2] * m[1][0]) / det;
        const double W = 0.5 * (1.0 + std::sqrt (A1)), a0 = 0.5 * (W + std::sqrt (std::max (0.0, W * W + A2)));
        BiquadCoeffs c;
        c.a1 = 0.5 * (1.0 - std::sqrt (A1)) / a0; c.a2 = -A2 / (4.0 * a0 * a0);
        c.b0 = std::sqrt (dc) / (4.0 * s0) / a0; c.b1 = -2.0 * (1.0 - 2.0 * s0) * c.b0; c.b2 = c.b0;
        return checked (c, p, x0);
    }

    /** Measured match points of the 12 dB notch, relative to its frequency, for Q = 0.2287 * 1.20245^n. */
    BiquadCoeffs matchNotch (const Proto& p, double x0, double q)
    {
        static const double pts[4][21] = {
            { 0.3390, 0.3705, 0.4074, 0.4497, 0.4950, 0.5421, 0.5892, 0.6351, 0.6786, 0.7194, 0.7560, 0.7896, 0.8190, 0.8451, 0.8682, 0.8877, 0.9048, 0.9192, 0.9324, 0.9441, 0.9546 }, { 0.6972, 0.7179, 0.7410, 0.7659, 0.7908, 0.8148, 0.8379, 0.8592, 0.8784, 0.8952, 0.9102, 0.9231, 0.9345, 0.9438, 0.9513, 0.9582, 0.9633, 0.9675, 0.9699, 0.9711, 0.9714 },     // x0 = 1/3
            { 0.0844, 0.1166, 0.1580, 0.2077, 0.2644, 0.3257, 0.3893, 0.4530, 0.5149, 0.5736, 0.6280, 0.6774, 0.7218, 0.7612, 0.7955, 0.8255, 0.8513, 0.8734, 0.8922, 0.9082, 0.9217 }, { 0.4391, 0.4890, 0.5411, 0.5928, 0.6424, 0.6886, 0.7308, 0.7687, 0.8023, 0.8316, 0.8572, 0.8791, 0.8978, 0.9138, 0.9275, 0.9389, 0.9486, 0.9568, 0.9635, 0.9692, 0.9740 } };   // x0 = 5/6
        // blend between the two, for x0 = 0.5 + n / 32 at Q = 1 and 4.37
        static const double blend[2][17] = {
            { 0.4069, 0.4699, 0.5315, 0.5902, 0.6460, 0.7006, 0.7532, 0.8042, 0.8535, 0.9018, 0.9517, 1.0302, 1.1419, 1.2853, 1.4588, 1.6626, 1.8665 }, { 0.4125, 0.4567, 0.5182, 0.5751, 0.6227, 0.6678, 0.7154, 0.7604, 0.8014, 0.8406, 0.8961, 1.0806, 1.3937, 1.7994, 2.2628, 2.7625, 3.2622 } };
        const double lq = std::log (q / 0.2287) / std::log (1.2024486);
        if (x0 >= 1.0)
        {
            const double u = std::clamp (std::log (q) / std::log (4.3734), -0.4, 1.6);
            Match m (p, x0);
            m.at ((0.065 + 0.135 * u) * std::min (x0, 1.16)); m.at ((0.343 + 0.157 * u) * std::min (x0, 1.16)); m.at (std::min (0.93, 0.8 * x0));
            return m.solve (m.H (1.0));
        }
        const double n = std::clamp (lq, 0.0, 19.999), v = std::clamp ((x0 - 0.5) * 32.0, 0.0, 15.999), u = std::clamp (std::log (q) / std::log (4.3734), 0.0, 1.0);
        const int i = (int) n, j = (int) v;
        auto row = [&] (const double* t) { const double y = t[i] + (n - i) * (t[i + 1] - t[i]); return std::log (y / (1.0 - y)); };
        auto mix = [&] (int k) { return blend[k][j] + (v - j) * (blend[k][j + 1] - blend[k][j]); };
        double w = mix (0) + u * (mix (1) - mix (0));
        if (x0 < 0.5) w *= std::max (0.0, (x0 - 1.0 / 3.0) * 6.0);
        double at[2];
        for (int k = 0; k < 2; ++k)
        {
            const double a = row (pts[k]), b = row (pts[2 + k]);
            at[k] = x0 / (1.0 + std::exp (-(a + w * (b - a))));
        }
        return circleNotch (p, x0, at[0], at[1]);
    }

    // measured Nyquist targets of the steep notch sections (as frequency), and the level error in dB above
    constexpr double kNotchLo[15] { 0.82993327, -0.07012813, 0.16784189, -0.11156163, 0.01907445, -0.36303395, -0.1347441, 0.046014632, 0.031653931, 1.3752464, 0.053201937, -0.10405842, -1.7190056, 0.099507834, 0.87635644 };
    constexpr double kNotchUp[10] { 0.9522431, -1.8595759, 4.057808, -2.2217691, -0.90023461, 7.4474415, -9.0398963, 1.5833316, -6.7428965, -0.62153076 };
    constexpr double kNotchX[11] { 0.125000, 0.250000, 0.333333, 0.416667, 0.500000, 0.583333, 0.666667, 0.750000, 0.833333, 0.916667, 0.968750 };
    constexpr double kNotchK[12] { 0.0351, 0.0547, 0.0792, 0.1148, 0.1668, 0.2434, 0.3579, 0.5306, 0.7818, 1.1026, 1.4576, 1.8231 };
    constexpr double kNotchTop[12][11] {
        { -15.697, -15.697, -15.697, -15.697, -15.697, -15.697, -15.697, -15.697, -15.697, -15.697, -15.697 },
        { -5.230, -5.230, -5.230, -5.230, -5.230, -5.230, -5.230, -5.230, -5.230, -5.230, -13.647 },
        { -4.552, -4.552, -4.552, -4.552, -4.552, -4.552, -4.552, -4.552, -4.552, -4.552, -12.005 },
        { 6.021, 6.021, 6.021, 6.021, 6.021, 6.021, 6.021, 6.021, 6.021, -0.964, -10.630 },
        { 4.454, 4.454, 4.454, 4.454, 4.454, 4.454, 4.454, 4.454, 3.364, 6.021, -9.491 },
        { 1.677, 1.677, 1.677, 1.677, 1.677, 1.677, 1.677, 0.440, -1.262, -0.333, -8.445 },
        { 0.705, 0.705, 0.705, 0.705, 0.705, 0.234, -0.954, -2.172, -2.971, -2.737, -7.291 },
        { 0.029, 0.029, 0.029, 0.029, -0.742, -1.786, -2.655, -3.290, -3.855, -4.104, -6.048 },
        { 0.008, 0.008, -0.492, -1.398, -2.264, -2.878, -3.338, -3.794, -4.373, -4.859, -5.833 },
        { 0.010, -0.768, -1.773, -2.499, -2.935, -3.263, -3.603, -4.040, -4.648, -5.072, -7.476 },
        { -0.225, -1.902, -2.582, -2.909, -3.145, -3.398, -3.721, -4.165, -4.772, -4.935, -9.345 },
        { -0.911, -2.575, -2.853, -3.027, -3.213, -3.454, -3.780, -4.230, -4.820, -4.680, -10.603 } };

    template <size_t N>
    double poly (const double (&c)[N], double a, double b)
    {
        const int deg = N == 15 ? 4 : 3;
        size_t i = 0;
        double sum = 0.0, pa = 1.0;
        for (int u = 0; u <= deg; ++u, pa *= a)
        {
            double pb = pa;
            for (int v = 0; v <= deg - u; ++v, pb *= b) sum += c[i++] * pb;
        }
        return sum;
    }

    template <size_t N>
    double place (const double (&t)[N], double v, size_t& i)
    {
        i = 0;
        while (i + 2 < N && v > t[i + 1]) ++i;
        return std::clamp ((v - t[i]) / (t[i + 1] - t[i]), 0.0, 1.0);
    }

    /** Section of a steep notch, k: its pole frequency relative to the band. The mirror point k^2 x0
        and the Nyquist level are matched. */
    BiquadCoeffs matchNotchSplit (const Proto& p, double x0, double k)
    {
        const double u = std::abs (std::log (k)), mirror = k * k * x0;
        if (k < 1.0)      return circleNotch (p, x0, mirror, 1.0, p.mag2 (poly (kNotchLo, x0, std::min (u, 1.82)) / x0));
        if (mirror < 1.0) return circleNotch (p, x0, mirror < 0.88 ? mirror : 0.6 * x0, 1.0, p.mag2 (poly (kNotchUp, x0, u) / x0));
        size_t i, j;
        const double a = place (kNotchK, u, i), b = place (kNotchX, x0, j);
        const double lo = kNotchTop[i][j] + b * (kNotchTop[i][j + 1] - kNotchTop[i][j]), hi = kNotchTop[i + 1][j] + b * (kNotchTop[i + 1][j + 1] - kNotchTop[i + 1][j]);
        return circleNotch (p, x0, 0.5 * x0, 1.0, p.mag2 (1.0 / x0) * std::pow (10.0, 0.1 * (lo + a * (hi - lo))));
    }

    /** Pole damping that a 24 dB section with the frequency ratio k has. */
    double twin (double k)
    {
        const double u = std::log (k);
        return -2.0 * std::cos (std::atan2 (std::cosh (u), -std::sinh (u)));
    }

    BiquadCoeffs matchAny (const Proto& p, double x0)
    {
        const double k = std::sqrt (p.d0 / p.d2);
        if (p.n0 == 0.0 && p.n2 == 0.0) return matchBandPass ({ 0.0, p.n1 / k, 0.0, p.d2, p.d1 / k, p.d0 / (k * k) }, x0 * k, std::abs (k - 1.0) > 1.0e-9 ? x0 : 0.0);
        if (p.n1 == 0.0)
        {
            if (std::abs (k - 1.0) < 1.0e-9) return matchNotch (p, x0, std::sqrt (2.0) * k / p.d1);
            const double mirror = k * k * x0;
            const bool between = k > 1.0 && ((mirror > 0.88 && mirror < 1.8) || (mirror < 1.0 && std::abs (p.d1 / k - twin (k)) > 0.02));
            if (x0 < 0.98 && x0 >= 0.12 && ! between) return matchNotchSplit (p, x0, k);
            const double r = std::min (k, 1.0 / k), d = p.d1 / k;
            if (std::abs (k - 1.0) < 1.0e-9) return matchNotch (p, x0, std::sqrt (2.0) / d);
            if (x0 < 1.0)
            {
                const double L = std::clamp (0.86 - 0.5 * d, 0.12, 0.9);
                return circleNotch (p, x0, std::min (0.9 * r, L) * x0 * std::min (k, 1.0), (k < 1.0 ? k * k : std::min (k * k, 0.8 / x0)) * x0);
            }
            Match m (p, x0);
            m.at (0.2 * std::min (1.0, k * x0)); m.at (0.6 * std::min (1.0, k * x0)); m.at (0.9);
            return m.solve (m.H (1.0));
        }
        return matchBell (p, x0, x0, std::sqrt (2.0) * std::sqrt (p.d0 * p.d2) / p.d1, 1.0);
    }


    /** 18 dB notch (measured): a section with its zeros on the unit circle and the poles below the band, and a damped
        one with the poles above it. Match points are relative to the notch frequency. */
    void addNotch18 (SectionSet& set, double x0, double B)
    {
        const auto poles = splitPair (std::sqrt (3.0), 1.0, B);
        const Proto deep { 1.0, 0.0, 1.0, 1.0, poles[1][0], poles[1][1] }, side { 1.0, B / std::sqrt (2.0), 1.0, 1.0, poles[0][0], poles[0][1] };
        const double q = std::sqrt (2.0) / B;
        auto table = [q] (const auto& t, int k)
        {
            size_t i = 0;
            const size_t n = std::size (t);
            while (i + 2 < n && q > t[i + 1][0]) ++i;
            const double a = std::clamp (std::log (q / t[i][0]) / std::log (t[i + 1][0] / t[i][0]), 0.0, 1.0);
            return t[i][k] + a * (t[i + 1][k] - t[i][k]);
        };
        // Q, then both points at x0 = 0.35 and both at 0.75
        static const double narrow[][5] = {
            { 1.2, 0.0863, 0.1060, 0.0753, 0.1065 }, { 1.4, 0.2050, 0.2503, 0.1857, 0.2501 }, { 1.7, 0.3143, 0.3689, 0.2887, 0.3693 }, { 2.0, 0.3914, 0.4501, 0.3649, 0.4502 },
            { 2.4, 0.4680, 0.5287, 0.4433, 0.5283 }, { 3.0, 0.5529, 0.6100, 0.5293, 0.6096 }, { 3.7, 0.6220, 0.6743, 0.6009, 0.6744 }, { 4.5, 0.6786, 0.7257, 0.6597, 0.7257 },
            { 6.0, 0.7486, 0.7880, 0.7333, 0.7880 }, { 8.0, 0.8043, 0.8371, 0.7931, 0.8371 }, { 10.0, 0.8400, 0.8680, 0.8307, 0.8677 }, { 16.0, 0.8957, 0.9155, 0.8903, 0.9153 }, { 25.0, 0.9306, 0.9449, 0.9280, 0.9449 } };
        static const double broad[][5] = {
            { 0.2, 0.3077, 0.6749, 0.1150, 0.4750 }, { 0.3, 0.3751, 0.7214, 0.1660, 0.5493 }, { 0.4, 0.4400, 0.7606, 0.2409, 0.6223 }, { 0.5, 0.4957, 0.7920, 0.3097, 0.6767 }, { 0.6, 0.5437, 0.8166, 0.3700, 0.7180 },
            { 0.7, 0.5834, 0.8357, 0.4220, 0.7503 }, { 0.8, 0.6177, 0.8523, 0.4673, 0.7760 }, { 0.9, 0.6466, 0.8651, 0.5063, 0.7971 }, { 1.0, 0.6714, 0.8766, 0.5400, 0.8144 }, { 1.15, 0.7034, 0.8900, 0.5833, 0.8357 } };
        const double w = (std::min (x0, 0.95) - 0.35) / 0.4;
        auto point = [&] (int k) { return x0 * std::clamp (q > 1.17 ? table (narrow, k) + w * (table (narrow, k + 2) - table (narrow, k)) : table (broad, k) + w * (table (broad, k + 2) - table (broad, k)), 0.02, 0.96); };
        set.add (circleNotch (deep, x0, point (1), point (2)));

        // Q and three points of the damped section, before it has a real dip
        static const double damped[][4] = {
            { 0.3, 0.015, 0.150, 1.0 }, { 0.4, 0.017, 0.205, 1.0 }, { 0.5, 0.021, 0.263, 1.0 }, { 0.6, 0.030, 0.310, 1.0 }, { 0.65, 0.0367, 0.329, 1.0 }, { 0.7, 0.043, 0.348, 1.0 }, { 0.725, 0.043, 0.355, 1.0 },
            { 0.7251, 0.030, 0.270, 0.5 }, { 0.75, 0.030, 0.281, 0.5 }, { 0.8, 0.035, 0.319, 0.5 }, { 0.9, 0.0413, 0.424, 0.524 }, { 0.95, 0.052, 0.5356, 0.5947 }, { 1.0, 0.062, 0.6594, 0.6602 } };
        double x1 = 0.0, x2 = 0.0;
        extremes (side, x0, x1, x2);
        Match m (side, x0);
        if (q < 1.0) { m.at (table (damped, 1) * x0); m.at (table (damped, 2) * x0); m.at (table (damped, 3) * x0); }
        else         { m.at ((0.994 - 0.9 / (q * q)) * x1); m.at (0.999 * x1); m.at (x1); }
        set.add (m.solve (m.H (std::clamp (1.8 * (q < 0.7251 ? x0 : x1), 0.83, 1.0))));
    }

    void addBandPassOrNotch (SectionSet& set, bool notch, double x0, double B, int slope, bool plain = false)
    {
        const double trust = notch ? (slope == 18 || slope == 96 ? 1.1 : 5.0) : B > 2.36 ? 1.1 : B > 0.94 ? 1.3 : 3.0;
        auto section = [plain, trust] (const Proto& p, double x) { return plain ? bilinear (p, x) : guarded (matchAny (p, x), p, x, trust); };
        const double r2 = std::sqrt (2.0);
        if (slope == 18 && notch && ! plain && x0 < 0.98) { addNotch18 (set, x0, B); return; }
        if (slope == 18)
        {
            const auto p = splitPair (std::sqrt (3.0), 1.0, B);
            if (notch)
            {
                set.add (section ({ 1.0, 0.0, 1.0, 1.0, p[1][0], p[1][1] }, x0));
                set.add (section ({ 1.0, B / r2, 1.0, 1.0, p[0][0], p[0][1] }, x0));
            }
            else
            {
                const Proto s { 1.0, B * r2, 1.0, 1.0, p[0][0], p[0][1] };
                set.add (section ({ 0.0, B / r2, 0.0, 1.0, p[1][0], p[1][1] }, x0));
                double x1 = 0.0, x2 = 0.0;
                extremes (s, x0, x1, x2);
                const double u = B / r2, peak = std::max (x1, x2);
                if (B < 0.6 && peak < 1.0)          // measured: a point below the peak, two on it, and one near Nyquist
                {
                    const double low = 1.0 - u * (2.38994 + u * (-1.76669 + u * (-1.61978 + u * 9.90223))), top = std::min (0.9, peak);
                    Match m (s, x0);
                    m.at (low * peak); m.at (0.999 * top); m.at (top);
                    set.add (m.solve (m.H (std::clamp (1.5 * peak, 0.9, 0.99))));
                }
                else set.add (guarded (matchSplit (s, x0, B, true, false), s, x0, trust));
            }
            return;
        }
        if (slope == 6 && ! notch)
        {
            // 3 dB/oct skirts: real poles 2^2.5 apart, zeros placed for exactly 3 dB per octave
            const double step = std::pow (2.0, 2.5), k = std::pow (step, 1.0 - 3.0 / (20.0 * std::log10 (2.0)));
            double c = 1.0;
            // measured: every section touches the curve at the band frequency; this is its Nyquist target
            static const double ny[][2] = { { 0.3, 0.853 }, { 0.5, 0.857 }, { 0.6, 0.863 }, { 0.7, 0.876 }, { 0.74, 0.886 }, { 0.77, 0.896 }, { 0.8, 0.908 }, { 0.85, 0.927 }, { 0.9, 0.947 }, { 0.95, 0.971 }, { 1.0, 1.0 } };
            const double centre = std::min (x0, 0.98);
            auto touch = [&] (const Proto& p, double low, double target)
            {
                Match m (p, x0);
                m.at (low * centre); m.at (centre); m.slopeAt (centre);
                return m.solve (m.H (target));
            };
            set.add (touch ({ 0.0, B, 0.0, 1.0, B, 1.0 }, 0.2, lookup (ny, x0)));
            for (int i = 0; i < 6; ++i)
            {
                c *= step;
                const Proto p { k, B * c, k, 1.0, B * c, 1.0 };
                set.add (B * c < 1.0 ? touch (p, std::pow (2.0, -B * c), std::min (1.0, fitted (kUpOne, centre, B * c, 0.0))) : matchBell (p, x0, x0, r2 / (B * c)));
            }
            return;
        }
        const int k = std::max (1, slope / 12);
        std::array<double, 8> d;
        const int pairs = butterworth (k, d);
        if (notch && ! plain && x0 < 0.98)
        {
            if (k % 2 != 0) set.add (matchNotch ({ 1.0, 0.0, 1.0, 1.0, B, 1.0 }, x0, r2 / B));
            for (int i = 0; i < pairs; ++i)
                for (const auto& p : splitPair (d[(size_t) i], 1.0, B))
                {
                    const Proto s { 1.0, 0.0, 1.0, 1.0, p[0], p[1] };
                    // measured: matched just above the notch and at the section's peak (below the band: at the peak and
                    // Nyquist); without a peak in reach, at the points of the 12 dB notch
                    const double e = p[0] * p[0] - 2.0 * p[1], u = -(2.0 * p[1] * p[1] + e) / (e + 2.0), peak = u > 0.0 ? std::sqrt (u) : 0.0;
                    if (peak > 0.0 && p[1] < 1.0)                       set.add (guarded (matchNotchSplit (s, x0, std::sqrt (peak)), s, x0, 20.0));
                    else if (peak > 0.0 && peak * x0 < 0.985)           set.add (guarded (circleNotch (s, x0, 1.01 * x0, std::min (0.95, peak * x0)), s, x0, 20.0));
                    else                                                set.add (guarded (matchNotch (s, x0, r2 / B), s, x0, 20.0));
                }
            return;
        }
        if (k % 2 != 0) set.add (section (notch ? Proto { 1.0, 0.0, 1.0, 1.0, B, 1.0 } : Proto { 0.0, B, 0.0, 1.0, B, 1.0 }, x0));
        for (int i = 0; i < pairs; ++i)
            for (const auto& p : splitPair (d[(size_t) i], 1.0, B))
                set.add (section (notch ? Proto { 1.0, 0.0, 1.0, 1.0, p[0], p[1] } : Proto { 0.0, B, 0.0, 1.0, p[0], p[1] }, x0));
    }
} // namespace

SectionSet FilterDesign::design (const FilterSpec& spec, double fs)
{
    SectionSet set;
    if (fs <= 0.0)
        return set;

    const double f  = std::clamp (spec.freq, 2.0, 40000.0);
    const double x0 = 2.0 * f / fs;     // relative to Nyquist
    // Q is shown (1 = Butterworth / default width),
    // i.e. sqrt(2) times the conventional (RBJ) Q.
    const double q  = std::clamp (spec.q, 0.01, 100.0);
    const double B  = std::sqrt (2.0) / q;
    const double g  = spec.gainDB;
    const int slope = slopeValue (spec.slopeIndex), order = slope / 6;

    switch (spec.type)
    {
        case FilterType::Bell:      addBell (set, x0, B, g, slope); break;
        case FilterType::LowShelf:  addShelf (set, false, x0, q, g, order); break;
        case FilterType::HighShelf: addShelf (set, true, x0, q, g, order); break;
        case FilterType::LowCut:    addCut (set, true, x0, q, order); break;
        case FilterType::HighCut:   addCut (set, false, x0, q, order); break;
        case FilterType::Notch:
            addBandPassOrNotch (set, true, x0, B, slope);
            // a notch never boosts: the plain bilinear cascade takes over where the match would (steep, near Nyquist)
            for (double x : { 0.3, 0.45, 0.6, 0.7, 0.76, 0.8, 0.84, 0.87, 0.9, 0.92, 0.94, 0.96, 0.98, 0.995, 1.0 })
                if (std::norm (set.response (kPi * x)) > 2.0)
                {
                    set = {};
                    addBandPassOrNotch (set, true, x0, B, slope, true);
                    break;
                }
            break;
        case FilterType::BandPass:  addBandPassOrNotch (set, false, x0, B, slope); break;
        case FilterType::TiltShelf: addShelf (set, true, x0, q, 2.0 * g, order, std::pow (10.0, -g / 20.0), true); break;
    }

    return set;
}

BiquadCoeffs FilterDesign::detectorCoeffs (FilterType type, double freq, double q, double fs)
{
    const double f  = std::clamp (freq, 2.0, 0.49 * fs);
    const double x0 = 2.0 * f / fs;
    switch (type)
    {
        case FilterType::LowShelf:  return lp2 (x0, 0.70710678118654752);
        case FilterType::HighShelf: return hp2 (x0, 0.70710678118654752);
        case FilterType::TiltShelf: return bp2 (x0, 0.5);
        default:                    return bp2 (x0, std::clamp (q * 0.70710678118654752, 0.15, 20.0));
    }
}

BiquadCoeffs FilterDesign::dynamicsDetector (FilterType type, double freq, double q, double fs)
{
    const bool low = type == FilterType::LowShelf, high = type == FilterType::HighShelf;
    const double w = kPi * std::clamp (high ? std::min (freq, 10000.0) : freq, 2.0, 0.49 * fs) / fs, g = std::tan (w);
    double k = 1.0 / (1.0624 * std::clamp (q, 0.025, 6.589));
    if (! low && ! high) k *= g / w;        // keeps the side below the centre as it is in analogue

    const double d = 1.0 + g * (g + k), a1 = 2.0 * (g * g - 1.0) / d, a2 = (1.0 - g * k + g * g) / d;
    if (low)  return { g * g / d, 2.0 * g * g / d, g * g / d, a1, a2 };
    if (high) return { 1.0 / d, -2.0 / d, 1.0 / d, a1, a2 };
    return { g * k / d, 0.0, -g * k / d, a1, a2 };
}
} // namespace sq
