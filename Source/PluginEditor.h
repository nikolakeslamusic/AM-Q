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
    void paintFace (juce::Graphics&);     // all that never moves
    juce::Image face;
    int faceConsole = -1;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override { proc.undoManager.wheelTouched(); }

private:
    void onFrame();

    void positionPanel (bool animate);
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& text, double defaultValue, int textW);
    void selectConsole (int index);   // 0 = off, 1.. = desk model
    void showAnalyzerMenu();
    void showConsoleMenu();
    void showPresetMenu();
    void stepPreset (int delta);
    void updatePresetName();
    void updateABButtons();

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    StructQAudioProcessor& proc;
    sq::StructQLookAndFeel lnf;

    EQDisplay display;
    BandPanel panel;
    sq::LevelMeter meter;
    juce::TooltipWindow tooltips { this, 700 };

    // header
    juce::TextButton aBtn { "A" }, bBtn { "B" }, copyBtn { "Copy" }, undoBtn { "Undo" }, redoBtn { "Redo" };
    juce::TextButton prevBtn, presetBtn, nextBtn;
    juce::String presetShown { "?" };
    juce::TextButton tsBtn { "T/S Split" };
    juce::TextButton infoBtn { "i" };

    /** What AM-Q is, its version and its maker. Covers the window while open: any click closes it. */
    struct InfoBox : juce::Component
    {
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override { setVisible (false); }
    } infoBox;
    juce::Slider sensSl, smoothSl, balSl;
    juce::Label sensLb, smoothLb, balLb;

    // footer
    juce::TextButton consoleBtn;
    sq::MiniKnob driveSl { "Drive" }, trimSl { "Trim" }, mixSl { "Mix" };
    sq::VuMeter vu;   // console output, only in the console modes
    juce::ComboBox osBox, modeBox;
    juce::TextButton orderBtn, anaBtn { "Analyzer" }, autoBtn { "Auto Gain" }, invBtn;
    sq::ValueLabel scaleVal, outVal;

    std::unique_ptr<SliderAtt> sensA, smoothA, balA, scaleA, driveA, trimA, mixA, outA;
    std::unique_ptr<ComboAtt> modeA;
    std::unique_ptr<juce::ParameterAttachment> osA;
    std::unique_ptr<ButtonAtt> autoA, invA, tsA, orderA;

    static constexpr int headerH = 44, footerH = 34, meterW = 68;
    juce::String analyzerText;
    void updateAnalyzerText();
    float panelX = -1.0f, panelY = -1.0f, panelAlpha = 0.0f;
    int panelBand = -1;
    int console = -1;
    double lastFrame = 0.0;
    int skippedFrames = 0;
    juce::uint64 lastSettings = 0;

    juce::VBlankAttachment vblank { this, [this] { onFrame(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StructQAudioProcessorEditor)
};
