#include "FilterDesign.h"
#include <algorithm>
#include <vector>
#include <complex>

namespace sq
{
namespace
{
    using cd = std::complex<double>;

    BiquadCoeffs normalise (double b0, double b1, double b2, double a0, double a1, double a2) noexcept
    {
        BiquadCoeffs c;
        const double inv = 1.0 / a0;
        c.b0 = b0 * inv; c.b1 = b1 * inv; c.b2 = b2 * inv;
        c.a1 = a1 * inv; c.a2 = a2 * inv;
        return c;
    }

    /** Analog prototype H(s) = (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0), s normalised to w0 = 1. */
    struct Proto
    {
        double n2, n1, n0, d2, d1, d0;
        double mag2 (double W) const noexcept
        {
            const cd s (0.0, W);
            const cd h = (n2 * s * s + n1 * s + n0) / (d2 * s * s + d1 * s + d0);
            return std::norm (h);
        }
    };

    /**
        "Matched" (decramped) 2nd-order design: poles by impulse invariance, numerator by
        matching the analog magnitude at DC, Nyquist and one mid frequency (after M. Vicanek,
        "Matched Second Order Digital Filters"). The response follows the analog prototype
        right up to Nyquist instead of being squeezed by the bilinear transform.
    */
    BiquadCoeffs matched2 (const Proto& p, double w0, double wm)
    {
        // poles
        const cd disc = std::sqrt (cd (p.d1 * p.d1 - 4.0 * p.d2 * p.d0, 0.0));
        const cd s1 = (-p.d1 + disc) / (2.0 * p.d2);
        const cd s2 = (-p.d1 - disc) / (2.0 * p.d2);
        const cd z1 = std::exp (s1 * w0), z2 = std::exp (s2 * w0);
        const double a1 = -(z1 + z2).real();
        const double a2 = (z1 * z2).real();

        const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2);
        const double A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2);
        const double A2 = -4.0 * a2;

        const double s2m = std::sin (0.5 * wm);
        const double phi1 = s2m * s2m, phi0 = 1.0 - phi1, phi2 = 4.0 * phi0 * phi1;

        const double H0 = p.mag2 (0.0);
        const double Hn = p.mag2 (kPi / w0);
        const double Hm = p.mag2 (wm / w0);

        const double B0 = A0 * H0;
        const double B1 = A1 * Hn;
        const double B2 = (Hm * (A0 * phi0 + A1 * phi1 + A2 * phi2) - B0 * phi0 - B1 * phi1) / phi2;

