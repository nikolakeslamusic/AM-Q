#include "PluginEditor.h"
using namespace sq;

static constexpr float vuScale = 1.75f;

AMConsoleEditor::AMConsoleEditor (AMConsoleProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      driveA (p.apvts, "drive", drive), trimA (p.apvts, "trim", trim), mixA (p.apvts, "mix", mix),
      osA (*p.apvts.getParameter ("quality"), [this] (float v) { os.setSelectedId (juce::roundToInt (v) + 1, juce::dontSendNotification); }),
      deskA (*p.apvts.getParameter ("desk"), [this] (float v) { showDesk (juce::roundToInt (v)); })
{
    setLookAndFeel (&lnf);
    const auto names = p.apvts.getParameter ("desk")->getAllValueStrings();
    for (int i = 0; i < 3; ++i)
    {
        desks[i].setButtonText (names[i]);
        desks[i].onClick = [this, i] { deskA.setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (desks[i]);
    }
    const auto knob = [this] (juce::Slider& s, double def, juce::int64 cap, const char* tip)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 16);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.222f, juce::MathConstants<float>::pi * 2.778f, true);
        s.setMouseDragSensitivity (200);
        s.setDoubleClickReturnValue (true, def);
        s.getProperties().set (capColour, cap);
        s.setTooltip (tip);
        addAndMakeVisible (s);
    };
    knob (drive, 0.0, 0xff7a5a3a, "Console drive (0 = the desk's own colour)");
    knob (trim, 0.0, 0xffc9c3b2, "Output level after the drive");
    knob (mix, 100.0, 0xff35608a, "Dry / wet");

    os.addItem ("OS Off", 4);
    os.addItemList ({ "4x", "8x", "16x" }, 1);
    os.setTooltip ("Oversampling");
    os.onChange = [this] { osA.setValueAsCompleteGesture ((float) os.getSelectedId() - 1.0f); };
    addAndMakeVisible (os);
    addAndMakeVisible (vu);
    vu.setTransform (juce::AffineTransform::scale (vuScale));

    osA.sendInitialUpdate();
    deskA.sendInitialUpdate();
    setSize (420, 306);
}

void AMConsoleEditor::showDesk (int index)
{
    if (std::exchange (desk, index) == index) return;
    lnf.setDeskStyle ((DeskStyle) index);
    for (int i = 0; i < 3; ++i) desks[i].setToggleState (i == index, juce::dontSendNotification);
    face = {};
    sendLookAndFeelChange();
    repaint();
}

void AMConsoleEditor::onFrame()
{
    vu.push (proc.takePeak (0), proc.takePeak (1));
}

void AMConsoleEditor::paint (juce::Graphics& g)
{
    drawKept (g, face, getLocalBounds(), true, [this] (juce::Graphics& f)
    {
        applyThemeFor (*this);
        drawFace (f, getLocalBounds().toFloat());
        f.setColour (Colours::text);
        f.setFont (uiFont (20.0f, true).withExtraKerningFactor (0.08f));
        crispText (f, "AM CONSOLE", { 20.0f, 9.0f, 220.0f, 28.0f }, juce::Justification::centredLeft);
        f.setFont (uiFont (11.6f).withExtraKerningFactor (0.08f));
        const auto name = [&] (const juce::Slider& s, const char* t) { crispText (f, t, s.getBounds().toFloat().withHeight (14.0f).translated (0.0f, -14.0f), juce::Justification::centred); };
        name (drive, "DRIVE"); name (trim, "TRIM"); name (mix, "MIX");
    });
}

void AMConsoleEditor::resized()
{
    os.setBounds (330, 11, 72, 24);
    vu.setBounds (juce::Rectangle<int> (juce::roundToInt (18 / vuScale), juce::roundToInt (46 / vuScale), juce::roundToInt (384 / vuScale), 36));
    for (int i = 0; i < 3; ++i) desks[i].setBounds (18 + i * 129, 124, 126, 26);
    trim.setBounds (24, 188, 104, 96);
    drive.setBounds (148, 172, 124, 124);
    mix.setBounds (292, 188, 104, 96);
}
