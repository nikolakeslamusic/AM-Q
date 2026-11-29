#include "PluginEditor.h"

using namespace sq;

StructQAudioProcessorEditor::StructQAudioProcessorEditor (StructQAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), display (p), panel (p)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (display);
    addChildComponent (panel);

    display.onSelectionChanged = [this] (int) { positionPanel (false); };
    panel.onDelete = [this] { display.deleteBand (panel.getBand()); };
    panel.onNavigate = [this] (int d) { display.navigateBand (d); };

    auto& s = proc.apvts;

    // ---------------- header
    undoBtn.onClick = [this] { proc.undoManager.undo(); };
    redoBtn.onClick = [this] { proc.undoManager.redo(); };
    for (auto* b : { &undoBtn, &redoBtn, &copyBtn })
        addAndMakeVisible (b);

    aBtn.setTooltip ("Settings A");
    bBtn.setTooltip ("Settings B");
    aBtn.onClick = [this] { proc.switchToSlot (0); updateABButtons(); };
    bBtn.onClick = [this] { proc.switchToSlot (1); updateABButtons(); };
    copyBtn.onClick = [this] { proc.copyCurrentToOtherSlot(); };
    for (auto* b : { &aBtn, &bBtn })
    {
        b->getProperties().set ("flat", true);
        addAndMakeVisible (b);
    }
    updateABButtons();

    tsBtn.setClickingTogglesState (true);
    tsBtn.setTooltip ("Transient / Sustain split (extra mode). Off = normal EQ, no extra CPU");
    addAndMakeVisible (tsBtn);
    tsA = std::make_unique<ButtonAtt> (s, ID::tsOn, tsBtn);

    setupKnob (sensSl, sensLb, "SENS", 50.0, 40);
    setupKnob (smoothSl, smoothLb, "SMOOTH", 60.0, 44);
    setupKnob (balSl, balLb, "BALANCE", 0.0, 48);
    sensSl.setTooltip ("Transient / Sustain split sensitivity");
    smoothSl.setTooltip ("Release time of the transient detector");
    balSl.setTooltip ("Output balance between transient and sustain parts");
    sensSl.setColour (juce::Slider::rotarySliderFillColourId, Colours::transient);
    smoothSl.setColour (juce::Slider::rotarySliderFillColourId, Colours::sustain);
    balSl.setColour (juce::Slider::rotarySliderFillColourId, Colours::transient);
    sensA   = std::make_unique<SliderAtt> (s, ID::tsSens, sensSl);
    smoothA = std::make_unique<SliderAtt> (s, ID::tsSmooth, smoothSl);
    balA    = std::make_unique<SliderAtt> (s, ID::tsBalance, balSl);

    // ---------------- footer
    driveBox.addItemList (driveTypeNames(), 1);
    driveBox.setTooltip ("Desk model: colours the Analog EQ and the preamp, and sets the look");
    addAndMakeVisible (driveBox);
    driveTypeA = std::make_unique<ComboAtt> (s, ID::driveType, driveBox);

    analogBtn.setClickingTogglesState (true);
    analogBtn.setTooltip ("Analog EQ: console colour in the EQ stage (selected desk model). Off = clean digital EQ. Independent of the preamp.");
    addAndMakeVisible (analogBtn);
    analogA = std::make_unique<ButtonAtt> (s, ID::analogEq, analogBtn);

    modeBox.addItemList ({ "Zero Latency", "Linear Phase" }, 1);
    modeBox.setTooltip ("Processing mode");
    modeBox.getProperties().set ("flat", true);
    addAndMakeVisible (modeBox);
    modeA = std::make_unique<ComboAtt> (s, ID::phaseMode, modeBox);

    preampLb.setText ("PREAMP", juce::dontSendNotification);
    preampLb.setFont (uiFont (9.0f, true));
    preampLb.setColour (juce::Label::textColourId, Colours::textDim);
    preampLb.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (preampLb);
    setupKnob (driveSl, driveLb, "DRIVE", 0.0, 46);
    driveSl.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent);
    driveSl.setTooltip ("Preamp drive (selected desk model)");
    driveA = std::make_unique<SliderAtt> (s, ID::driveAmt, driveSl);
    setupKnob (mixSl, mixLb, "MIX", 100.0, 40);
    mixSl.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffd8c7a8));
    mixA = std::make_unique<SliderAtt> (s, ID::driveMix, mixSl);
    driveSl.setLookAndFeel (&preampLnf);
    mixSl.setLookAndFeel (&preampLnf);

    anaBtn.onClick = [this] { showAnalyzerMenu(); };
    anaBtn.setTooltip ("Analyzer settings");
    anaBtn.getProperties().set ("flat", true);
    addAndMakeVisible (anaBtn);

    for (auto* b : { &autoBtn, &invBtn })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    autoA = std::make_unique<ButtonAtt> (s, ID::autoGain, autoBtn);
    invA  = std::make_unique<ButtonAtt> (s, ID::invert, invBtn);

    scaleVal.setTooltip ("Gain scale: scales the gain of all bands (drag up / down)");
    scaleVal.setDoubleClickReturnValue (true, 100.0);
    scaleVal.onDragStart = [this] { proc.undoManager.beginMouseGesture(); };
    addAndMakeVisible (scaleVal);
    scaleA = std::make_unique<SliderAtt> (s, ID::gainScale, scaleVal);

    outVal.setTooltip ("Output level (drag up / down)");
    outVal.setDoubleClickReturnValue (true, 0.0);
    outVal.onDragStart = [this] { proc.undoManager.beginMouseGesture(); };
    addAndMakeVisible (outVal);
    outA = std::make_unique<SliderAtt> (s, ID::outGain, outVal);

    setResizable (true, true);
    setResizeLimits (1180, 600, 2560, 1600);
    setSize (juce::jlimit (1180, 2560, proc.editorWidth.load()), juce::jlimit (600, 1600, proc.editorHeight.load()));
}

