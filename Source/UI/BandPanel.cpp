#include "BandPanel.h"
#include "LookAndFeel.h"

using namespace sq;

BandPanel::BandPanel (StructQAudioProcessor& p) : proc (p)
{
    setOpaque (false);

    shapeSel.onChange = [this] (FilterType t) { setChoice ("type", (int) t); };
    addAndMakeVisible (shapeSel);

    slopeBox.addItemList (slopeNames(), 1);
    slopeBox.setTooltip ("Slope");
    slopeBox.getProperties().set ("flat", true);
    addAndMakeVisible (slopeBox);

    chanBox.addItemList (channelNames(), 1);
    chanBox.setTooltip ("Stereo placement");
    chanBox.getProperties().set ("flat", true);
    addAndMakeVisible (chanBox);

    placement.setWeights ({ 0.8f, 1.25f, 1.15f });
    placement.onChange = [this] (int i) { setChoice ("place", i); };
    placement.setTooltip ("T/S placement: which part of the signal this band processes");
    addChildComponent (placement);

    dynBtn.setClickingTogglesState (true);
    addAndMakeVisible (dynBtn);
    scBtn.setClickingTogglesState (true);
    scBtn.setTooltip ("Drive the dynamic EQ from the external side-chain input");
    addChildComponent (scBtn);

    bypassBtn.setClickingTogglesState (true);
    addAndMakeVisible (bypassBtn);

    delBtn.onClick = [this] { if (onDelete) onDelete(); };
    addAndMakeVisible (delBtn);
    prevBtn.onClick = [this] { if (onNavigate) onNavigate (-1); };
    nextBtn.onClick = [this] { if (onNavigate) onNavigate (1); };
    addAndMakeVisible (prevBtn);
    addAndMakeVisible (nextBtn);
    bandNum.setJustificationType (juce::Justification::centred);
    bandNum.setFont (uiFont (11.0f));
    bandNum.setColour (juce::Label::textColourId, Colours::textDim);
    bandNum.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (bandNum);

    setupKnob (freq, freqL, "FREQ", 1000.0);
    setupKnob (gain, gainL, "GAIN", 0.0);
    setupKnob (q, qL, "Q", 1.0);
    setupKnob (thr, thrL, "THRESHOLD", -30.0);
    setupKnob (range, rangeL, "RANGE", -6.0);
    for (auto* c : { (juce::Component*) &thr, (juce::Component*) &thrL, (juce::Component*) &range, (juce::Component*) &rangeL })
        c->setVisible (false);

    wingTitle.setText ("DYNAMIC", juce::dontSendNotification);
    wingTitle.setFont (uiFont (8.5f, true));
    wingTitle.setColour (juce::Label::textColourId, Colours::textDim);
    wingTitle.setInterceptsMouseClicks (false, false);
    addChildComponent (wingTitle);

    setSize (mainWidth, panelHeight);
}

BandPanel::~BandPanel()
{
    setBand (-1);
}

void BandPanel::setupKnob (juce::Slider& s, juce::Label& l, const juce::String& name, double def)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxAbove, false, 64, 13);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    s.setMouseDragSensitivity (200);
    s.setDoubleClickReturnValue (true, def);
    s.onDragStart = [this] { proc.undoManager.beginMouseGesture(); };
    addAndMakeVisible (s);
    l.setText (name, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setFont (uiFont (9.5f, true));
    l.setColour (juce::Label::textColourId, Colours::text.withAlpha (0.85f));
    l.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (l);
}

