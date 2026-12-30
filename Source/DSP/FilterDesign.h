#pragma once

#include "Biquad.h"

namespace sq
{
struct FilterSpec
{
    FilterType type = FilterType::Bell;
    double freq = 1000.0;
    double gainDB = 0.0;
    double q = 1.0;
    int slopeIndex = 1;
};

namespace FilterDesign
{
    /** Designs the complete cascade of biquad sections for one EQ band. */
    SectionSet design (const FilterSpec& spec, double sampleRate);

    /** Side-chain detector filter used by the dynamic EQ for a band. */
    BiquadCoeffs detectorCoeffs (FilterType type, double freq, double q, double sampleRate);

    /** The same for the band compressor: what a bell hears is as wide as the bell. */
    BiquadCoeffs dynamicsDetector (FilterType type, double freq, double q, double sampleRate);
}
} // namespace sq