StructQAudioProcessorEditor::~StructQAudioProcessorEditor()
{
    driveSl.setLookAndFeel (nullptr);
    mixSl.setLookAndFeel (nullptr);
    panel.setBand (-1);
    setLookAndFeel (nullptr);
}

void StructQAudioProcessorEditor::setupKnob (juce::Slider& s, juce::Label& l, const juce::String& text, double def, int textW)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxRight, false, textW, 16);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    s.setMouseDragSensitivity (200);
    s.setDoubleClickReturnValue (true, def);
    s.onDragStart = [this] { proc.undoManager.beginMouseGesture(); };
    addAndMakeVisible (s);
    l.setText (text, juce::dontSendNotification);
    l.setFont (uiFont (9.0f, true));
    l.setColour (juce::Label::textColourId, Colours::textDim);
    l.setJustificationType (juce::Justification::centredRight);
    l.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (l);
}

void StructQAudioProcessorEditor::updateABButtons()
{
    const int slot = proc.getCurrentSlot();
    aBtn.setToggleState (slot == 0, juce::dontSendNotification);
    bBtn.setToggleState (slot == 1, juce::dontSendNotification);
    copyBtn.setTooltip (slot == 0 ? "Copy A to B" : "Copy B to A");
}

void StructQAudioProcessorEditor::updateAnalyzerText()
{
    static const char* names[] = { "Off", "Pre", "Post", "Pre+Post", "Pre+Post+SC" };
    const int m = juce::jlimit (0, 4, juce::roundToInt (proc.apvts.getRawParameterValue (ID::anaMode)->load()));
    const juce::String t = juce::String ("Analyzer:  ") + names[m];
    if (t != analyzerText) { analyzerText = t; anaBtn.setButtonText (t); }
}

