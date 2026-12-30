#include "BandPanel.h"
#include "LookAndFeel.h"

using namespace sq;

static const juce::Identifier litBox ("lit");

BandPanel::BandPanel (StructQAudioProcessor& p) : proc (p)
{
    setOpaque (false);

    shapeSel.onChange = [this] (FilterType t) { setChoices ({ { "type", (int) t } }); };
    addAndMakeVisible (shapeSel);

    slopeBox.addItemList (slopeNames(), 1);
    slopeBox.setTooltip ("Slope");
    addAndMakeVisible (slopeBox);

    chanBox.addItemList (channelNames(), 1);
    chanBox.setTooltip ("Stereo placement");
    addAndMakeVisible (chanBox);

    modeBox.addItemList ({ "Static", "Dynamic", "Transient", "Sustain" }, 1);
    modeBox.setTooltip ("What this band works on: everything, or only the hits or the tails; dynamic follows the level");
    modeBox.onChange = [this]
    {
        const int m = modeBox.getSelectedItemIndex();
        if (band < 0 || m == mode()) return;
        setChoices ({ { "dyn", m == 1 ? 1 : 0 }, { "place", m < 2 ? 0 : m - 1 }, { "classic", 0 } });
    };
    addAndMakeVisible (modeBox);
    dynMode.setVertical();
    // with a range upwards the two change sides
    dynMode.onChange = [this] (int i) { setChoices ({ { "below", (i == 1) != (range.getValue() > 0.0) ? 1 : 0 }, { "classic", 0 } }); };
    dynMode.setTooltip ("Compress: loud and quiet come closer. Expand: they move apart");
    ratio.setTooltip ("Ratio");
    knee.setTooltip ("Knee: how softly it sets in");
    look.setTooltip ("Lookahead. Above 0 the plugin has 20 ms of latency");

    autoBtn.setClickingTogglesState (true);
    autoBtn.setTooltip ("Threshold, attack and release follow the signal");
    autoBtn.onClick = [this] { leaveClassic(); };
    scBtn.setClickingTogglesState (true);
    scBtn.setTooltip ("Drive the dynamic EQ from the external side-chain input");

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
    setupKnob (range, rangeL, "RANGE", -6.0);
    setupKnob (att, attL, "ATTACK", 35.0);
    setupKnob (rel, relL, "RELEASE", 50.0);
    setupKnob (dur, durL, "DURATION", 60.0);
    gain.getProperties().set (bipolar, true);
    freq.getProperties().set (capColour, (juce::int64) 0xff35608a);
    gain.getProperties().set (capColour, (juce::int64) 0xff3f7a54);

    auto bar = [this] (juce::Slider& sl, juce::Label& l, const char* name, double def)
    {
        setupKnob (sl, l, name, def, false);
        l.setFont (uiFont (10.4f).withExtraKerningFactor (0.06f));
    };
    bar (thr, thrL, "THR", -30.0);
    bar (sens, sensL, "SENS", 50.0);
    sens.setFill();
    bar (ratio, ratioL, "RATIO", 100.0);
    bar (knee, kneeL, "KNEE", 12.0);
    bar (look, lookL, "LOOKAHEAD", 0.0);
    for (auto [sl, v] : { std::pair (&thr, &thrV), std::pair (&sens, &sensV) })
    {
        v->setJustificationType (juce::Justification::centred);
        v->setFont (uiFont (11.4f));
        v->setBorderSize (juce::BorderSize<int> (0));
        v->setInterceptsMouseClicks (false, false);
        sl->onValueChange = [sl = sl, v = v] { v->setText (sl->getTextFromValue (sl->getValue()), juce::dontSendNotification); };
    }
    for (auto* sl : std::initializer_list<juce::Slider*> { &att, &rel, &ratio, &knee, &look, &sens, &dur })
        sl->onDragStart = [this] { proc.undoManager.beginMouseGesture(); leaveClassic(); };
    dur.setTooltip ("How long the band stays open after a hit");
    sens.setTooltip ("Sensitivity: how many of the hits are caught");
    thr.setTooltip ("Threshold. The lane shows the level this band hears");

    for (auto* c : std::initializer_list<juce::Component*> { &thrL, &thrV, &range, &rangeL, &att, &attL, &rel, &relL, &ratio, &ratioL, &knee, &kneeL, &look, &lookL, &autoBtn, &scBtn, &dynMode })
        dynPage.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &sens, &sensL, &sensV, &dur, &durL })
        splitPage.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &shapeSel, &slopeBox, &modeBox, &chanBox, &soloBtn, &bypassBtn, &prevBtn, &nextBtn, &delBtn, &bandNum, &freq, &freqL, &gain, &gainL, &q, &qL })
        body.addAndMakeVisible (c);
    body.draw = [this] (juce::Graphics& g) { drawBody (g); };
    dynPage.draw = [this] (juce::Graphics& g) { drawPage (g, dynWidth); };
    splitPage.draw = [this] (juce::Graphics& g) { drawPage (g, splitWidth); };
    for (auto* c : std::initializer_list<juce::Component*> { &dynPage, &splitPage }) addChildComponent (c);
    thr.toFront (false);        // on the page, under the body
    addAndMakeVisible (body);
    tab.onClick = [this] { wantOpen = ! wantOpen; };
    tab.setBufferedToImage (true);
    addChildComponent (tab);

    setInterceptsMouseClicks (false, true);
    setSize (2 * bodyLeft() + mainWidth, panelHeight);
}

