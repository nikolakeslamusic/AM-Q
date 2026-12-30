#include "Parameters.h"
#include "DSP/TransientSplitter.h"

namespace sq
{
juce::StringArray filterTypeNames()
{
    return { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass", "Tilt Shelf" };
}

juce::StringArray slopeNames()
{
    return { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct" };
}

juce::StringArray channelNames()   { return { "Stereo", "Left", "Right", "Mid", "Side" }; }
juce::StringArray placementNames() { return { "All", "Transient", "Sustain" }; }
juce::StringArray driveTypeNames() { return { "British E", "Class A 73", "Abbey 12345" }; }

juce::String freqToString (float hz)
{
    if (hz < 100.0f)
        return juce::String (hz, 1) + " Hz";
    if (hz < 1000.0f)
        return juce::String (juce::roundToInt (hz)) + " Hz";
    return juce::String (hz / 1000.0f, hz < 10000.0f ? 2 : 1) + " kHz";
}

float stringToFreq (const juce::String& text)
{
    const auto t = text.trim().toLowerCase();
    // a note: "A4", "C#2+13" (cents)
    static const char* const notes = "c d ef g a b";
    const int step = t.isEmpty() ? -1 : juce::String (notes).indexOfChar (t[0]);
    if (step >= 0 && t[0] != ' ')
    {
        auto rest = t.substring (1);
        const int shift = rest.startsWithChar ('#') ? 1 : rest.startsWithChar ('b') ? -1 : 0;
        if (shift != 0) rest = rest.substring (1);
        const float cents = rest.substring (1).retainCharacters ("+-0123456789.").getFloatValue();
        return 440.0f * std::exp2 (((float) (step + shift + 12 * (rest.getIntValue() + 1) - 69) + cents * 0.01f) / 12.0f);
    }
    float v = t.getFloatValue();
    if (t.containsChar ('k'))
        v *= 1000.0f;
    return v;
}

namespace
{
    juce::NormalisableRange<float> logRange (float lo, float hi)
    {
        return juce::NormalisableRange<float> (lo, hi,
            [] (float s, float e, float t) { return s * std::pow (e / s, t); },
            [] (float s, float e, float v) { return juce::jlimit (0.0f, 1.0f, std::log (juce::jmax (v, s) / s) / std::log (e / s)); },
            [] (float s, float e, float v) { return juce::jlimit (s, e, v); });
    }

    juce::AudioParameterFloatAttributes dbAttr()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int)
            {
                if (std::abs (v) < 0.05f) v = 0.0f;   // no "-0.0 dB"
                return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB";
            })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });
    }

    /** Ten equal steps from 1:1 to 100:1, straight lines between them on a log scale. */
    juce::NormalisableRange<float> ratioRange()
    {
        static constexpr float r[] = { 1.0f, 1.1f, 1.25f, 1.5f, 2.0f, 2.75f, 4.0f, 6.0f, 8.0f, 10.0f, 100.0f };
        return { 1.0f, 100.0f,
            [] (float, float, float t)
            {
                const float x = juce::jlimit (0.0f, 10.0f, t * 10.0f);
                const int i = juce::jmin (9, (int) x);
                return r[i] * std::pow (r[i + 1] / r[i], x - (float) i);
            },
            [] (float, float, float v)
            {
                v = juce::jlimit (1.0f, 100.0f, v);
                int i = 0;
                while (i < 9 && v > r[i + 1]) ++i;
                return ((float) i + std::log (v / r[i]) / std::log (r[i + 1] / r[i])) * 0.1f;
            },
            [] (float, float, float v) { return juce::jlimit (1.0f, 100.0f, v); } };
    }

    juce::AudioParameterFloatAttributes msAttr()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 9.95f ? 1 : 0) + " ms"; })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });
    }

    juce::AudioParameterFloatAttributes percentAttr()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    const auto freqAttr = AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return freqToString (v); })
        .withValueFromStringFunction ([] (const String& t) { return stringToFreq (t); });

    const auto qAttr = AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return String (v, v < 10.0f ? 2 : 1); })
        .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); });

    for (int b = 0; b < kNumBands; ++b)
    {
        const String pre = "Band " + String (b + 1) + " ";
        const float defFreq = 20.0f * std::pow (1000.0f, ((float) b + 0.5f) / (float) kNumBands);

        layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::band (b, "active"), 1 }, pre + "Active", false));
        layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::band (b, "bypass"), 1 }, pre + "Bypass", false));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "freq"), 1 },   pre + "Frequency", logRange (10.0f, 30000.0f), defFreq, freqAttr));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "gain"), 1 },   pre + "Gain", NormalisableRange<float> (-30.0f, 30.0f, 0.01f), 0.0f, dbAttr()));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "q"), 1 },      pre + "Q", logRange (0.025f, 40.0f), 1.0f, qAttr));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::band (b, "type"), 1 },   pre + "Shape", filterTypeNames(), 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::band (b, "slope"), 1 },  pre + "Slope", slopeNames(), 1));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::band (b, "chan"), 1 },   pre + "Channel", channelNames(), 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::band (b, "place"), 1 },  pre + "Placement", placementNames(), 0));
        layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::band (b, "dyn"), 1 },    pre + "Dynamic", false));
        layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::band (b, "sc"), 1 },     pre + "External Side-chain", false));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "thr"), 1 },    pre + "Threshold", NormalisableRange<float> (-80.0f, 0.0f, 0.1f), -30.0f, dbAttr()));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "range"), 1 },  pre + "Dynamic Range", NormalisableRange<float> (-30.0f, 30.0f, 0.01f), -6.0f, dbAttr()));

        // the compressor behind "Dynamic", and what a Transient / Sustain band catches
        layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::band (b, "auto"), 2 },   pre + "Dynamics Auto", true));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::band (b, "below"), 2 },  pre + "Dynamics Side", StringArray { "Above Threshold", "Below Threshold" }, 0));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "att"), 2 },    pre + "Attack", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 35.0f, percentAttr()));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "rel"), 2 },    pre + "Release", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, percentAttr()));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "ratio"), 2 },  pre + "Ratio", ratioRange(), 100.0f, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return v > 99.0f ? String::fromUTF8 ("\xe2\x88\x9e:1") : String (v, v < 9.95f ? 1 : 0) + ":1"; })
            .withValueFromStringFunction ([] (const String& t) { return t.startsWithChar (juce::juce_wchar (0x221e)) ? 100.0f : t.getFloatValue(); })));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "knee"), 2 },   pre + "Knee", NormalisableRange<float> (0.0f, 48.0f, 0.1f), 12.0f, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " dB"; })));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "look"), 2 },   pre + "Lookahead", NormalisableRange<float> (0.0f, 20.0f, 0.1f), 0.0f, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return String (v, v < 9.95f && v > 0.0f ? 1 : 0) + " ms"; })));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "amt"), 2 },    pre + "T/S Sensitivity", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, percentAttr()));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "adur"), 2 },   pre + "Transient Duration", logRange (0.5f, 500.0f), 60.0f, msAttr()));
        layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::band (b, "sdur"), 2 },   pre + "Sustain Duration", logRange (30.0f, 1000.0f), 300.0f, msAttr()));
        // 1 = the band still works as it did before these controls were there
        layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::band (b, "classic"), 2 }, pre + "Classic", false, AudioParameterBoolAttributes().withAutomatable (false)));
    }

    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::outGain, 1 }, "Output Gain", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr()));
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::autoGain, 1 }, "Auto Gain", false));
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::invert, 1 }, "Phase Invert", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::phaseMode, 1 }, "Phase Mode", StringArray { "Zero Latency", "Linear Phase" }, 0));

    layout.add (std::make_unique<AudioParameterBool>  (ParameterID { ID::tsOn, 1 }, "T/S Split", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ID::tsSens, 1 }, "T/S Sensitivity", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ID::tsSmooth, 1 }, "T/S Smoothing", logRange (5.0f, 250.0f), 60.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ID::tsBalance, 1 }, "T/S Balance", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            if (std::abs (v) < 0.5f) return String ("Center");
            return v > 0 ? "T " + String (roundToInt (v)) : "S " + String (roundToInt (-v));
        })));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::anaMode, 1 }, "Analyzer", StringArray { "Off", "Pre", "Post", "Pre+Post", "Pre+Post+SC" }, 3));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::anaTilt, 1 }, "Analyzer Tilt", NormalisableRange<float> (0.0f, 6.0f, 0.1f), 4.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB/oct"; })));
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::anaHold, 1 }, "Peak Hold", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::dispRange, 1 }, "Display Range", StringArray { "3 dB", "6 dB", "12 dB", "30 dB" }, 2));

    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::gainScale, 1 }, "Gain Scale", NormalisableRange<float> (-100.0f, 200.0f, 0.1f), 100.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));

    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::driveAmt, 1 }, "Drive", NormalisableRange<float> (0.0f, 12.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1); })));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::driveType, 1 }, "Desk Model", driveTypeNames(), 0));
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::analogEq, 1 }, "Analog EQ Saturation", false));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::driveMix, 1 }, "Drive Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));

    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ID::driveTrim, 1 }, "Drive Trim", NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (std::abs (v) < 0.05f ? 0.0f : v, 1); })));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::satOrder, 1 }, "Saturation Order", StringArray { "Sat > EQ", "EQ > Sat" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::satQuality, 1 }, "Oversampling", StringArray { "4x", "8x", "16x", "Off" }, 3));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::anaRes, 1 }, "Analyzer Resolution", StringArray { "Low", "Medium", "High", "Maximum" }, 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::anaSpeed, 1 }, "Analyzer Speed", StringArray { "Very Slow", "Slow", "Medium", "Fast", "Very Fast" }, 2));
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ID::anaFreeze, 1 }, "Analyzer Freeze", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ID::anaRange, 1 }, "Analyzer Range", StringArray { "60 dB", "90 dB", "120 dB" }, 1));

    return layout;
}
} // namespace sq
