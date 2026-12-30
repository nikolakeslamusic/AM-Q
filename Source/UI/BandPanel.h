#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "Widgets.h"

/**
    Floating band panel, docked at the bottom of the graph and centred under the selected band.

    The main body follows a familiar control placement (for muscle memory):
      shape, slope, dynamic on the left | FREQ, GAIN (large), Q in the middle
      band < n > navigation and close at top-right | stereo placement, solo, bypass on the right.
    The layout is the same in every mode; face, keys and knobs follow the selected console.
    The key under the slope chooses what the band is: static, dynamic, transient or sustain.
    The controls of that choice slide out at the side; the tab there closes and opens them.
*/
class BandPanel : public juce::Component
{
public:
    explicit BandPanel (StructQAudioProcessor&);
    ~BandPanel() override;

    void setBand (int band);
    int getBand() const noexcept { return band; }

    /** Syncs selectors / enable states and moves the drawer on (call every frame). */
    void refreshFromParams();

    void resized() override;

    std::function<void()> onDelete;
    std::function<void (int direction)> onNavigate;

    static constexpr int mainWidth = 516, panelHeight = 160, tabWidth = 20;
    static constexpr int dynWidth = 308, splitWidth = 124;
    /** The body stands still; the drawer uses the side that has room. Gives the place of the whole panel. */
    juce::Rectangle<int> placeAround (int bodyX, int y, juce::Rectangle<int> area);

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void setChoices (std::initializer_list<std::pair<const char*, int>> values);     // one undo step
    void setValue (const char* name, int index);
    void leaveClassic();
    void attachDuration (bool sustain);
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& name, double defaultValue, bool round = true);

    StructQAudioProcessor& proc;
    int band = -1;
    bool durSustain = false;
    enum class Drawer { None, Dynamic, Split };
    Drawer drawer = Drawer::None, shownDrawer = Drawer::None;
    int drawerWidth = 0;                    // on its way while opening or closing
    bool wantOpen = true, onLeft = false;
    static constexpr int bodyLeft() noexcept { return dynWidth + tabWidth; }     // room for the drawer on both sides
    int lastMode = 0;
    int mode() const;                       // Static, Dynamic, Transient, Sustain

    /** Kept as a picture of its own: the drawer slides behind the body without anything being drawn again.
        What moves all the time (the level in the threshold lane) lies between the two. */
    struct Layer : juce::Component
    {
        Layer() { setBufferedToImage (true); }
        void paint (juce::Graphics& g) override { draw (g); }
        std::function<void (juce::Graphics&)> draw;
    };
    Layer dynPage, splitPage, body;
    static constexpr int pageEdge = 20;     // of a page, on both sides: shadow, and what lies behind the body
    void placeDrawer();
    void drawBody (juce::Graphics&);
    void drawPage (juce::Graphics&, int width);
    sq::SideTab tab { "DYNAMIC" };

    sq::ShapeSelector shapeSel;
    juce::ComboBox slopeBox, modeBox, chanBox;
    sq::SegmentedControl dynMode { { "Compress", "Expand" } };

    juce::TextButton soloBtn { "Solo" }, bypassBtn { "Bypass" }, autoBtn { "Auto" }, scBtn { "SC" };
    sq::BarSlider ratio, knee, look;
    sq::ThresholdSlider thr, sens;
    sq::IconButton delBtn { sq::IconButton::Icon::Close, "Delete band" };
    sq::IconButton prevBtn { sq::IconButton::Icon::Prev, "Previous band" }, nextBtn { sq::IconButton::Icon::Next, "Next band" };
    juce::Label bandNum;

    juce::Slider freq, gain, q, range, att, rel, dur;
    juce::Label freqL, gainL, qL, thrL, rangeL, attL, relL, sensL, durL, ratioL, kneeL, lookL, thrV, sensV;

    std::unique_ptr<SliderAtt> freqA, gainA, qA, thrA, rangeA, attA, relA, ratioA, kneeA, lookA, sensA, durA;
    std::unique_ptr<ComboAtt> slopeA, chanA;
    std::unique_ptr<ButtonAtt> bypassA, scA, autoA;
};