BandPanel::~BandPanel()
{
    setBand (-1);
}

void BandPanel::setupKnob (juce::Slider& s, juce::Label& l, const juce::String& name, double def, bool round)
{
    if (round)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 16);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.222f, juce::MathConstants<float>::pi * 2.778f, true);
        s.setMouseDragSensitivity (200);
    }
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

    freqA.reset(); gainA.reset(); qA.reset(); thrA.reset(); rangeA.reset(); attA.reset(); relA.reset(); ratioA.reset(); kneeA.reset(); lookA.reset(); sensA.reset(); durA.reset(); autoA.reset();
    slopeA.reset(); chanA.reset(); bypassA.reset(); scA.reset();

    band = b;
    if (b < 0) return;

    auto& s = proc.apvts;
    freqA  = std::make_unique<SliderAtt> (s, ID::band (b, "freq"), freq);
    gainA  = std::make_unique<SliderAtt> (s, ID::band (b, "gain"), gain);
    qA     = std::make_unique<SliderAtt> (s, ID::band (b, "q"), q);
    thrA   = std::make_unique<SliderAtt> (s, ID::band (b, "thr"), thr);
    rangeA = std::make_unique<SliderAtt> (s, ID::band (b, "range"), range);
    attA   = std::make_unique<SliderAtt> (s, ID::band (b, "att"), att);
    relA   = std::make_unique<SliderAtt> (s, ID::band (b, "rel"), rel);
    ratioA = std::make_unique<SliderAtt> (s, ID::band (b, "ratio"), ratio);
    kneeA  = std::make_unique<SliderAtt> (s, ID::band (b, "knee"), knee);
    lookA  = std::make_unique<SliderAtt> (s, ID::band (b, "look"), look);
    sensA  = std::make_unique<SliderAtt> (s, ID::band (b, "amt"), sens);
    attachDuration (proc.getBandParams (b).pl == Placement::Sustain);
    slopeA = std::make_unique<ComboAtt>  (s, ID::band (b, "slope"), slopeBox);
    chanA  = std::make_unique<ComboAtt>  (s, ID::band (b, "chan"), chanBox);
    bypassA = std::make_unique<ButtonAtt> (s, ID::band (b, "bypass"), bypassBtn);
    autoA   = std::make_unique<ButtonAtt> (s, ID::band (b, "auto"), autoBtn);
    scA     = std::make_unique<ButtonAtt> (s, ID::band (b, "sc"), scBtn);

    const auto col = bandColour (b);
    for (auto* k : std::initializer_list<juce::Slider*> { &freq, &gain, &q, &range, &att, &rel, &sens, &dur, &ratio, &knee, &look })
        k->setColour (juce::Slider::rotarySliderFillColourId, col);
    shapeSel.setAccent (col);
    bandNum.setText (juce::String (b + 1), juce::dontSendNotification);

    refreshFromParams();
    body.repaint();
}

void BandPanel::attachDuration (bool sustain)
{
    durSustain = sustain;
    durA.reset();
    durA = std::make_unique<SliderAtt> (proc.apvts, ID::band (band, sustain ? "sdur" : "adur"), dur);
    dur.setDoubleClickReturnValue (true, sustain ? 300.0 : 60.0);
}

void BandPanel::setChoices (std::initializer_list<std::pair<const char*, int>> values)
{
    if (band < 0) return;
    proc.undoManager.beginNewTransaction();
    for (const auto& [name, index] : values)
        setValue (name, index);
    refreshFromParams();
}

