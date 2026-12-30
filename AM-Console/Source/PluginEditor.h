#pragma once

#include "PluginProcessor.h"
#include "UI/Widgets.h"

class AMConsoleEditor : public juce::AudioProcessorEditor
{
public:
    explicit AMConsoleEditor (AMConsoleProcessor&);
    ~AMConsoleEditor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void onFrame();
    void showDesk (int index);

    AMConsoleProcessor& proc;
    sq::StructQLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 700 };
    juce::TextButton desks[3];
    juce::Slider drive, trim, mix;
    juce::ComboBox os;
    sq::VuMeter vu;
    juce::Image face;
    int desk = -1;

    juce::AudioProcessorValueTreeState::SliderAttachment driveA, trimA, mixA;
    juce::ParameterAttachment osA, deskA;
    juce::VBlankAttachment vblank { this, [this] { onFrame(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AMConsoleEditor)
};