        const double sB0 = std::sqrt (std::max (0.0, B0)), sB1 = std::sqrt (std::max (0.0, B1));
        const double W = 0.5 * (sB0 + sB1);
        const double b0 = 0.5 * (W + std::sqrt (std::max (0.0, W * W + B2)));
        const double b1 = 0.5 * (sB0 - sB1);
        const double b2 = b0 > 1.0e-30 ? -B2 / (4.0 * b0) : 0.0;
        return normalise (b0, b1, b2, 1.0, a1, a2);
    }

    /** Matched-z variant: poles AND zeros by impulse invariance, gain fixed at DC. */
    BiquadCoeffs matchedZ (const Proto& p, double w0)
    {
        auto roots = [] (double a, double b, double cc, cd& r1, cd& r2)
        {
            const cd disc = std::sqrt (cd (b * b - 4.0 * a * cc, 0.0));
            r1 = (-b + disc) / (2.0 * a);
            r2 = (-b - disc) / (2.0 * a);
        };
        cd p1, p2, z1, z2;
        roots (p.d2, p.d1, p.d0, p1, p2);
        roots (p.n2, p.n1, p.n0, z1, z2);
        const cd P1 = std::exp (p1 * w0), P2 = std::exp (p2 * w0);
        const cd Z1 = std::exp (z1 * w0), Z2 = std::exp (z2 * w0);
        const double a1 = -(P1 + P2).real(), a2 = (P1 * P2).real();
        const double c1 = -(Z1 + Z2).real(), c2 = (Z1 * Z2).real();
        const double k = std::sqrt (p.mag2 (0.0)) * (1.0 + a1 + a2) / (1.0 + c1 + c2);
        return normalise (k, k * c1, k * c2, 1.0, a1, a2);
    }

    double designError (const BiquadCoeffs& c, const Proto& p, double w0)
    {
        double err = 0.0;
        for (int i = 0; i < 24; ++i)
        {
            const double w = w0 * std::pow (2.0, ((double) i - 12.0) / 4.0); // +-3 octaves around w0
            if (w >= 0.97 * kPi) break;
            const double d = 10.0 * std::log10 (std::max (1.0e-20, std::norm (c.response (w))));
            const double a = 10.0 * std::log10 (std::max (1.0e-20, p.mag2 (w / w0)));
            err = std::max (err, std::abs (d - a));
        }
        return err;
    }

    /** Picks whichever of the two matched designs follows the analog prototype better. */
    BiquadCoeffs bestOf (const Proto& p, double w0, double wm)
    {
        const auto a = matched2 (p, w0, wm);
        const auto b = matchedZ (p, w0);
        return designError (b, p, w0) < designError (a, p, w0) ? b : a;
    }

    /** Matched 2nd-order high-pass: double zero at DC, gain matched at wm. */
    BiquadCoeffs matchedHP2 (double w0, double q, double wm)
    {
        const Proto p { 1.0, 0.0, 0.0, 1.0, 1.0 / q, 1.0 };
        auto c = matched2 (p, w0, wm);
        const double s2m = std::sin (0.5 * wm);
        const double phi1 = s2m * s2m;
        const double den = std::norm (1.0 + c.a1 * std::polar (1.0, -wm) + c.a2 * std::polar (1.0, -2.0 * wm));
        const double b0 = std::sqrt (p.mag2 (wm / w0) * den) / (4.0 * phi1);
        c.b0 = b0; c.b1 = -2.0 * b0; c.b2 = b0;
        return c;
    }

    /** Matched notch: zeros exactly on the unit circle at w0, unity gain at DC. */
    BiquadCoeffs matchedNotch (double w0, double q, double wm)
    {
        const Proto p { 1.0, 0.0, 1.0, 1.0, 1.0 / q, 1.0 };
        auto c = matched2 (p, w0, wm);
        const double cw = std::cos (std::min (w0, 0.999 * kPi));
        const double g = (1.0 + c.a1 + c.a2) / (2.0 - 2.0 * cw);
        c.b0 = g; c.b1 = -2.0 * cw * g; c.b2 = g;
        return c;
    }

    /** Matched 1st-order: H(s) = (n1 s + n0) / (d1 s + d0). Matches DC and Nyquist. */
    BiquadCoeffs matched1 (double n1, double n0, double d1, double d0, double w0)
    {
        const double zp = std::exp (-d0 / d1 * w0);
        const double a1 = -zp;
        auto mag2 = [&] (double W) { const cd s (0.0, W); return std::norm ((n1 * s + n0) / (d1 * s + d0)); };
        const double sB0 = std::sqrt ((1.0 + a1) * (1.0 + a1) * mag2 (0.0));
        const double sB1 = std::sqrt ((1.0 - a1) * (1.0 - a1) * mag2 (kPi / w0));
        BiquadCoeffs c;
        c.b0 = 0.5 * (sB0 + sB1);
        c.b1 = 0.5 * (sB0 - sB1);
        c.b2 = 0.0;
        c.a1 = a1;
        c.a2 = 0.0;
        return c;
    }

    /** Reflects numerator zeros outside the unit circle (magnitude preserved) -> minimum phase. */
    void makeMinPhase (BiquadCoeffs& c)
    {
        if (std::abs (c.b0) < 1.0e-30) return;
        const double p1 = c.b1 / c.b0, p2 = c.b2 / c.b0;
        const cd disc = std::sqrt (cd (p1 * p1 - 4.0 * p2, 0.0));
        cd r1 = (-p1 + disc) * 0.5, r2 = (-p1 - disc) * 0.5;
        double scale = 1.0;
        auto fix = [&] (cd& r) { const double m = std::abs (r); if (m > 1.0) { scale *= m; r = 1.0 / std::conj (r); } };
        fix (r1); fix (r2);
        const double b0 = c.b0 * scale;
        c.b1 = -b0 * (r1 + r2).real();
        c.b2 = b0 * (r1 * r2).real();
        c.b0 = b0;
    }

    /** 1 / H  (used to build cuts from the matching boost: sharp features stay on the poles). */
    BiquadCoeffs invert (BiquadCoeffs c)
    {
        makeMinPhase (c);
        BiquadCoeffs r;
        const double k = 1.0 / c.b0;
        r.b0 = k; r.b1 = c.a1 * k; r.b2 = c.a2 * k;
        r.a1 = c.b1 * k; r.a2 = c.b2 * k;
        return r;
    }

    // match point: the filter's own frequency while it is comfortably below Nyquist
    inline double midPoint (double w0) noexcept { return std::min (w0, 0.55 * kPi); }

    // ---- prototypes (RBJ analog forms, A = 10^(g/40), Q = conventional Q) ----
    BiquadCoeffs bellBoost (double w0, double q, double g)
    {
        const double A = std::pow (10.0, g / 40.0);
        return matched2 ({ 1.0, A / q, 1.0, 1.0, 1.0 / (A * q), 1.0 }, w0, midPoint (w0));
    }

    BiquadCoeffs bell (double w0, double q, double g)
    {
        return g >= 0.0 ? bellBoost (w0, q, g) : invert (bellBoost (w0, q, -g));
    }

    BiquadCoeffs lowShelfBoost (double w0, double q, double g)
    {
        const double A = std::pow (10.0, g / 40.0), sA = std::sqrt (A);
        return bestOf ({ A, A * sA / q, A * A, A, sA / q, 1.0 }, w0, midPoint (w0));
    }

    BiquadCoeffs highShelfBoost (double w0, double q, double g)
    {
        const double A = std::pow (10.0, g / 40.0), sA = std::sqrt (A);
        return bestOf ({ A * A, A * sA / q, A, 1.0, sA / q, A }, w0, midPoint (w0));
    }

    BiquadCoeffs lowShelf2 (double w0, double q, double g)
    {
        return g >= 0.0 ? lowShelfBoost (w0, q, g) : invert (lowShelfBoost (w0, q, -g));
    }

    BiquadCoeffs highShelf2 (double w0, double q, double g)
    {
        return g >= 0.0 ? highShelfBoost (w0, q, g) : invert (highShelfBoost (w0, q, -g));
    }

    BiquadCoeffs lp2 (double w0, double q) { return matched2 ({ 0.0, 0.0, 1.0, 1.0, 1.0 / q, 1.0 }, w0, midPoint (w0)); }
    BiquadCoeffs hp2 (double w0, double q) { return matchedHP2 (w0, q, midPoint (w0)); }
    BiquadCoeffs bp2 (double w0, double q) { return matched2 ({ 0.0, 1.0 / q, 0.0, 1.0, 1.0 / q, 1.0 }, w0, midPoint (w0)); }
    BiquadCoeffs notch2 (double w0, double q) { return matchedNotch (w0, q, midPoint (w0)); }

    BiquadCoeffs lp1 (double w0) { return matched1 (0.0, 1.0, 1.0, 1.0, w0); }
    BiquadCoeffs hp1 (double w0) { return matched1 (1.0, 0.0, 1.0, 1.0, w0); }

    BiquadCoeffs lowShelf1 (double w0, double g)
    {
        const double V = std::pow (10.0, g / 20.0), sv = std::sqrt (V);
        return matched1 (1.0, sv, 1.0, 1.0 / sv, w0);
    }

    BiquadCoeffs highShelf1 (double w0, double g)
    {
        const double V = std::pow (10.0, g / 20.0), sv = std::sqrt (V);
        return matched1 (V, sv, 1.0, sv, w0);
    }

    /** Butterworth section Qs for a given order (2nd-order pairs only). */
    void butterworthQs (int order, std::vector<double>& qs, bool& hasFirstOrder)
    {
        qs.clear();
        hasFirstOrder = (order % 2) != 0;
        const int pairs = order / 2;
        for (int k = 0; k < pairs; ++k)
        {
            const double theta = hasFirstOrder ? kPi * (double) (k + 1) / (double) order
                                               : kPi * (double) (2 * k + 1) / (double) (2 * order);
            qs.push_back (1.0 / (2.0 * std::cos (theta)));
        }
    }

    /** resonance: 1 = Butterworth (Pro-Q style Q scale). */
    void addCut (SectionSet& set, bool highPass, double w0, double resonance, int order)
    {
        std::vector<double> qs;
        bool first = false;
        butterworthQs (order, qs, first);

        if (first)
            set.add (highPass ? hp1 (w0) : lp1 (w0));

        for (size_t i = 0; i < qs.size(); ++i)
        {
            double qq = qs[i];
            if (i + 1 == qs.size())
                qq = std::clamp (qq * resonance, 0.1, 40.0);
            set.add (highPass ? hp2 (w0, qq) : lp2 (w0, qq));
        }
    }


    // Higher-order bell (Pro-Q style slope on a Bell): Butterworth shelf of order k, LP->BP transformed
    // (same width, steeper skirts), bilinear-mapped (centre prewarped), paired into DC-normalised biquads.
    void addHighOrderBell (SectionSet& set, double w0, double q, double gDB, int k)
    {
        using C = std::complex<double>;
        const double G = std::pow (10.0, gDB / 20.0), B = 1.0 / q;
        const double c = 1.0 / std::tan (0.5 * w0);   // analog centre = 1 rad/s

        // Butterworth shelving prototype (poles p_m on the unit circle, zeros G^(1/k) p_m), LP->BP:
        // each factor (p - r) -> (s^2 - r B s + 1) / (B s). Monotone skirts, exact gain G at the centre.
        std::vector<C> roots, poles;
        const double gk = std::pow (G, 1.0 / k);
        auto quad = [B] (C r, std::vector<C>& out)
        {
            const C b = -r * B, disc = std::sqrt (b * b - 4.0);
            out.push_back ((-b + disc) * 0.5);
            out.push_back ((-b - disc) * 0.5);
        };
        for (int m = 0; m < k; ++m)
        {
            const C pm = std::polar (1.0, kPi * (2.0 * m + k + 1.0) / (2.0 * k));
            quad (pm, poles);
            quad (pm * gk, roots);
        }

        auto toZ = [c] (C sr) { return (c + sr) / (c - sr); };
        auto pairUp = [&] (std::vector<C> r)
        {
            for (auto& x : r) x = toZ (x);
            std::sort (r.begin(), r.end(), [] (C a, C b) { return std::arg (a) > std::arg (b); });
            std::vector<std::pair<double, double>> out;   // (sum, product) per pair
            std::vector<bool> used (r.size(), false);
            for (size_t i = 0; i < r.size(); ++i)
            {
                if (used[i]) continue;
                used[i] = true;
                size_t best = i;
                double bd = 1e300;
                for (size_t j = 0; j < r.size(); ++j)
                    if (! used[j]) { const double d = std::abs (r[j] - std::conj (r[i])); if (d < bd) { bd = d; best = j; } }
                used[best] = true;
                out.push_back ({ (r[i] + r[best]).real(), (r[i] * r[best]).real() });
            }
            std::sort (out.begin(), out.end());
            return out;
        };
        const auto zp = pairUp (roots), pp = pairUp (poles);
        for (size_t i = 0; i < zp.size() && i < pp.size(); ++i)
        {
            BiquadCoeffs co;
            const double nb1 = -zp[i].first, nb2 = zp[i].second;
            co.a1 = -pp[i].first; co.a2 = pp[i].second;
            const double norm = (1.0 + co.a1 + co.a2) / (1.0 + nb1 + nb2);   // unity at DC
            co.b0 = norm; co.b1 = nb1 * norm; co.b2 = nb2 * norm;
            set.add (co);
        }
    }

    void addShelf (SectionSet& set, bool high, double w0, double q, double g, int order)
    {
        const int n2 = order / 2;
        const bool n1 = (order % 2) != 0;
        const double g2 = g * 2.0 / (double) order;
        const double g1 = g / (double) order;

        if (n1)
            set.add (high ? highShelf1 (w0, g1) : lowShelf1 (w0, g1));

        for (int i = 0; i < n2; ++i)
        {
            const double qq = (i == 0) ? q : 0.70710678118654752;
            set.add (high ? highShelf2 (w0, qq, g2) : lowShelf2 (w0, qq, g2));
        }
    }
} // namespace