void BandPanel::setValue (const char* name, int index)
{
    auto* p = proc.apvts.getParameter (ID::band (band, name));
    const float v = p->convertTo0to1 ((float) index);
    if (p->getValue() == v) return;
    p->beginChangeGesture();
    p->setValueNotifyingHost (v);
    p->endChangeGesture();
}

/** A band of an older session keeps its old sound until one of the controls it did not have is touched. */
void BandPanel::leaveClassic()
{
    if (band >= 0) setValue ("classic", 0);
}

void BandPanel::refreshFromParams()
{
    if (band < 0) return;
    const auto bp = proc.getBandParams (band);
    const bool automatic = bp.autoDyn;

    shapeSel.setShape (bp.type);

    const bool hasGain = typeHasGain (bp.type);
    gain.setEnabled (hasGain);
    slopeBox.setEnabled (typeHasSlope (bp.type));
    const bool dynOn = hasGain && bp.dyn;

    // the drawer of what this band is
    const int m = mode();
    const bool splitOn = m >= 2, sustain = m == 3;
    modeBox.setSelectedItemIndex (m, juce::dontSendNotification);
    modeBox.setItemEnabled (2, hasGain);     // Dynamic
    modeBox.getProperties().set (litBox, m > 0);
    if (m != lastMode && m > 0) wantOpen = true;
    lastMode = m;
    drawer = ! wantOpen ? Drawer::None : m == 1 ? Drawer::Dynamic : m >= 2 ? Drawer::Split : Drawer::None;
    static const char* const names[] = { "", "DYNAMIC", "TRANSIENT", "SUSTAIN" };
    if (m > 0) tab.setName (names[m]);
    tab.setVisible (m > 0 || drawerWidth > 0);
    tab.set (drawer != Drawer::None, true);

    thr.setLevel (dynOn ? proc.getBandLevel (band) : -100.0f);
    dynMode.setSelected ((bp.below && ! automatic) != (bp.range > 0.0f) ? 1 : 0, false);
    for (auto* c : std::initializer_list<juce::Component*> { &thr, &thrV, &att, &rel, &ratio, &knee, &look, &dynMode }) c->setEnabled (dynOn && ! automatic);
    thrV.setAlpha (dynOn && ! automatic ? 1.0f : 0.4f);
    for (auto* c : std::initializer_list<juce::Component*> { &range, &autoBtn, &scBtn }) c->setEnabled (dynOn);
    for (auto* c : std::initializer_list<juce::Component*> { &sens, &dur }) c->setEnabled (splitOn);
    if (splitOn && durSustain != sustain)
    {
        attachDuration (sustain);
    }
    soloBtn.setToggleState (proc.soloBand.load() == band, juce::dontSendNotification);
    scBtn.setButtonText (bp.sc && dynOn && ! proc.isSidechainConnected() ? "SC?" : "SC");

    const float a = bp.bypass ? 0.45f : 1.0f;
    for (auto* c : { (juce::Component*) &freq, (juce::Component*) &gain, (juce::Component*) &q })
        c->setAlpha (a);

    // the drawer slides out from behind the body; the old one goes in first
    const int target = drawer == shownDrawer ? (drawer == Drawer::Dynamic ? dynWidth : drawer == Drawer::Split ? splitWidth : 0) : 0;
    if (drawerWidth == 0) shownDrawer = drawer;
    dynPage.setVisible (shownDrawer == Drawer::Dynamic && (drawerWidth > 0 || target > 0));
    thr.setVisible (dynPage.isVisible());
    splitPage.setVisible (shownDrawer == Drawer::Split && (drawerWidth > 0 || target > 0));
    if (drawerWidth != target)
    {
        const int step = juce::jmax (12, std::abs (target - drawerWidth) / 3);
        drawerWidth += juce::jlimit (-step, step, target - drawerWidth);
        placeDrawer();
    }
}

int BandPanel::mode() const
{
    const auto bp = proc.getBandParams (band);
    return bp.pl == Placement::Transient ? 2 : bp.pl == Placement::Sustain ? 3 : bp.dyn && typeHasGain (bp.type) ? 1 : 0;
}

