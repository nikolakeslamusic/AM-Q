#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeel.h"
#include "../DSP/FilterTypes.h"

namespace sq
{
/** Draws a small icon of a filter shape into the given area. */
void drawFilterShapeIcon (juce::Graphics&, juce::Rectangle<float> area, FilterType type, juce::Colour colour, float thickness);

/** Toggle button that shows a filter-shape icon. */
class ShapeButton : public juce::Button
{
public:
    explicit ShapeButton (FilterType t);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void setAccent (juce::Colour c) { accent = c; repaint(); }

private:
    FilterType type;
    juce::Colour accent { 0xfff1d56b };
};

/** Small icon button (power / close). */
class IconButton : public juce::Button
{
public:
    enum class Icon { Power, Close, Solo, Undo, Redo, Copy, Gear, Prev, Next, PhaseInv, AutoGain };
    IconButton (Icon i, const juce::String& name);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void setAccent (juce::Colour c) { accent = c; repaint(); }

private:
    Icon icon;
    juce::Colour accent { 0xfff1d56b };
};

/** Drop-down button showing the current filter-shape icon; opens an icon menu. */
class ShapeSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    ShapeSelector();
    void setShape (FilterType t) { if (t != shape) { shape = t; repaint(); } }
    void setAccent (juce::Colour c) { accent = c; repaint(); }
    std::function<void (FilterType)> onChange;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

private:
    FilterType shape = FilterType::Bell;
    juce::Colour accent { 0xfff1d56b };
};

/** Compact value field (like a number box): drag up/down to change, double-click to reset,
    shows the parameter text. Used for bare values (scale, output). */
class ValueLabel : public juce::Slider
{
public:
    ValueLabel();
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent& e) override { juce::Slider::mouseEnter (e); repaint(); }
    void mouseExit (const juce::MouseEvent& e) override  { juce::Slider::mouseExit (e); repaint(); }
    juce::Justification justification = juce::Justification::centred;
};

/** Footer knob: drag to change, double-click to type a value. */
class MiniKnob : public juce::Slider
{
public:
    explicit MiniKnob (const juce::String& name);
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::function<void()> onType;   // called before a typed value is set

private:
    std::unique_ptr<juce::TextEditor> editor;
};

/** Output meter on the right, 0 to -48 dB, drawn like the meters of the selected console. */
class LevelMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    LevelMeter();
    void push (float leftDB, float rightDB, int frames);   // frames: screen refreshes since the last call
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { maxPeak = -100.0f; repaint(); }

    /** Space above the bars (peak value in Digital, channel names on the consoles). */
    static constexpr int topSpace = 20;

private:
    float level[2] { -100.0f, -100.0f }, hold[2] { -100.0f, -100.0f }, maxPeak = -100.0f;
    int holdCounter[2] { 0, 0 };
    int shown[4] { -1, -1, -1, -1 };

    void paintLamps (juce::Graphics&, juce::Rectangle<float>, bool on);
    juce::Image lampsOff, lampsOn, peakPicture, barFill;
    juce::String peakText;
    DeskStyle lampStyle = DeskStyle::Digital;
};

/** Needle meter of the console saturation: same scale and movement as the one on the reference. */
class VuMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    VuMeter();
    void push (float left, float right);   // peak since the last call (linear), call every frame
    void paint (juce::Graphics&) override;

private:
    float level[2] { 0.0f, 0.0f };
    int shown[2] { 0, 0 };
    double lastTime = 0.0;

    void paintDial (juce::Graphics&);     // all but the needles
    juce::Image dial;
    DeskStyle dialStyle = DeskStyle::Digital;
};

/** Small bar with its value printed on it: drag to change, double-click to reset. */
class BarSlider : public juce::Slider
{
public:
    BarSlider();
    void paint (juce::Graphics&) override;
};

/** Threshold on a lane that shows the level the band hears. */
class ThresholdSlider : public juce::Slider
{
public:
    ThresholdSlider();
    void setFill() { fill = true; }        // the lane is filled up to the key
    void setLevel (float dB) { dB = std::round (dB * 2.0f) * 0.5f; if (dB != level) { level = dB; repaint(); } }
    void paint (juce::Graphics&) override;

private:
    float level = -100.0f;
    bool fill = false;
};

/** Upright tab on the side of the panel that opens and closes a drawer. */
class SideTab : public juce::Button
{
public:
    explicit SideTab (const juce::String& name) : juce::Button (name) {}
    void setSide (bool isOnLeft) { left = isOnLeft; repaint(); }
    void set (bool isOpen, bool isInUse) { if (open != isOpen || inUse != isInUse) { open = isOpen; inUse = isInUse; repaint(); } }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool open = false, inUse = false, left = false;
};

/** Segmented selector. */
class SegmentedControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentedControl (juce::StringArray items, juce::Array<juce::Colour> colours = {});

    void setSelected (int index, bool notify);
    int getSelected() const noexcept { return selected; }
    std::function<void (int)> onChange;
    void setVertical() { vertical = true; }
    void setWeights (juce::Array<float> w) { weights = std::move (w); repaint(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    int indexAt (juce::Point<float>) const;
    juce::Rectangle<float> segmentBounds (int index, juce::Rectangle<float> area) const;
    juce::StringArray items;
    juce::Array<float> weights;
    juce::Array<juce::Colour> colours;
    int selected = 0, hover = -1;
    bool vertical = false;
};
} // namespace sq