SectionSet FilterDesign::design (const FilterSpec& spec, double fs)
{
    SectionSet set;
    if (fs <= 0.0)
        return set;

    const double f  = std::clamp (spec.freq, 2.0, 0.49 * fs);
    const double w0 = 2.0 * kPi * f / fs;
    // Q is shown in the Pro-Q convention (1 = Butterworth / default width),
    // i.e. sqrt(2) times the conventional (RBJ) Q.
    const double qUser = std::clamp (spec.q, 0.01, 100.0);
    const double q  = qUser * 0.70710678118654752;
    const double g  = spec.gainDB;
    const int order = std::clamp (slopeValue (spec.slopeIndex) / 6, 1, 16);

    switch (spec.type)
    {
        case FilterType::Bell:
        {
            const int k = std::clamp ((slopeValue (spec.slopeIndex) + 11) / 12, 1, 8);   // 6/12 -> 1 ... 96 -> 8
            if (k <= 1 || std::abs (g) < 1.0e-6) set.add (bell (w0, q, g));
            else addHighOrderBell (set, w0, q, g, k);
            break;
        }

        case FilterType::LowShelf:
            addShelf (set, false, w0, std::min (q, 20.0), g, order);
            break;

        case FilterType::HighShelf:
            addShelf (set, true, w0, std::min (q, 20.0), g, order);
            break;

        case FilterType::LowCut:
            addCut (set, true, w0, qUser, order);
            break;

        case FilterType::HighCut:
            addCut (set, false, w0, qUser, order);
            break;

        case FilterType::Notch:
        {
            const int n = std::clamp (order / 2, 1, 8);
            for (int i = 0; i < n; ++i)
                set.add (notch2 (w0, q));
            break;
        }

        case FilterType::BandPass:
        {
            const int n = std::clamp (order / 2, 1, 8);
            for (int i = 0; i < n; ++i)
                set.add (bp2 (w0, q));
            break;
        }

        case FilterType::TiltShelf:
            addShelf (set, false, w0, std::min (q, 20.0), -0.5 * g, order);
            addShelf (set, true,  w0, std::min (q, 20.0),  0.5 * g, order);
            break;
    }

    return set;
}

BiquadCoeffs FilterDesign::detectorCoeffs (FilterType type, double freq, double q, double fs)
{
    const double f  = std::clamp (freq, 2.0, 0.49 * fs);
    const double w0 = 2.0 * kPi * f / fs;
    switch (type)
    {
        case FilterType::LowShelf:  return lp2 (w0, 0.70710678118654752);
        case FilterType::HighShelf: return hp2 (w0, 0.70710678118654752);
        case FilterType::TiltShelf: return bp2 (w0, 0.5);
        default:                    return bp2 (w0, std::clamp (q * 0.70710678118654752, 0.15, 20.0));
    }
}
} // namespace sq