void BandPanel::setBand (int b)
{
    if (b == band && b >= 0) return;

    freqA.reset(); gainA.reset(); qA.reset(); thrA.reset(); rangeA.reset();
    slopeA.reset(); chanA.reset(); dynA.reset(); bypassA.reset(); scA.reset();

    band = b;
    if (b < 0) return;

    auto& s = proc.apvts;
    freqA  = std::make_unique<SliderAtt> (s, ID::band (b, "freq"), freq);
    gainA  = std::make_unique<SliderAtt> (s, ID::band (b, "gain"), gain);
    qA     = std::make_unique<SliderAtt> (s, ID::band (b, "q"), q);
    thrA   = std::make_unique<SliderAtt> (s, ID::band (b, "thr"), thr);
    rangeA = std::make_unique<SliderAtt> (s, ID::band (b, "range"), range);
    slopeA = std::make_unique<ComboAtt>  (s, ID::band (b, "slope"), slopeBox);
    chanA  = std::make_unique<ComboAtt>  (s, ID::band (b, "chan"), chanBox);
    dynA    = std::make_unique<ButtonAtt> (s, ID::band (b, "dyn"), dynBtn);
    bypassA = std::make_unique<ButtonAtt> (s, ID::band (b, "bypass"), bypassBtn);
    scA     = std::make_unique<ButtonAtt> (s, ID::band (b, "sc"), scBtn);

    const auto col = bandColour (b);
    for (auto* k : { &freq, &gain, &q, &thr, &range })
        k->setColour (juce::Slider::rotarySliderFillColourId, col);
    shapeSel.setAccent (col);
    bypassBtn.setAccent (col);
    dynBtn.setAccent (col);
    scBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff9a6a));
    bandNum.setText (juce::String (b + 1), juce::dontSendNotification);

    refreshFromParams();
    repaint();
}

void BandPanel::setChoice (const char* name, int index)
{
    if (band < 0) return;
    if (auto* p = proc.apvts.getParameter (ID::band (band, name)))
    {
        proc.undoManager.beginNewTransaction();
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
        p->endChangeGesture();
    }
    refreshFromParams();
}

bool BandPanel::refreshFromParams()
{
    if (band < 0) return false;
    const auto bp = proc.getBandParams (band);
    const bool tsOn = proc.apvts.getRawParameterValue (ID::tsOn)->load() > 0.5f;

    shapeSel.setShape (bp.type);
    placement.setSelected ((int) bp.pl, false);

    const bool hasGain = typeHasGain (bp.type);
    gain.setEnabled (hasGain);
    slopeBox.setEnabled (typeHasSlope (bp.type));
    dynBtn.setEnabled (hasGain);
    const bool dynOn = hasGain && bp.dyn;

    // wing: dynamic controls (when dynamic is on) and T/S placement (when the T/S split is on)
    const bool wantWing = dynOn || tsOn;
    for (auto* c : { (juce::Component*) &thr, (juce::Component*) &thrL, (juce::Component*) &range,
                     (juce::Component*) &rangeL, (juce::Component*) &scBtn, (juce::Component*) &wingTitle })
        c->setVisible (dynOn);
    placement.setVisible (tsOn);
    placement.setBounds (mainWidth + 2, dynOn ? 90 : 50, wingWidth - 14, dynOn ? 18 : 22);
    scBtn.setButtonText (bp.sc && dynOn && ! proc.isSidechainConnected() ? "SC?" : "SC");

    const float a = bp.bypass ? 0.45f : 1.0f;
    for (auto* c : { (juce::Component*) &freq, (juce::Component*) &gain, (juce::Component*) &q })
        c->setAlpha (a);

    if (wantWing != wing)
    {
        wing = wantWing;
        setSize (mainWidth + (wing ? wingWidth : 0), panelHeight);
        repaint();
        return true;
    }
    return false;
}

juce::Path BandPanel::outline() const
{
    // body with a gentle raised arch over the GAIN knob
    const float w = (float) mainWidth, h = (float) panelHeight, top = 14.0f, rad = 12.0f;
    juce::Path p;
    p.startNewSubPath (rad, top + 8.0f);
    p.quadraticTo (rad, top, rad + 10.0f, top);
    p.lineTo (w * 0.30f, top);
    p.cubicTo (w * 0.40f, top, w * 0.42f, 2.0f, w * 0.5f, 2.0f);
    p.cubicTo (w * 0.58f, 2.0f, w * 0.60f, top, w * 0.70f, top);
    p.lineTo (w - rad - 10.0f, top);
    p.quadraticTo (w - rad, top, w - rad, top + 8.0f);
    p.closeSubPath();
    juce::Path body;
    body.addRoundedRectangle (4.0f, top, w - 8.0f, h - top - 4.0f, rad);
    p.addPath (body);
    return p;
}