void StructQAudioProcessorEditor::showAnalyzerMenu()
{
    auto& s = proc.apvts;
    auto val = [&s] (const char* id) { return juce::roundToInt (s.getRawParameterValue (id)->load()); };
    const int mode = val (ID::anaMode), res = val (ID::anaRes), speed = val (ID::anaSpeed);
    const float tilt = s.getRawParameterValue (ID::anaTilt)->load();
    const bool hold = val (ID::anaHold) != 0, freeze = val (ID::anaFreeze) != 0;

    juce::PopupMenu m, modes, resM, speedM, tiltM;
    const juce::StringArray modeNames { "Off", "Pre-EQ", "Post-EQ", "Pre + Post", "Pre + Post + Side-chain" };
    for (int i = 0; i < modeNames.size(); ++i) modes.addItem (10 + i, modeNames[i], true, mode == i);
    const juce::StringArray resNames { "Low", "Medium", "High", "Maximum" };
    for (int i = 0; i < resNames.size(); ++i) resM.addItem (20 + i, resNames[i], true, res == i);
    const juce::StringArray speedNames { "Very Slow", "Slow", "Medium", "Fast", "Very Fast" };
    for (int i = 0; i < speedNames.size(); ++i) speedM.addItem (30 + i, speedNames[i], true, speed == i);
    const float tilts[] = { 0.0f, 3.0f, 4.5f, 6.0f };
    for (int i = 0; i < 4; ++i) tiltM.addItem (40 + i, juce::String (tilts[i], 1) + " dB/oct", true, std::abs (tilt - tilts[i]) < 0.05f);

    m.addSectionHeader ("Spectrum Analyzer");
    m.addSubMenu ("Mode", modes);
    m.addSubMenu ("Resolution", resM);
    m.addSubMenu ("Speed", speedM);
    m.addSubMenu ("Tilt", tiltM);
    m.addSeparator();
    m.addItem (2, "Peak Hold", true, hold);
    m.addItem (3, "Freeze", true, freeze);

    juce::Component::SafePointer<StructQAudioProcessorEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&anaBtn),
        [safe, hold, freeze] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& st = safe->proc.apvts;
            auto set = [&st] (const char* id, float v)
            {
                if (auto* p = st.getParameter (id))
                {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (p->convertTo0to1 (v));
                    p->endChangeGesture();
                }
            };
            const float tiltVals[] = { 0.0f, 3.0f, 4.5f, 6.0f };
            if (r == 2) set (ID::anaHold, hold ? 0.0f : 1.0f);
            else if (r == 3) set (ID::anaFreeze, freeze ? 0.0f : 1.0f);
            else if (r >= 10 && r < 15) set (ID::anaMode, (float) (r - 10));
            else if (r >= 20 && r < 24) set (ID::anaRes, (float) (r - 20));
            else if (r >= 30 && r < 35) set (ID::anaSpeed, (float) (r - 30));
            else if (r >= 40 && r < 44) set (ID::anaTilt, tiltVals[r - 40]);
        });
}

