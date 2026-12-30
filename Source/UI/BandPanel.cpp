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
    addAndMakeVisible (slopeBox);

    chanBox.addItemList (channelNames(), 1);
    chanBox.setTooltip ("Stereo placement");
    addAndMakeVisible (chanBox);

    placement.setWeights ({ 0.8f, 1.25f, 1.15f });
    placement.onChange = [this] (int i) { setChoice ("place", i); };
    placement.setTooltip ("T/S placement: which part of the signal this band processes");
    addChildComponent (placement);

    dynBtn.setClickingTogglesState (true);
    dynBtn.setTooltip ("Dynamic EQ");
    addAndMakeVisible (dynBtn);
    scBtn.setClickingTogglesState (true);
    scBtn.setTooltip ("Drive the dynamic EQ from the external side-chain input");
    addChildComponent (scBtn);

    bypassBtn.setClickingTogglesState (true);
    bypassBtn.setTooltip ("Bypass this band");
    addAndMakeVisible (bypassBtn);
    soloBtn.setTooltip ("Listen to this band only");
    soloBtn.onClick = [this] { proc.soloBand.store (proc.soloBand.load() == band ? -1 : band); };
    addAndMakeVisible (soloBtn);

    delBtn.onClick = [this] { if (onDelete) onDelete(); };
    addAndMakeVisible (delBtn);
    prevBtn.onClick = [this] { if (onNavigate) onNavigate (-1); };
    nextBtn.onClick = [this] { if (onNavigate) onNavigate (1); };
    addAndMakeVisible (prevBtn);
    addAndMakeVisible (nextBtn);
    bandNum.setJustificationType (juce::Justification::centred);
    bandNum.setFont (uiFont (13.0f));
    bandNum.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (bandNum);

    setupKnob (freq, freqL, "FREQ", 1000.0);
    setupKnob (gain, gainL, "GAIN", 0.0);
    setupKnob (q, qL, "Q", 1.0);
    setupKnob (thr, thrL, "THRESHOLD", -30.0);
    setupKnob (range, rangeL, "RANGE", -6.0);
    gain.getProperties().set (bipolar, true);
    freq.getProperties().set (capColour, (juce::int64) 0xff35608a);
    gain.getProperties().set (capColour, (juce::int64) 0xff3f7a54);
    thr.getProperties().set (capColour, (juce::int64) 0xff7a5a3a);
    for (auto* c : { (juce::Component*) &thr, (juce::Component*) &thrL, (juce::Component*) &range, (juce::Component*) &rangeL })
        c->setVisible (false);

    setSize (mainWidth, panelHeight);
    setBufferedToImage (true);   // the graph below repaints every frame, the panel does not have to
}

BandPanel::~BandPanel()
{
    setBand (-1);
}

void BandPanel::setupKnob (juce::Slider& s, juce::Label& l, const juce::String& name, double def)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 16);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.222f, juce::MathConstants<float>::pi * 2.778f, true);
    s.setMouseDragSensitivity (200);
    s.setDoubleClickReturnValue (true, def);
    s.onDragStart = [this] { proc.undoManager.beginMouseGesture(); };
    addAndMakeVisible (s);
    l.setText (name, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setFont (uiFont (11.6f).withExtraKerningFactor (0.08f));
    l.setBorderSize (juce::BorderSize<int> (0));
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
                     (juce::Component*) &rangeL, (juce::Component*) &scBtn })
        c->setVisible (dynOn);
    placement.setVisible (tsOn);
    placement.setBounds (mainWidth, dynOn ? 113 : 66, wingWidth - 22, 24);
    soloBtn.setToggleState (proc.soloBand.load() == band, juce::dontSendNotification);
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

void BandPanel::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    const bool analog = isAnalogTheme();
    const juce::Rectangle<float> body (8.0f, 4.0f, (float) mainWidth - 16.0f, 146.0f);

    auto plate = [&] (juce::Rectangle<float> r)
    {
        for (int i = 0; i < 6; ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.10f));
            g.fillRoundedRectangle (r.expanded (3.0f - (float) i * 0.6f).translated (0.0f, 4.0f), 11.0f);
        }
        if (analog)
            drawFace (g, r, 9.0f);
        else
        {
            g.setColour (juce::Colour (0xff1f2429));
            g.fillRoundedRectangle (r, 9.0f);
        }
        g.setColour (analog ? Colours::edge : juce::Colour (0xff3a4148));
        g.drawRoundedRectangle (r.reduced (0.6f), 8.5f, 1.0f);
    };

    if (wing)   // sits behind the body
        plate ({ body.getRight() - 16.0f, body.getY() + 10.0f, (float) wingWidth + 12.0f, body.getHeight() - 20.0f });
    plate (body);

    if (band < 0) return;
    const juce::Rectangle<float> dot (body.getX() + 15.0f, body.getY() + 14.0f, 16.0f, 16.0f);
    g.setColour (bandColour (band));
    g.fillEllipse (dot);
    g.setColour (juce::Colour (0xff111111));
    g.setFont (uiFont (11.5f, true));
    crispText (g, juce::String (band + 1), dot, juce::Justification::centred);
}

void BandPanel::resized()
{
    const int bx = 8, by = 4, right = mainWidth - 8;   // body, inside its shadow
    shapeSel.setBounds (bx + 15, by + 43, 86, 26);
    slopeBox.setBounds (bx + 15, by + 72, 86, 26);
    dynBtn.setBounds (bx + 15, by + 101, 86, 26);
    chanBox.setBounds (right - 101, by + 43, 86, 26);
    soloBtn.setBounds (right - 101, by + 72, 86, 26);
    bypassBtn.setBounds (right - 101, by + 101, 86, 26);

    // r = outer radius of the printed scale
    auto knob = [] (juce::Slider& s, juce::Label& l, int cx, int cy, int r)
    {
        s.setBounds (cx - 40, cy - r, 80, r * 2 + 18);
        l.setBounds (cx - 40, cy - r - 17, 80, 14);
    };
    knob (freq, freqL, bx + 158, by + 76, 31);
    knob (gain, gainL, bx + 254, by + 76, 41);
    knob (q, qL, bx + 348, by + 76, 31);

    prevBtn.setBounds (right - 77, by + 12, 18, 20);
    bandNum.setBounds (right - 61, by + 12, 22, 20);
    nextBtn.setBounds (right - 41, by + 12, 18, 20);
    delBtn.setBounds (right - 29 + 4, by + 12, 20, 20);

    // --- wing
    const int wx = mainWidth;
    auto smallKnob = [] (juce::Slider& s, juce::Label& l, int x, int y)
    {
        s.setBounds (x, y, 62, 62);
        l.setBounds (x - 5, y - 15, 72, 13);
    };
    smallKnob (thr, thrL, wx, 42);
    smallKnob (range, rangeL, wx + 64, 42);
    scBtn.setBounds (wx + 128, 54, 36, 24);
}