juce::Rectangle<int> BandPanel::placeAround (int x, int y, juce::Rectangle<int> area)
{
    const bool right = x + mainWidth - 8 + dynWidth + tabWidth <= area.getRight() - 4, left = x + 8 - dynWidth - tabWidth >= area.getX() + 4;
    const bool wanted = onLeft ? left || ! right : ! right && left;
    if (wanted != onLeft)
    {
        onLeft = wanted;
        tab.setSide (onLeft);
        dynPage.repaint();
        splitPage.repaint();
        placeDrawer();
    }
    return { x - bodyLeft(), y, getWidth(), panelHeight };
}

static void drawPlate (juce::Graphics& g, juce::Rectangle<float> r)
{
    const bool analog = isAnalogTheme();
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
}

void BandPanel::drawPage (juce::Graphics& g, int width)
{
    applyThemeFor (*this);
    drawPlate (g, { (float) (onLeft ? pageEdge : pageEdge - 16), 10.0f, (float) width + 16.0f, 134.0f });
}

void BandPanel::drawBody (juce::Graphics& g)
{
    applyThemeFor (*this);
    const juce::Rectangle<float> r (8.0f, 4.0f, (float) mainWidth - 16.0f, 146.0f);
    drawPlate (g, r);

    if (band < 0) return;
    const juce::Rectangle<float> dot (r.getX() + 15.0f, r.getY() + 14.0f, 16.0f, 16.0f);
    g.setColour (bandColour (band));
    g.fillEllipse (dot);
    g.setColour (juce::Colour (0xff111111));
    g.setFont (uiFont (11.5f, true));
    crispText (g, juce::String (band + 1), dot, juce::Justification::centred);
}

/** The drawer and its tab, as far out as they are now. */
void BandPanel::placeDrawer()
{
    const int left = bodyLeft() + 8, right = bodyLeft() + mainWidth - 8;
    const auto page = [&] (Layer& l, int width)
    {
        l.setBounds ((onLeft ? left - drawerWidth : right + drawerWidth - width) - pageEdge, 0, width + 2 * pageEdge, panelHeight);
    };
    page (dynPage, dynWidth);
    page (splitPage, splitWidth);
    thr.setTopLeftPosition (dynPage.getX() + pageEdge + dynWidth - 41, 28);
    tab.setBounds (onLeft ? left - drawerWidth - tabWidth + 1 : right + drawerWidth - 1, 33, tabWidth, 88);
}

void BandPanel::resized()
{
    body.setBounds (bodyLeft(), 0, mainWidth, panelHeight);
    const int bx = 8, by = 4, right = mainWidth - 8;   // body, inside its shadow
    shapeSel.setBounds (bx + 15, by + 43, 86, 26);
    slopeBox.setBounds (bx + 15, by + 72, 86, 26);
    modeBox.setBounds (bx + 15, by + 101, 86, 26);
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

    // --- drawers and their tabs
    placeDrawer();
    constexpr int e = pageEdge;
    auto smallKnob = [] (juce::Slider& s, juce::Label& l, int x, int y, int h)
    {
        s.setBounds (x, y, 60, h);
        l.setBounds (x - 4, y - 14, 68, 13);
        l.setFont (uiFont (10.8f).withExtraKerningFactor (0.05f));
    };
    auto bar = [] (juce::Slider& s, juce::Label& l, int x)
    {
        s.setBounds (x, 107, 56, 17);
        l.setBounds (x - 6, 126, 68, 11);
    };
    smallKnob (range, rangeL, e + 12, 32, 62);
    smallKnob (att, attL, e + 66, 32, 62);
    smallKnob (rel, relL, e + 120, 32, 62);
    bar (ratio, ratioL, e + 14);
    bar (knee, kneeL, e + 72);
    bar (look, lookL, e + 130);
    autoBtn.setBounds (e + 190, 24, 64, 22);     // keys and lane end at the same edge in both drawers
    scBtn.setBounds (e + 190, 48, 64, 22);
    dynMode.setBounds (e + 190, 82, 64, 44);
    auto lane = [] (juce::Slider& s, juce::Label& l, juce::Label& v, int right)
    {
        l.setBounds (right - 36, 16, 40, 12);
        s.setBounds (right - 29, 28, 26, 88);
        v.setBounds (right - 42, 116, 52, 13);
    };
    lane (thr, thrL, thrV, e + dynWidth - 12);
    thr.setTopLeftPosition (dynPage.getX() + thr.getX(), thr.getY());      // it lies on the page, not in it
    lane (sens, sensL, sensV, e + splitWidth - 10);

    dur.setBounds (e + 8, 48, 70, 72);
    durL.setBounds (e + 8, 32, 70, 13);
}
