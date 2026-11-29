#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/LookAndFeel.h"
#include "UI/Widgets.h"
#include "UI/EQDisplay.h"
#include "UI/BandPanel.h"

class StructQAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit StructQAudioProcessorEditor (StructQAudioProcessor&);
    ~StructQAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void onFrame();
    int lastModeKey = -1;

    void positionPanel (bool animate);
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& text, double defaultValue, int textW = 48);
    void showAnalyzerMenu();
    void updateABButtons();

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    StructQAudioProcessor& proc;
    sq::StructQLookAndFeel lnf;
    sq::StructQLookAndFeel preampLnf;   // preamp knobs: always analog (desk model or tape)

    EQDisplay display;
    BandPanel panel;
    juce::TooltipWindow tooltips { this, 700 };

    // header
    sq::IconButton undoBtn { sq::IconButton::Icon::Undo, "Undo" }, redoBtn { sq::IconButton::Icon::Redo, "Redo" };
    juce::TextButton aBtn { "A" }, bBtn { "B" };
    sq::IconButton copyBtn { sq::IconButton::Icon::Copy, "Copy current state to the other slot" };
    juce::TextButton tsBtn { "T/S Split" };
    juce::Slider sensSl, smoothSl, balSl;
    juce::Label sensLb, smoothLb, balLb;

    // footer (Pro-Q 4 placement: model | processing mode | preamp | analyzer | phase / auto gain | scale | output)
    juce::ComboBox modeBox;
    juce::TextButton anaBtn { "Analyzer" };
    juce::Slider driveSl, mixSl;
    juce::Label driveLb, mixLb, preampLb;
    sq::ValueLabel scaleVal, outVal;
    juce::ComboBox driveBox;
    juce::TextButton analogBtn { "Analog EQ" };
    sq::IconButton autoBtn { sq::IconButton::Icon::AutoGain, "Auto Gain" }, invBtn { sq::IconButton::Icon::PhaseInv, "Phase Invert" };

    std::unique_ptr<SliderAtt> sensA, smoothA, balA, scaleA, driveA, mixA, outA;
    std::unique_ptr<ComboAtt> modeA, driveTypeA;
    std::unique_ptr<ButtonAtt> autoA, invA, analogA, tsA;

    juce::Rectangle<int> headerArea, footerArea, meterArea, driveArea, deskArea;
    juce::String analyzerText;
    void updateAnalyzerText();
    float meterValue = 0.0f;
    float panelX = -1.0f, panelY = -1.0f, panelAlpha = 0.0f;
    int panelBand = -1;
    int deskStyle = -1, preampStyle = -1;

    juce::VBlankAttachment vblank { this, [this] { onFrame(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StructQAudioProcessorEditor)
};
