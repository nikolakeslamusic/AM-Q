#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "SpectrumAnalyzer.h"

/**
    The main graph: full-bleed spectrum, band curves, draggable nodes, output meter.

    Mouse / keys:
      double-click empty  : new band            double-click node : delete band
      drag node           : freq + gain         shift-drag        : fine adjust
      shift-click node    : add to selection    drag empty area   : lasso select
      alt/option-drag     : solo (audition)     cmd/ctrl-click    : bypass band
      wheel               : Q (all selected)    right-click       : band menu
      arrows              : nudge freq / gain   delete            : delete selection
      cmd+Z / cmd+shift+Z : undo / redo         cmd+A             : select all
*/
class EQDisplay : public juce::Component
{
public:
    explicit EQDisplay (StructQAudioProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

    /** Called by the editor every frame. */
    void refresh();

    int getSelectedBand() const noexcept { return primary; }
    void setSelectedBand (int band);
    juce::Point<float> getNodePosition (int band) const;
    juce::Rectangle<float> getPlotArea() const;
    void deleteBand (int band);

    std::function<void (int)> onSelectionChanged;

    /** Selects the next / previous active band (by frequency). */
    void navigateBand (int direction);

private:
    struct CurveCache
    {
        bool valid = false;
        sq::BandParams params;
        float dyn = 0.0f, scale = 1.0f;
        std::vector<float> db, dbStatic;
    };

    float xForFreq (double f) const;
    double freqForX (float x) const;
    float yForDB (float db) const;
    float dbForY (float y) const;
    float yForSpec (float db) const;
    float displayRange() const;
    float gainScale() const;
    float displayGain (const sq::BandParams&) const;

    float raw (const juce::String& id) const;
    float bandValue (int band, const char* name) const;
    void setBandValue (int band, const char* name, float value);
    void beginGesture (int band, const char* name);
    void endGesture (int band, const char* name);
    void setBandValueWithGesture (int band, const char* name, float value);

    int hitTestNode (juce::Point<float>) const;
    int createBandAt (juce::Point<float>);
    juce::Point<float> rangeHandlePos (int band) const;
    int hitTestRange (juce::Point<float>) const;
    int rangeDragBand = -1, rangeHover = -1;
    float rangeGrabOffset = 0.0f;
    void startNodeDrag (int band);
    void showBandMenu (int band);
    void notifySelection();
    void clearSelection();
    int countSelected() const;

    void updateGeometry();
    void rebuildBackground();
    void updateCurveCache (int band, const sq::BandParams&, float dyn);

    void drawSpectrum (juce::Graphics&, juce::Rectangle<float>, const sq::SpectrumAnalyzer&, bool filled, bool peak, juce::Colour);
    void drawCurves (juce::Graphics&, juce::Rectangle<float>);
    void drawNodes (juce::Graphics&);
    void drawReadout (juce::Graphics&, int band);

    // node label (hover info box with power / solo / delete / menu, Pro-Q 4 placement)
    enum class LabelPart { None, Body, Power, Solo, Close, Menu, Shape };
    juce::Rectangle<float> labelBounds (int band) const;
    LabelPart labelPartAt (juce::Point<float>) const;
    void drawNodeLabel (juce::Graphics&, int band);
    void updateLabelBand (juce::Point<float>);
    int labelBand = -1;
    LabelPart labelHover = LabelPart::None, labelPressed = LabelPart::None;
    juce::uint32 soloPressMs = 0;
    bool soloWasOn = false;
    int soloSweepBand = -1;
    float soloSweepFreq = 1000.0f, soloSweepX = 0.0f;
    bool soloSwept = false;
    bool pendingCreate = false;
    juce::Point<float> pendingPos;
    void drawCursorInfo (juce::Graphics&, juce::Rectangle<float>);
    void drawMeter (juce::Graphics&);

    StructQAudioProcessor& proc;
    sq::SpectrumAnalyzer preAna, postAna, scAna;
    juce::TextButton rangeBtn;
    void showRangeMenu();
    float analyzerRange() const;

    // selection / interaction
    std::array<bool, sq::kNumBands> sel {};
    int primary = -1, hover = -1;
    bool dragging = false, lassoActive = false, soloByDrag = false;
    juce::Point<float> dragAnchor, dragAccum, lastMouse, cursor, lassoStart;
    juce::Rectangle<float> lassoRect;
    std::array<float, sq::kNumBands> startFreq {}, startGain {};
    std::array<bool, sq::kNumBands> startHasGain {};
    bool cursorInside = false;

    // animation
    std::array<float, sq::kNumBands> hoverAnim {};

    // geometry / caches
    std::vector<float> xs;
    std::vector<double> ws;
    int curveCount = 0;
    double geomFs = 0.0;
    float geomWidth = -1.0f;
    std::array<CurveCache, sq::kNumBands> cache;
    juce::Image background;
    int bgTheme = -1;
    float bgRange = -1.0f, bgScale = 0.0f;

    float meterLevel[2] { -100.0f, -100.0f }, meterHold[2] { -100.0f, -100.0f };
    int holdCounter[2] { 0, 0 };

    static constexpr double fMin = 10.0, fMax = 30000.0;
    static constexpr float specTop = 0.0f;
    static constexpr float meterWidth = 20.0f;
};
