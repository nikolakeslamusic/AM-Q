#include "PresetLibrary.h"
#include "Parameters.h"

namespace sq
{
namespace
{
using Values = std::map<juce::String, float>;

/** Newer files are text ("Band 1 Gain=3"), older ones a list of floats. Both end up with the same names and units. */
Values readValues (const juce::File& file)
{
    Values v;
    juce::MemoryBlock data;
    if (file.getSize() > 1 << 20 || ! file.loadFileAsData (data) || data.getSize() < 12) return v;
    const auto* bytes = static_cast<const char*> (data.getData());

    if (std::memcmp (bytes, "FQ3p", 4) == 0)
    {
        const char* const band[] = { "Used", "Enabled", "Frequency", "Gain", "Dynamic Range", "Dynamics Enabled", "Threshold",
                                     "Q", "Shape", "Slope", "Stereo Placement", "Speakers", "Solo" };
        const char* const global[] = { "Processing Mode", "Processing Resolution", "Gain Scale", "Output Level", "Output Pan",
                                       "Output Pan Mode", "Bypass", "Output Invert Phase", "Auto Gain" };
        const int count = (int) juce::ByteOrder::littleEndianInt (bytes + 8), perBand = (int) std::size (band);
        if (count < 24 * perBand + (int) std::size (global) || data.getSize() < 12 + 4 * (size_t) count) return v;
        auto at = [bytes] (int i)
        {
            const float f = juce::MemoryInputStream (bytes + 12 + 4 * i, 4, false).readFloat();
            return std::isfinite (f) ? f : 0.0f;
        };
        for (int b = 0; b < 24; ++b)
            for (int i = 0; i < perBand; ++i)
                v["Band " + juce::String (b + 1) + " " + band[i]] = at (b * perBand + i) + (i == 9 ? 1.0f : 0.0f);   // slopes start at 6 dB/oct
        for (int i = 0; i < (int) std::size (global); ++i)
            v[global[i]] = at (24 * perBand + i);
        return v;
    }

    const auto text = data.toString();
    if (! text.contains ("Signature=FQ4p")) return v;
    for (const auto& line : juce::StringArray::fromLines (text.fromFirstOccurrenceOf ("[Parameters]", false, false)))
        if (line.containsChar ('='))
        {
            const float f = line.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
            v[line.upToFirstOccurrenceOf ("=", false, false).trim()] = std::isfinite (f) ? f : 0.0f;
        }
    return v;
}

float get (const Values& v, const juce::String& name, float missing)
{
    const auto it = v.find (name);
    return it != v.end() ? it->second : missing;
}

/** True if AM-Q has every control the preset uses. */
bool isExact (const Values& v)
{
    if (get (v, "Processing Mode", 0) == 1.0f || get (v, "Character", 0) != 0.0f || get (v, "Output Pan", 0) != 0.0f
        || get (v, "Auto Gain", 0) > 0.5f) return false;
    for (int b = 1; b <= 24; ++b)
    {
        const auto p = "Band " + juce::String (b) + " ";
        if (get (v, p + "Used", 0) < 0.5f || get (v, p + "Enabled", 1) < 0.5f) continue;
        const float slope = get (v, p + "Slope", 2);
        const bool slopeOk = slope == std::floor (slope) && slope >= 1.0f && slope <= 9.0f && slope != 5.0f;   // no 30 dB/oct, no brickwall
        const bool dynamic = get (v, p + "Dynamic Range", 0) != 0.0f && get (v, p + "Dynamics Enabled", 1) > 0.5f;
        if (! slopeOk || dynamic || get (v, p + "Spectral Enabled", 0) > 0.5f || get (v, p + "Shape", 0) > 7.0f || get (v, p + "Speakers", 1) != 1.0f)
            return false;
    }
    return true;
}

float thresholdInDB (float t) { return t < 0.25f ? -90.0f + 180.0f * t : -45.0f + 60.0f * (t - 0.25f); }
} // namespace

const std::vector<Preset>& presetLibrary()
{
    static const std::vector<Preset> list = []
    {
        std::vector<Preset> found;
        const auto root = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("FabFilter/Presets");
        for (const char* product : { "Pro-Q 4", "Pro-Q 3" })
        {
            std::vector<Preset> part;
            for (const auto& f : root.getChildFile (product).findChildFiles (juce::File::findFiles, true, "*.ffp", juce::File::FollowSymlinks::no))
            {
                const auto v = readValues (f);
                if (! v.empty())
                    part.push_back ({ f, f.getRelativePathFrom (root).replaceCharacter ('\\', '/').upToLastOccurrenceOf (".", false, false), isExact (v) });
            }
            // presets without a folder first, then folder by folder
            std::sort (part.begin(), part.end(), [] (const Preset& a, const Preset& b)
            {
                const auto fa = a.id.upToLastOccurrenceOf ("/", false, false), fb = b.id.upToLastOccurrenceOf ("/", false, false);
                return fa == fb ? a.id.compareNatural (b.id) < 0 : fa.compareNatural (fb) < 0;
            });
            found.insert (found.end(), part.begin(), part.end());
        }
        return found;
    }();
    return list;
}

bool loadPreset (const Preset& preset, juce::AudioProcessorValueTreeState& state)
{
    const auto v = readValues (preset.file);
    if (v.empty()) return false;

    auto set = [&state] (const juce::String& id, float value)
    {
        auto* p = state.getParameter (id);
        const float n = p->convertTo0to1 (value);
        if (std::abs (p->getValue() - n) < 1.0e-7f) return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (n);
        p->endChangeGesture();
    };

    //                    Bell       Low Shelf  Low Cut    High Shelf Hi Cut     Notch      Band Pass  Tilt       Flat Tilt  All Pass
    const FilterType types[] = { FilterType::Bell, FilterType::LowShelf, FilterType::LowCut, FilterType::HighShelf, FilterType::HighCut,
                                 FilterType::Notch, FilterType::BandPass, FilterType::TiltShelf, FilterType::TiltShelf, FilterType::Bell };
    const int slopes[] = { 0, 0, 1, 2, 3, 4, 4, 5, 6, 7, 7 };
    const ChannelRoute channels[] = { ChannelRoute::Left, ChannelRoute::Right, ChannelRoute::Stereo, ChannelRoute::Mid, ChannelRoute::Side };

    for (int b = 0; b < kNumBands; ++b)
    {
        const auto name = "Band " + juce::String (b + 1) + " ";
        auto in = [&] (const char* what, float missing) { return get (v, name + what, missing); };
        const bool used = in ("Used", 0) > 0.5f;
        if (used)
        {
            const int shape = juce::jlimit (0, 9, juce::roundToInt (in ("Shape", 0)));
            const float range = in ("Dynamic Range", 0), thr = in ("Threshold", 1);
            const bool dynamic = range != 0.0f && in ("Dynamics Enabled", 1) > 0.5f;
            set (ID::band (b, "type"), (float) (int) types[shape]);
            set (ID::band (b, "freq"), std::exp2 (juce::jlimit (3.0f, 15.0f, in ("Frequency", 10))));
            set (ID::band (b, "gain"), shape == 9 ? 0.0f : in ("Gain", 0));
            set (ID::band (b, "q"), 0.025f * std::pow (1600.0f, juce::jlimit (0.0f, 1.0f, in ("Q", 0.5f))));
            set (ID::band (b, "slope"), (float) slopes[juce::jlimit (0, 10, juce::roundToInt (in ("Slope", 2)))]);
            set (ID::band (b, "chan"), (float) (int) channels[juce::jlimit (0, 4, juce::roundToInt (in ("Stereo Placement", 2)))]);
            set (ID::band (b, "place"), 0.0f);
            set (ID::band (b, "dyn"), dynamic ? 1.0f : 0.0f);
            if (dynamic)
            {
                const bool automatic = thr >= 1.0f || in ("Dynamics Auto", 0) > 0.5f;
                set (ID::band (b, "range"), range);
                set (ID::band (b, "thr"), automatic ? -30.0f : thresholdInDB (thr));
            }
            set (ID::band (b, "sc"), in ("External Side Chain", 0) > 0.5f ? 1.0f : 0.0f);
            set (ID::band (b, "bypass"), in ("Enabled", 1) > 0.5f ? 0.0f : 1.0f);
        }
        set (ID::band (b, "active"), used ? 1.0f : 0.0f);
    }

    set (ID::phaseMode, get (v, "Processing Mode", 0) > 1.5f ? 1.0f : 0.0f);
    set (ID::gainScale, 100.0f * get (v, "Gain Scale", 1));
    set (ID::outGain, 36.0f * get (v, "Output Level", 0));
    set (ID::invert, get (v, "Output Invert Phase", 0));
    set (ID::autoGain, get (v, "Auto Gain", 0));
    state.state.setProperty ("preset", preset.id, nullptr);
    return true;
}
} // namespace sq
