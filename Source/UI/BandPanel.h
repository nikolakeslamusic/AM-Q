#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "Widgets.h"

/**
    Floating band panel, docked at the bottom of the graph and centred under the selected band.

    The main body follows the familiar Pro-Q 4 control placement (for muscle memory):
      top-left power | shape + slope on the left | FREQ, GAIN (large), Q in the middle
      dynamic toggle next to GAIN | band < n > navigation and close at top-right
      stereo placement on the right.
    StructQ extras (dynamic threshold / range / side-chain and the T/S placement) live in a
    "wing" attached to the right, which only appears when dynamic EQ or the T/S split is on.
*/
class BandPanel : public juce::Component
{
public:
    explicit BandPanel (StructQAudioProcessor&);
    ~BandPanel() override;

    void setBand (int band);
    int getBand() const noexcept { return band; }

    /** Syncs selectors / enable states (call every frame). Returns true if the size changed. */
    bool refreshFromParams();

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onDelete;
    std::function<void (int direction)> onNavigate;

    static constexpr int mainWidth = 440, wingWidth = 176, panelHeight = 118;
    int getMainWidth() const noexcept { return mainWidth; }
    bool hasWing() const noexcept { return wing; }

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void setChoice (const char* name, int index);
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& name, double defaultValue);
    juce::Path outline() const;

    StructQAudioProcessor& proc;
    int band = -1;
    bool wing = false;

    sq::ShapeSelector shapeSel;
    juce::ComboBox slopeBox, chanBox;
    sq::SegmentedControl placement { { "All", "Transient", "Sustain" },
                                     { juce::Colour (0xffd8dce6), juce::Colour (0xffffb35c), juce::Colour (0xff4fd8c8) } };

    sq::IconButton dynBtn { sq::IconButton::Icon::Gear, "Dynamic EQ" };
    juce::TextButton scBtn { "SC" };
    sq::IconButton bypassBtn { sq::IconButton::Icon::Power, "Enable / bypass band" };
    sq::IconButton delBtn { sq::IconButton::Icon::Close, "Delete band" };
    sq::IconButton prevBtn { sq::IconButton::Icon::Prev, "Previous band" }, nextBtn { sq::IconButton::Icon::Next, "Next band" };
    juce::Label bandNum;

    juce::Slider freq, gain, q, thr, range;
    juce::Label freqL, gainL, qL, thrL, rangeL, wingTitle;

    std::unique_ptr<SliderAtt> freqA, gainA, qA, thrA, rangeA;
    std::unique_ptr<ComboAtt> slopeA, chanA;
    std::unique_ptr<ButtonAtt> dynA, bypassA, scA;
};
