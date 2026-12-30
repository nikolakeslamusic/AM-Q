#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace sq
{
namespace Colours
{
    // current palette (set per paint from the component's desk style - see applyTheme)
    inline juce::Colour background   { 0xff15181b };
    inline juce::Colour outline      { 0xff2a2f34 };
    inline juce::Colour text         { 0xffc9ced2 };   // printing on the face plate
    inline juce::Colour textDim      { 0xff7d868d };
    inline juce::Colour value        { 0xffffffff };   // knob values
    inline juce::Colour accent       { 0xfff1d56b };
    inline juce::Colour transient    { 0xffffb35c };
    inline juce::Colour sustain      { 0xff63d3c6 };
    inline juce::Colour faceTop      { 0xff15181b };   // face plate
    inline juce::Colour faceBottom   { 0xff15181b };
    inline juce::Colour edge         { 0xff2a2f34 };   // lit edge of the face plate
    inline juce::Colour keyTop       { 0xff262b30 };   // keys (buttons)
    inline juce::Colour keyBottom    { 0xff262b30 };
    inline juce::Colour keyOnTop     { 0xff4a5057 };
    inline juce::Colour keyOnBottom  { 0xff4a5057 };
    inline juce::Colour keyInk       { 0xffaeb6bc };
    inline juce::Colour keyInkOn     { 0xffffffff };
    // the graph and the menus look the same in every mode
    inline const juce::Colour plotTop    { 0xff1c2126 };
    inline const juce::Colour plotBottom { 0xff12161a };
    inline const juce::Colour popup      { 0xf4181b1f };
    inline const juce::Colour popupText  { 0xffe4e7e9 };
}

/** Look of the plugin: the selected console, or Digital while the saturation is off. */
enum class DeskStyle { British = 0, ClassA, Abbey, Digital };

/** Switch the global palette to a desk theme. */
void applyTheme (DeskStyle);
/** Apply the theme of the look-and-feel this component uses (call first in paint()). */
void applyThemeFor (juce::Component&);
/** Desk style of the palette currently applied. */
DeskStyle currentTheme() noexcept;
bool isAnalogTheme() noexcept;
/** Colours of the graph. Only the line follows the desk, the ground is the same in every mode. */
struct GraphColours { juce::Colour line, top, bottom; };
GraphColours graphColours (DeskStyle);

juce::Colour bandColour (int band);
juce::Font uiFont (float height, bool bold = false);
/** Like Graphics::drawText, but the letters stand exactly on a row of pixels: sharp on every screen. */
void crispText (juce::Graphics&, const juce::String&, juce::Rectangle<float> area, juce::Justification);

/** Draws a picture that is painted only once, until it is cleared or the size or the screen changes. */
void drawKept (juce::Graphics&, juce::Image& kept, juce::Rectangle<int> bounds, bool opaque, const std::function<void (juce::Graphics&)>& paint);

/** Face plate of the current desk (painted steel, brushed aluminium or flat dark). */
void drawFace (juce::Graphics&, juce::Rectangle<float> area, float cornerRadius = 0.0f);
/** A key (button) of the current desk with its printing; arrow = drop-down. */
void drawKey (juce::Graphics&, juce::Rectangle<float> area, const juce::String& text, bool on, bool enabled,
              bool highlighted, bool down, bool arrow = false);

/** Footer strip in the colours of the desk; the saturation part (from tabLeft to tabRight) is sunk. */
void drawShelf (juce::Graphics&, juce::Rectangle<float> area, float tabLeft, float tabRight);
/** Colour of the printing on the footer strip. */
juce::Colour shelfInk();
/** The AM-Q sign: a Q with an EQ curve running through it, 26 x 26. */
void drawLogo (juce::Graphics&, float x, float y);

/** Footer button property: printed on the strip without a box (1), with a lamp above (2). */
inline const juce::Identifier onShelf { "onShelf" };
/** Slider property: colour of the cap on the British E knobs. */
inline const juce::Identifier capColour { "cap" };
/** Slider property: arc of the Digital knobs starts at the centre. */
inline const juce::Identifier bipolar { "bipolar" };
/** Slider property: small knob with its name and value printed next to it. */
inline const juce::Identifier inlineName { "inlineName" };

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
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override {}   // printed by drawKey

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (12.5f); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    juce::Font getPopupMenuFont() override { return uiFont (14.0f); }
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;

    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }

private:
    void applyColours();
    void drawKnob (juce::Graphics&, juce::Point<float> centre, float radius, float angle, juce::Colour cap);

    DeskStyle style = DeskStyle::Digital;
};
} // namespace sq