void BandPanel::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    const auto col = band >= 0 ? bandColour (band) : Colours::outline;
    const float h = (float) panelHeight;

    // wing (behind the body)
    if (wing)
    {
        auto wr = juce::Rectangle<float> ((float) mainWidth - 20.0f, 22.0f, (float) wingWidth + 14.0f, h - 30.0f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillRoundedRectangle (wr.translated (0.0f, 3.0f), 10.0f);
        drawBrushedMetal (g, wr, Colours::metal.darker (0.12f), 10.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawRoundedRectangle (wr, 10.0f, 1.0f);
    }

    juce::Path shape;
    shape.addRoundedRectangle (4.0f, 14.0f, (float) mainWidth - 8.0f, h - 18.0f, 12.0f);
    juce::Path arch;
    {
        const float w = (float) mainWidth;
        arch.startNewSubPath (w * 0.28f, 15.0f);
        arch.cubicTo (w * 0.40f, 15.0f, w * 0.42f, 3.0f, w * 0.5f, 3.0f);
        arch.cubicTo (w * 0.58f, 3.0f, w * 0.60f, 15.0f, w * 0.72f, 15.0f);
        arch.closeSubPath();
    }
    shape.addPath (arch);

    for (int i = 0; i < 5; ++i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.08f));
        g.fillPath (shape, juce::AffineTransform::translation (0.0f, 2.0f + (float) i));
    }
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (shape);
        drawBrushedMetal (g, shape.getBounds(), Colours::metal.brighter (0.03f), 0.0f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.strokePath (shape, juce::PathStrokeType (1.2f));

    // band colour tab on the arch
    g.setColour (col);
    g.fillRoundedRectangle ((float) mainWidth * 0.5f - 22.0f, 4.5f, 44.0f, 2.0f, 1.0f);

    if (wing && dynBtn.getToggleState())
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawHorizontalLine (84, (float) mainWidth + 2.0f, (float) (mainWidth + wingWidth) - 10.0f);
    }
}

void BandPanel::resized()
{
    // --- main body (Pro-Q 4 placement)
    bypassBtn.setBounds (5, 23, 22, 22);
    shapeSel.setBounds (4, 52, 84, 24);
    slopeBox.setBounds (8, 80, 76, 20);

    auto knob = [] (juce::Slider& s, juce::Label& l, int cx, int top, int size)
    {
        s.setBounds (cx - 32, top - 14, 64, size + 14);
        l.setBounds (cx - 32, top + size, 64, 13);
    };
    knob (freq, freqL, 132, 36, 54);
    knob (gain, gainL, 221, 24, 68);
    knob (q, qL, 309, 36, 54);

    dynBtn.setBounds (256, 30, 20, 20);
    dynBtn.toFront (false);

    prevBtn.setBounds (360, 23, 16, 20);
    bandNum.setBounds (375, 23, 16, 20);
    nextBtn.setBounds (390, 23, 16, 20);
    delBtn.setBounds (414, 23, 20, 20);

    chanBox.setBounds (354, 56, 82, 22);

    // --- wing
    const int wx = mainWidth;
    wingTitle.setBounds (wx + 2, 24, 100, 12);
    auto smallKnob = [] (juce::Slider& s, juce::Label& l, int x, int y)
    {
        s.setBounds (x, y, 58, 44);
        l.setBounds (x - 8, y + 44, 74, 11);
    };
    smallKnob (thr, thrL, wx + 2, 30);
    smallKnob (range, rangeL, wx + 62, 30);
    scBtn.setBounds (wx + 124, 46, 40, 20);
}
