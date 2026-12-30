#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "SpectrumAnalyzer.h"
#include "LookAndFeel.h"

/**
    The main graph: full-bleed spectrum, band curves, draggable nodes, output meter.

    Mouse / keys:
      click empty         : new band, its shape depends on the place (with a selection: deselect)
      double-click empty  : new band, selected                  cmd-click empty     : new band
      drag the curve      : new band under the mouse            drag empty area     : select with a rectangle
      alt while creating  : dynamic band                        double-click node   : type values
      drag node           : freq + gain (cuts: freq + Q)        cmd-drag            : freq + Q
      shift-drag / wheel  : fine                                alt-drag            : one direction only
      cmd-click node      : add to selection                    shift-click node    : select up to here
      alt-click node      : disable / enable                    cmd-alt / alt-shift : next shape / next slope
      wheel               : Q (cuts: slope)                     cmd / alt wheel     : gain / dynamic range
      right-click         : menu                                arrows, delete, cmd+Z, cmd+shift+Z, cmd+A
*/
class EQDisplay : public juce::Component
{
public:
    explicit EQDisplay (StructQAudioProcessor&);
    ~EQDisplay() override
    {
        proc.undoManager.getSelection = nullptr;
        proc.undoManager.setSelection = nullptr;
        setLookAndFeel (nullptr);
    }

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
    void refresh (int frames, juce::uint64 settings);   // screen refreshes since the last call, fingerprint of all parameters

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
        std::vector<float> db, dbStatic, dbRange;
        std::vector<std::complex<double>> still, far;       // the filter at rest and at the end of the dynamic range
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
    juce::uint64 lastPicture = 0;
    float bandValue (int band, const char* name) const;
    void setBandValue (int band, const char* name, float value);
    void beginGesture (int band, const char* name);
    void endGesture (int band, const char* name);
    void setBandValueWithGesture (int band, const char* name, float value);

    int hitTestNode (juce::Point<float>) const;
    /** The band a click at this place makes. */
    struct NewBand { sq::FilterType type; float freq, gain, q; };
    NewBand newBandAt (juce::Point<float>) const;
    int createBand (const NewBand&, bool dynamic);
    float curveY (float x) const;                       // the overall curve
    bool nearCurve (juce::Point<float>, float distance) const;
    int areaBandAt (juce::Point<float>) const;          // band whose coloured area is here
    bool previewShown() const;
    void drawPreview (juce::Graphics&, juce::Rectangle<float>);
    void fitDisplayRange (float gainDB);
    juce::Point<float> rangeHandlePos (int band) const;
    int hitTestRange (juce::Point<float>) const;
    int rangeDragBand = -1, rangeHover = -1;
    float rangeStart = 0.0f;
    void startNodeDrag (int band);
    void startValueDrag (int band, const juce::MouseEvent&);
    void dragValue (const juce::MouseEvent&);
    const char* valueName = nullptr;                    // the number of the label that is held
    bool valueReset = false, valueMoving = false;
    juce::Time lastValueTime;
    std::array<bool, sq::kNumBands> valueBands {};
    void showBandMenu (int band);
    void setMode (int band, int mode);
    void showEmptyMenu();
    void copyBands (bool onlySelected);
    void pasteBands();
    void notifySelection();
    void clearSelection();
    int countSelected() const;

    void updateGeometry();
    void rebuildBackground();
    void updateCurveCache (int band, const sq::BandParams&, float dyn);

    juce::Path drawSpectrum (juce::Graphics&, juce::Rectangle<float>, const sq::SpectrumAnalyzer&, bool peak, juce::Colour area) const;
    void makeFades (juce::Rectangle<float>);
    void drawNodes (juce::Graphics&);

    // node label (hover info box with power / solo / delete / menu)
    enum class LabelPart { None, Body, Power, Solo, Close, Menu, Shape };
    juce::Rectangle<float> labelBounds (int band) const;
    LabelPart labelPartAt (juce::Point<float>) const;
    void drawNodeLabel (juce::Graphics&, int band);
    void updateLabelBand (juce::Point<float>);
    int labelBand = -1, areaHover = -1;