void StructQAudioProcessorEditor::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    g.fillAll (Colours::background);

    for (auto area : { headerArea, footerArea })
    {
        drawBrushedMetal (g, area.toFloat(), Colours::metal);
        const float sy = (float) area.getCentreY();
        drawScrew (g, { 7.0f, sy }, 2.8f);
        drawScrew (g, { (float) getWidth() - 7.0f, sy }, 2.8f);
    }
    if (isAnalogTheme())
    {
        // panel joints: engraved grooves where the strips meet the face
        drawGroove (g, 0.0f, (float) getWidth(), (float) headerArea.getBottom() - 2.0f);
        drawGroove (g, 0.0f, (float) getWidth(), (float) footerArea.getY());
    }
    else
    {
    // crimson trim lines
    g.setColour (Colours::accentDark.withAlpha (0.9f));
    g.fillRect (0, headerArea.getBottom() - 2, getWidth(), 2);
    g.fillRect (0, footerArea.getY(), getWidth(), 2);
    }

    // logo: "AM-Q" + tagline/version + current mode plate
    {
        auto hdr = headerArea.toFloat();
        float x = (float) juce::roundToInt (getWidth() * 0.13f);
        const float xMax = (float) juce::roundToInt (getWidth() * 0.405f) - 8.0f;
        const auto lf = uiFont (20.0f, true);
        const float wAM = juce::GlyphArrangement::getStringWidth (lf, "AM");
        const float wDash = juce::GlyphArrangement::getStringWidth (lf, "-");
        const float wQ = juce::GlyphArrangement::getStringWidth (lf, "Q");
        auto drawPart = [&] (const juce::String& t, float px, float w, juce::Colour c)
        {
            const juce::Rectangle<float> r (px, hdr.getY(), w + 2.0f, hdr.getHeight());
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.drawText (t, r.translated (0.0f, 1.0f), juce::Justification::centredLeft, false);
            g.setColour (c);
            g.drawText (t, r, juce::Justification::centredLeft, false);
        };
        g.setFont (lf);
        drawPart ("AM", x, wAM, Colours::text);
        drawPart ("-", x + wAM + 1.0f, wDash, Colours::textDim);
        drawPart ("Q", x + wAM + wDash + 2.0f, wQ, Colours::accent);
        x += wAM + wDash + wQ + 12.0f;

        // engraved divider
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRect (x, hdr.getY() + 11.0f, 1.0f, hdr.getHeight() - 22.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRect (x + 1.0f, hdr.getY() + 11.0f, 1.0f, hdr.getHeight() - 22.0f);
        x += 10.0f;

        // tagline + version
        if (x + 84.0f < xMax)
        {
            g.setFont (uiFont (9.5f, true));
            g.setColour (Colours::textDim);
            g.drawText ("MULTI-MODE EQ", juce::Rectangle<float> (x, hdr.getCentreY() - 12.0f, 90.0f, 12.0f), juce::Justification::centredLeft, false);
            g.setFont (uiFont (9.0f, false));
            g.setColour (Colours::textDim.withAlpha (0.7f));
            g.drawText ("v" + juce::String (JucePlugin_VersionString), juce::Rectangle<float> (x, hdr.getCentreY() + 1.0f, 90.0f, 11.0f), juce::Justification::centredLeft, false);
            x += 92.0f;
        }

        // mode plate: lamp + DIGITAL / console name
        const bool an = proc.apvts.getRawParameterValue (ID::analogEq)->load() > 0.5f;
        juce::String mode = "DIGITAL";
        if (an)
            if (auto* p = proc.apvts.getParameter (ID::driveType))
                mode = p->getCurrentValueAsText().toUpperCase();
        const auto pf = uiFont (9.5f, true);
        const float pw = juce::GlyphArrangement::getStringWidth (pf, mode) + 30.0f;
        if (x + pw < xMax)
        {
            const juce::Rectangle<float> plate (x, hdr.getCentreY() - 10.0f, pw, 20.0f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillRoundedRectangle (plate, 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.drawRoundedRectangle (plate.translated (0.0f, 1.0f), 3.0f, 1.0f);
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawRoundedRectangle (plate, 3.0f, 1.0f);
            const juce::Rectangle<float> lampR (plate.getX() + 8.0f, plate.getCentreY() - 3.5f, 7.0f, 7.0f);
            const auto lampC = an ? Colours::lamp : Colours::accent;
            g.setColour (lampC.withAlpha (0.25f));
            g.fillEllipse (lampR.expanded (3.0f));
            g.setColour (lampC);
            g.fillEllipse (lampR);
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            g.fillEllipse (lampR.getX() + 1.5f, lampR.getY() + 1.0f, 2.5f, 2.0f);
            g.setFont (pf);
            g.setColour (Colours::text.withAlpha (0.9f));
            g.drawText (mode, plate.withTrimmedLeft (21.0f), juce::Justification::centredLeft, false);
        }
    }

    // preamp strip frame
    if (! driveArea.isEmpty())
    {
        const bool on = proc.apvts.getRawParameterValue (ID::analogEq)->load() > 0.5f;
        auto d = driveArea.toFloat().reduced (0.5f, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        g.fillRoundedRectangle (d, 4.0f);
        g.setColour (Colours::accent.withAlpha (on ? 0.6f : 0.2f));
        g.drawRoundedRectangle (d, 4.0f, 1.0f);
    }
}

void StructQAudioProcessorEditor::resized()
{
    proc.editorWidth.store (getWidth());
    proc.editorHeight.store (getHeight());

    // Control placement follows FabFilter Pro-Q 4 (positions as fractions of the width) so the
    // muscle memory of Pro-Q users carries over. Visual design is StructQ's own.
    const float W = (float) getWidth();
    auto at = [W] (float frac, int w) { return juce::roundToInt (W * frac) - w / 2; };

    auto r = getLocalBounds();
    headerArea = r.removeFromTop (46);
    footerArea = r.removeFromBottom (30);
    display.setBounds (r);

    // ---------------- header
    const int hy = headerArea.getCentreY();
    undoBtn.setBounds (at (0.409f, 24), hy - 12, 24, 24);
    redoBtn.setBounds (at (0.433f, 24), hy - 12, 24, 24);
    aBtn.setBounds (at (0.469f, 20), hy - 11, 20, 22);
    bBtn.setBounds (at (0.486f, 20), hy - 11, 20, 22);
    copyBtn.setBounds (at (0.506f, 24), hy - 12, 24, 24);

    int x = juce::roundToInt (W * 0.548f);
    tsBtn.setBounds (x, hy - 12, 86, 24);
    x += 96;
    auto cell = [&x, hy] (juce::Slider& sl, juce::Label& lb, int labelW, int textW)
    {
        lb.setBounds (x, hy - 8, labelW, 16);
        x += labelW;
        sl.setBounds (x, hy - 15, 30 + textW, 30);
        x += 30 + textW + 8;
    };
    cell (sensSl, sensLb, 34, 40);
    cell (smoothSl, smoothLb, 46, 44);
    cell (balSl, balLb, 52, 48);
    meterArea = {};

    // ---------------- footer
    const int fy = footerArea.getY(), fh = footerArea.getHeight();
    // analog section: ANALOG EQ switch + desk model + preamp drive/mix in one strip
    const int px = juce::roundToInt (W * 0.13f), px1 = juce::roundToInt (W * 0.45f);
    driveArea = { px, fy, px1 - px, fh };
    deskArea = {};
    int dx = px + 6;
    analogBtn.setBounds (dx, fy + 4, 74, fh - 8);              dx += 74 + 4;
    const int boxW = juce::jmax (70, (px1 - 6) - dx - 6 - 72 - 4 - 64);
    driveBox.setBounds (dx, fy + 4, boxW, fh - 8);             dx += boxW + 6;
    preampLb.setVisible (false);
    driveLb.setVisible (false);
    mixLb.setVisible (false);
    driveSl.setBounds (dx, fy + 2, 72, fh - 4);                dx += 72 + 4;
    mixSl.setBounds (dx, fy + 2, 64, fh - 4);
    modeBox.setBounds (px1 + 8, fy + 3, 104, fh - 6);

    anaBtn.setBounds (at (0.65f, 170), fy + 3, 170, fh - 6);
    invBtn.setBounds (at (0.761f, 22), fy + 4, 22, 22);
    autoBtn.setBounds (at (0.791f, 22), fy + 4, 22, 22);
    scaleVal.setBounds (at (0.818f, 44), fy + 2, 44, fh - 4);
    outVal.setBounds (at (0.851f, 58), fy + 2, 58, fh - 4);

    positionPanel (false);
}

void StructQAudioProcessorEditor::positionPanel (bool animate)
{
    const int b = display.getSelectedBand();
    const bool show = b >= 0 && proc.apvts.getRawParameterValue (ID::band (b, "active"))->load() > 0.5f;

    if (! show)
    {
        panelAlpha = juce::jmax (0.0f, panelAlpha - 0.2f);
        if (panelAlpha <= 0.0f) { if (panel.isVisible()) panel.setVisible (false); panelBand = -1; }
        else panel.setAlpha (panelAlpha);
        return;
    }

    if (panel.getBand() != b) panel.setBand (b);
    if (! panel.isVisible()) { panel.setVisible (true); panelAlpha = 0.0f; panelX = -1.0f; panelY = -1.0f; }

    const auto area = display.getBounds().withTrimmedRight (20);
    const int w = juce::jmin (panel.getWidth(), area.getWidth() - 8);
    const int mainW = juce::jmin (BandPanel::mainWidth, w);
    const int hgt = BandPanel::panelHeight;
    const auto node = display.getNodePosition (b) + display.getPosition().toFloat();

    const float target = juce::jlimit ((float) area.getX() + 6.0f, (float) juce::jmax (area.getX() + 6, area.getRight() - w - 6),
                                       node.x - (float) mainW * 0.5f);
    if (panelX < 0.0f || ! animate)
        panelX = target;
    else
        panelX += (target - panelX) * 0.25f;
    panelBand = b;

    // docked at the bottom; moves to the top when the selected node sits behind it
    const float bottomY = (float) (area.getBottom() - hgt - 20);
    const float targetY = node.y > bottomY - 26.0f ? (float) area.getY() + 10.0f : bottomY;
    if (panelY < 0.0f || ! animate) panelY = targetY;
    else panelY += (targetY - panelY) * 0.3f;
    panel.setBounds (juce::roundToInt (panelX), juce::roundToInt (panelY), w, hgt);

    panelAlpha = juce::jmin (1.0f, panelAlpha + (animate ? 0.2f : 1.0f));
    panel.setAlpha (panelAlpha);
}

void StructQAudioProcessorEditor::onFrame()
{
    proc.undoManager.refreshIdle (juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown());
    // digital EQ -> modern knobs; analog EQ -> every knob follows the selected console model
    const bool analog = proc.apvts.getRawParameterValue (ID::analogEq)->load() > 0.5f;
    const int model = juce::jlimit (0, 2, juce::roundToInt (proc.apvts.getRawParameterValue (ID::driveType)->load()));

    const int ds = analog ? model : (int) DeskStyle::Digital;
    if (ds != deskStyle)
    {
        deskStyle = ds;
        lnf.setDeskStyle ((DeskStyle) ds);
        repaint();
    }

    // preamp knobs never go digital: they always follow the desk model
    if (model != preampStyle)
    {
        preampStyle = model;
        preampLnf.setDeskStyle ((DeskStyle) model);
        driveSl.repaint();
        mixSl.repaint();
    }

    // T/S split controls only when the split is on
    const bool ts = proc.apvts.getRawParameterValue (ID::tsOn)->load() > 0.5f;
    for (auto* c : { (juce::Component*) &sensSl, (juce::Component*) &sensLb, (juce::Component*) &smoothSl,
                     (juce::Component*) &smoothLb, (juce::Component*) &balSl, (juce::Component*) &balLb })
        if (c->isVisible() != ts) c->setVisible (ts);

    display.refresh();
    if (panel.refreshFromParams()) positionPanel (false);
    positionPanel (true);
    updateAnalyzerText();

    undoBtn.setEnabled (proc.undoManager.canUndo());
    redoBtn.setEnabled (proc.undoManager.canRedo());

    const bool ag = proc.apvts.getRawParameterValue (ID::autoGain)->load() > 0.5f;
    const float agv = proc.getAutoGainDB();
    autoBtn.setTooltip (ag ? "Auto Gain: " + juce::String (agv > 0 ? "+" : "") + juce::String (agv, 1) + " dB" : juce::String ("Auto Gain (off)"));
    modeBox.setTooltip (proc.apvts.getRawParameterValue (ID::phaseMode)->load() > 0.5f
                            ? "Processing mode - latency " + juce::String (proc.getLatencySamples()) + " samples"
                            : juce::String ("Processing mode"));
    {
        const bool an = proc.apvts.getRawParameterValue (ID::analogEq)->load() > 0.5f;
        const int modeKey = an ? 1 + (int) proc.apvts.getRawParameterValue (ID::driveType)->load() : 0;
        if (modeKey != lastModeKey) { lastModeKey = modeKey; repaint (headerArea); }
        for (auto* c : { (juce::Component*) &driveBox, (juce::Component*) &driveSl, (juce::Component*) &mixSl })
            if (c->isEnabled() != an) { c->setEnabled (an); c->setAlpha (an ? 1.0f : 0.35f); }
    }
    repaint (driveArea);
}
