#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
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
    juce::Colour accent { 0xffe23a4b };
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
    juce::Colour accent { 0xffe23a4b };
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
    juce::Colour accent { 0xffe23a4b };
};

/** Compact value field (like a number box): drag up/down to change, double-click to reset,
    shows the parameter text. Used where Pro-Q style layouts show bare values (scale, output). */
class ValueLabel : public juce::Slider
{
public:
    ValueLabel();
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent& e) override { juce::Slider::mouseEnter (e); repaint(); }
    void mouseExit (const juce::MouseEvent& e) override  { juce::Slider::mouseExit (e); repaint(); }
    juce::Justification justification = juce::Justification::centred;
};

/** Pill-shaped segmented selector. */
class SegmentedControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentedControl (juce::StringArray items, juce::Array<juce::Colour> colours = {});

    void setSelected (int index, bool notify);
    int getSelected() const noexcept { return selected; }
    std::function<void (int)> onChange;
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
};
} // namespace sq