    // strip of filter shapes under the label
    bool stripOpen() const;
    bool stripHoverShown() const { return stripOpen() && stripHover >= 0; }
    juce::Rectangle<float> stripBounds() const;
    int stripCellAt (juce::Point<float>) const;
    void chooseFromStrip (int cell);
    void drawStrip (juce::Graphics&);
    juce::Rectangle<float> stripCellBounds (int cell) const;
    int modeOf (int band) const;                        // Static, Dynamic, Transient, Sustain
    int stripBand = -1, stripHover = -1;
    juce::uint32 stripMs = 0;
    bool stripPress = false;            // the current press belongs to the strip
    LabelPart labelHover = LabelPart::None, labelPressed = LabelPart::None;
    juce::uint32 soloPressMs = 0;
    bool soloWasOn = false;
    int soloSweepBand = -1;
    float soloSweepFreq = 1000.0f, soloSweepX = 0.0f;
    bool soloSwept = false;
    enum class Press { None, Empty, Curve, Node };
    Press press = Press::None;                          // what the mouse button went down on, until it moves
    juce::Point<float> pressPos;
    int pressBand = -1, lastCreated = -1;
    juce::uint32 lastCreatedMs = 0;
    bool pullFreq = false, addedOnDown = false, hadSelection = false;

    // typing values into the label
    juce::TextEditor entry;
    int entryBand = -1, entryRow = 0;
    void openEntry (int band, int row);
    void closeEntry (bool apply);
    void drawCursorInfo (juce::Graphics&, juce::Rectangle<float>);

    StructQAudioProcessor& proc;
    sq::StructQLookAndFeel plotLnf;   // stays Digital: the graph looks the same with every console
    sq::SpectrumAnalyzer preAna, postAna, scAna;
    juce::TextButton rangeBtn;
    void showRangeMenu();
    float analyzerRange() const;

    // selection / interaction
    std::array<bool, sq::kNumBands> sel {};
    int primary = -1, hover = -1;
    bool dragging = false, lassoActive = false;
    juce::Point<float> dragAnchor, lastMouse, cursor, lassoStart;
    float dragX = 0.0f, dragGain = 0.0f, dragQ = 0.0f, dragPerDB = 1.0f;
    juce::Point<float> dragTravel;
    static constexpr float zeroAt = 0.3644f, rangeHeight = 0.348f;     // 0 dB line and display range
    float slopeWheel = 0.0f;
    std::array<bool, sq::kNumBands> wheelTargets {};
    juce::uint32 mouseUpMs = 0, slopeWheelMs = 0, slopeStepMs = 0;
    juce::Rectangle<float> lassoRect;
    std::array<float, sq::kNumBands> startFreq {}, startGain {}, startQ {};
    std::array<bool, sq::kNumBands> startHasGain {};
    bool cursorInside = false;

    // animation
    std::array<float, sq::kNumBands> hoverAnim {};

    // geometry / caches
    std::vector<float> xs;
    std::vector<double> ws;
    int curveCount = 0;
    std::vector<float> total;          // the overall curve in dB
    static constexpr double curveFs = 768000.0;   // the curves are drawn as the ideal filters, also above half the project's sample rate
    float geomWidth = -1.0f;
    std::array<CurveCache, sq::kNumBands> cache;
    juce::Image background, areaFade, lineFade, bandLayer, overlay;
    double lastPictureTime = 0.0;
    bool overlayChanged = true, layersLive = false;
    float overlayPixels = 0.0f;
    sq::DeskStyle overlayDesk = sq::DeskStyle::Digital;
    void drawBands (juce::Graphics&, juce::Rectangle<float>);       // the curves of the bands
    void drawOverall (juce::Graphics&, juce::Rectangle<float>);     // the overall curve: moves with the dynamics
    void drawOverlay (juce::Graphics&, juce::Rectangle<float>);     // nodes, labels
    std::vector<int> drawingOrder() const;
    juce::Path curvePath (const std::vector<float>& dB, juce::Rectangle<float>) const;

    // what the picture shows glides to the values: a jump of a setting or of the dynamics becomes a movement
    struct Shown { bool valid = false; sq::BandParams params; float dyn = 0.0f, dynLead = 0.0f; };
    std::array<Shown, sq::kNumBands> shown;
    double lastGlide = 0.0;
    enum class Glide { None, Dynamics, Settings };
    Glide glide();
    sq::BandParams shownParams (int band) const;
    void repaint() { overlayChanged = true; Component::repaint(); }
    float bgRange = -1.0f, bgScale = 0.0f, bgPixels = 0.0f;
    sq::DeskStyle desk = sq::DeskStyle::Digital;   // gives the colours of the graph

    static constexpr double fMin = 10.0, fMax = 30000.0;
    static constexpr float specTop = 0.0163f, specHeight = 0.895f;      // 0 dB and the range of the analyzer
};
