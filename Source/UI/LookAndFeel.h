#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace sq
{
namespace Colours
{
    // current palette (set per paint from the component's desk style - see applyTheme)
    inline juce::Colour background   { 0xff0d0809 };
    inline juce::Colour bar          { 0xff1b1314 };
    inline juce::Colour panel        { 0xff1f1617 };
    inline juce::Colour panelLight   { 0xff2e2224 };
    inline juce::Colour outline      { 0xff45302f };
    inline juce::Colour text         { 0xfff1e5d4 };
    inline juce::Colour textDim      { 0xffa48f86 };
    inline juce::Colour accent       { 0xffe23a4b };
    inline juce::Colour accentDark   { 0xff8e1c2a };
    inline juce::Colour lamp         { 0xffff4a4a };
    inline juce::Colour transient    { 0xffffb35c };
    inline juce::Colour sustain      { 0xff63d3c6 };
    inline juce::Colour metalLight   { 0xff3a2e2d };
    inline juce::Colour metalDark    { 0xff171112 };
    inline juce::Colour metal        { 0xff2a1e1f };   // header / footer / panel strip
    inline juce::Colour plotTop      { 0xff1e1315 };   // analyzer background
    inline juce::Colour plotBottom   { 0xff070404 };
    inline juce::Colour popup        { 0xf41a1213 };
}

/** Knob style: Digital when the EQ is in digital mode, otherwise the selected console model. */
enum class DeskStyle { SSL = 0, Neve, EMI, Tape, Digital };

/** Switch the global palette to a desk theme (Digital = crimson). */
void applyTheme (DeskStyle);
/** Apply the theme of the look-and-feel this component uses (call first in paint()). */
void applyThemeFor (juce::Component&);
/** Desk style of the palette currently applied. */
DeskStyle currentTheme() noexcept;
bool isAnalogTheme() noexcept;
/** Recessed bezel (window into the console face) around an area - analog themes. */
void drawBezel (juce::Graphics&, juce::Rectangle<float> area);
/** Engraved groove line across a panel (analog themes). */
void drawGroove (juce::Graphics&, float x0, float x1, float y);

juce::Colour bandColour (int band);
juce::Font uiFont (float height, bool bold = false);

/** Brushed-metal strip with fine grain (header / footer / panels). */
void drawBrushedMetal (juce::Graphics&, juce::Rectangle<float> area, juce::Colour base, float cornerRadius = 0.0f);
void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius);

class StructQLookAndFeel : public juce::LookAndFeel_V4
{
public:
    StructQLookAndFeel();

    void setDeskStyle (DeskStyle s) { style = s; applyTheme (s); applyColours(); }
    DeskStyle getDeskStyle() const noexcept { return style; }

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (12.5f); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    juce::Font getPopupMenuFont() override { return uiFont (13.0f); }
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;

    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getLabelFont (juce::Label&) override { return uiFont (11.0f); }

private:
    void applyColours();
    void drawScale (juce::Graphics&, float cx, float cy, float r, float start, float end, int ticks, juce::Colour);
    void knobSSL  (juce::Graphics&, float cx, float cy, float r, float angle, juce::Colour cap, bool enabled);
    void knobNeve (juce::Graphics&, float cx, float cy, float r, float angle, juce::Colour cap, bool enabled);
    void knobEMI  (juce::Graphics&, float cx, float cy, float r, float angle, juce::Colour cap, bool enabled);
    void knobTape (juce::Graphics&, float cx, float cy, float r, float angle, juce::Colour cap, bool enabled);
    void knobDigital (juce::Graphics&, float cx, float cy, float radius, float angle, float startAngle, float endAngle, float fromAngle, juce::Colour cap, bool enabled);

    DeskStyle style = DeskStyle::Digital;
};
} // namespace sq
