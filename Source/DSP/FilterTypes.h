#pragma once

namespace sq
{
enum class FilterType { Bell = 0, LowShelf, HighShelf, LowCut, HighCut, Notch, BandPass, TiltShelf };
enum class Placement  { All = 0, Transient, Sustain };
enum class ChannelRoute { Stereo = 0, Left, Right, Mid, Side };
enum class PhaseMode  { ZeroLatency = 0, LinearPhase };

constexpr int kNumBands  = 24;
constexpr int kNumSlopes = 8;
constexpr int kNumTypes  = 8;
constexpr double kPi = 3.14159265358979323846;

inline int slopeValue (int index) noexcept
{
    static const int v[kNumSlopes] = { 6, 12, 18, 24, 36, 48, 72, 96 };
    return v[index < 0 ? 0 : (index >= kNumSlopes ? kNumSlopes - 1 : index)];
}

inline bool typeHasGain (FilterType t) noexcept
{
    return t == FilterType::Bell || t == FilterType::LowShelf
        || t == FilterType::HighShelf || t == FilterType::TiltShelf;
}

inline bool typeHasSlope (FilterType) noexcept { return true; }   // Pro-Q 4: slope for every shape
} // namespace sq
