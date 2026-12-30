#include "PluginEditor.h"
#if JUCE_MAC
 #include <objc/message.h>
#endif

using namespace sq;

StructQAudioProcessorEditor::StructQAudioProcessorEditor (StructQAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), display (p), panel (p)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (display);
    addChildComponent (panel);
    addAndMakeVisible (meter);

    display.onSelectionChanged = [this] (int) { positionPanel (false); };
    panel.onDelete = [this] { display.deleteBand (panel.getBand()); };
    panel.onNavigate = [this] (int d) { display.navigateBand (d); };

    auto& s = proc.apvts;

    // ---------------- header
    undoBtn.onClick = [this] { proc.undoManager.undo(); };
    redoBtn.onClick = [this] { proc.undoManager.redo(); };
    undoBtn.setTooltip ("Undo");
    redoBtn.setTooltip ("Redo");

    aBtn.setTooltip ("Settings A");
    bBtn.setTooltip ("Settings B");
    aBtn.onClick = [this] { if (proc.getCurrentSlot() != 0) proc.undoManager.switchSlot(); };
    bBtn.onClick = [this] { if (proc.getCurrentSlot() != 1) proc.undoManager.switchSlot(); };
    copyBtn.onClick = [this] { proc.undoManager.copyToOther(); };
    for (auto* b : { &aBtn, &bBtn, &copyBtn, &undoBtn, &redoBtn })
        addAndMakeVisible (b);
    addMouseListener (this, true);     // hears the wheel over every control
    updateABButtons();

    infoBtn.setTooltip ("About AM-Q");
    infoBtn.onClick = [this] { infoBox.toFront (false); infoBox.setVisible (true); };
    addAndMakeVisible (infoBtn);


    // ---------------- footer
    consoleBtn.setTooltip ("Console saturation. Off: clean digital EQ");
    consoleBtn.getProperties().set ("arrow", true);
    consoleBtn.onClick = [this] { showConsoleMenu(); };
    addAndMakeVisible (consoleBtn);

    for (auto* k : { &driveSl, &trimSl, &mixSl })
    {
        k->onDragStart = k->onType = [this] { proc.undoManager.beginMouseGesture(); };
        addAndMakeVisible (k);
    }
    driveSl.getProperties().set (capColour, (juce::int64) 0xff7a5a3a);
    trimSl.getProperties().set (capColour, (juce::int64) 0xffc9c3b2);
    mixSl.getProperties().set (capColour, (juce::int64) 0xff35608a);
    driveSl.setTooltip ("Console drive (0 = the desk's own colour). Double-click to type a value");
    trimSl.setTooltip ("Console output level after the drive. Double-click to type a value");
    mixSl.setTooltip ("Saturation dry / wet. Double-click to type a value");
    driveA = std::make_unique<SliderAtt> (s, ID::driveAmt, driveSl);
    trimA = std::make_unique<SliderAtt> (s, ID::driveTrim, trimSl);
    addChildComponent (vu);
    mixA = std::make_unique<SliderAtt> (s, ID::driveMix, mixSl);

    osBox.addItem ("OS Off", 4);     // id = parameter value + 1 (Off came later, so it is the last value)
    osBox.addItemList ({ "4x", "8x", "16x" }, 1);
    osBox.setTooltip ("Oversampling of the saturation");
    addAndMakeVisible (osBox);
    osA = std::make_unique<juce::ParameterAttachment> (*s.getParameter (ID::satQuality), [this] (float v) { osBox.setSelectedId (juce::roundToInt (v) + 1, juce::dontSendNotification); }, s.undoManager);
    osBox.onChange = [this] { osA->setValueAsCompleteGesture ((float) osBox.getSelectedId() - 1.0f); };
    osA->sendInitialUpdate();

    orderBtn.setClickingTogglesState (true);
    orderBtn.getProperties().set ("noLight", true);
    orderBtn.setTooltip ("Signal order: saturation in front of the EQ, or behind it");
    addAndMakeVisible (orderBtn);
    orderA = std::make_unique<ButtonAtt> (s, ID::satOrder, orderBtn);

    modeBox.addItemList ({ "Zero Latency", "Linear Phase" }, 1);
    modeBox.setTooltip ("Processing mode");
    addAndMakeVisible (modeBox);
    modeA = std::make_unique<ComboAtt> (s, ID::phaseMode, modeBox);

    anaBtn.onClick = [this] { showAnalyzerMenu(); };
    anaBtn.setTooltip ("Analyzer settings");
    addAndMakeVisible (anaBtn);

    invBtn.setButtonText (juce::String::fromUTF8 ("\xc3\x98"));
    invBtn.setTooltip ("Phase invert");
    for (auto* b : { &autoBtn, &invBtn })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    autoA = std::make_unique<ButtonAtt> (s, ID::autoGain, autoBtn);
    invA  = std::make_unique<ButtonAtt> (s, ID::invert, invBtn);

    for (auto* c : { (juce::Component*) &osBox, (juce::Component*) &orderBtn, (juce::Component*) &modeBox, (juce::Component*) &anaBtn })
        c->getProperties().set (onShelf, 1);
    for (auto* c : { &consoleBtn, &autoBtn, &invBtn })
        c->getProperties().set (onShelf, 2);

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

    // The window is redrawn as one piece whenever the graph or a meter moves. Controls that did not change are kept as pictures.
    for (auto* c : getChildren())
        if (c != &display && c != &meter && c != &vu && c != &panel)      // the panel keeps its own pictures
            c->setBufferedToImage (true);

    addChildComponent (infoBox);

    const int openW = proc.editorWidth.load(), openH = proc.editorHeight.load();     // the limits below already resize
    setResizable (true, true);
    setResizeLimits (1150, 600, 2560, 1600);        // smallest and largest window
    setSize (juce::jlimit (1150, 2560, openW), juce::jlimit (600, 1600, openH));
}

StructQAudioProcessorEditor::~StructQAudioProcessorEditor()
{
    removeMouseListener (this);
    panel.setBand (-1);
    setLookAndFeel (nullptr);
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
    static const char* names[] = { "Off", "Pre", "Post", "Pre + Post", "Pre + Post + SC" };
    const int m = juce::jlimit (0, 4, juce::roundToInt (proc.apvts.getRawParameterValue (ID::anaMode)->load()));
    const juce::String t = juce::String ("Analyzer: ") + names[m];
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

void StructQAudioProcessorEditor::showConsoleMenu()
{
    juce::PopupMenu m;
    auto names = driveTypeNames();
    names.insert (0, "Off");
    for (int i = 0; i < names.size(); ++i) m.addItem (1 + i, names[i], true, i == console);
    juce::Component::SafePointer<StructQAudioProcessorEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&consoleBtn),
                     [safe] (int r) { if (safe != nullptr && r > 0) safe->selectConsole (r - 1); });
}

// ================================================================ info
void StructQAudioProcessorEditor::InfoBox::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (340.0f, 184.0f);
    g.fillAll (juce::Colours::black.withAlpha (0.35f));
    g.setColour (Colours::popup);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);

    auto a = r.reduced (18.0f, 14.0f);
    auto top = a.removeFromTop (38.0f);
    drawLogo (g, top.getX(), top.getY() + 4.0f);
    g.setColour (Colours::popupText);
    g.setFont (uiFont (22.0f, true).withExtraKerningFactor (0.08f));
    crispText (g, "AM-Q", top.withTrimmedLeft (36.0f), juce::Justification::centredLeft);
    g.setFont (uiFont (12.5f));
    crispText (g, "Version " JucePlugin_VersionString, top, juce::Justification::centredRight);

    auto line = [&] { g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (a.removeFromTop (9.0f).withHeight (1.0f).translated (0.0f, 4.0f)); };
    line();
    g.setColour (Colours::popupText);
    g.setFont (uiFont (13.0f));
    for (const auto& text : { juce::String ("24-band equalizer with dynamic bands, linear phase"), juce::String ("and transient / sustain split."),
                              juce::String(), "Console saturation: " + driveTypeNames().joinIntoString (", ") })
        crispText (g, text, a.removeFromTop (text.isEmpty() ? 7.0f : 19.0f), juce::Justification::centredLeft);
    a.removeFromTop (7.0f);
    line();
    g.setFont (uiFont (13.0f, true));
    g.setColour (Colours::popupText);
    crispText (g, juce::String::fromUTF8 ("\xc2\xa9 2026 \xc3\x96nder Yi\xc4\x9fit T\xc3\xbcrk"), a.removeFromTop (28.0f), juce::Justification::centredLeft);
}

void StructQAudioProcessorEditor::selectConsole (int index)
{
    auto set = [this] (const char* id, float v)
    {
        auto* p = proc.apvts.getParameter (id);
        const float n = p->convertTo0to1 (v);
        if (p->getValue() == n) return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (n);
        p->endChangeGesture();
    };
    proc.undoManager.beginNewTransaction();
    if (index > 0) set (ID::driveType, (float) (index - 1));
    set (ID::analogEq, index > 0 ? 1.0f : 0.0f);
}

void StructQAudioProcessorEditor::paint (juce::Graphics& g)
{
    if (std::exchange (faceConsole, console) != console) face = {};
    drawKept (g, face, getLocalBounds(), true, [this] (juce::Graphics& f) { paintFace (f); });
}

void StructQAudioProcessorEditor::paintFace (juce::Graphics& g)
{
    applyThemeFor (*this);
    const auto all = getLocalBounds().toFloat();
    const bool analog = isAnalogTheme();
    drawFace (g, all);

    // footer strip
    const auto foot = all.withTop (all.getBottom() - (float) footerH);
    g.setColour (Colours::outline);
    g.fillRect (foot.withHeight (1.0f));

    // the graph's cut-out in the face plate
    const auto plot = display.getBounds().toFloat();
    g.setColour (analog ? juce::Colour (0xff0b0b0b) : Colours::background);
    g.fillRoundedRectangle (plot.expanded (6.0f, 5.0f), 6.0f);
    g.setColour (Colours::edge.withAlpha (0.55f));
    g.drawRoundedRectangle (plot.expanded (6.0f, 5.0f), 6.0f, 1.0f);

    drawShelf (g, foot, (float) driveSl.getX() - 16.0f, (float) orderBtn.getRight() + 9.0f);
    drawLogo (g, 18.0f, 9.0f);
    g.setFont (uiFont (22.0f, true).withExtraKerningFactor (0.08f));
    g.setColour (analog ? Colours::text : juce::Colour (0xfff2f3f4));
    crispText (g, "AM-Q", juce::Rectangle<float> (52.0f, 0.0f, 160.0f, (float) headerH - 1.0f), juce::Justification::centredLeft);

    // meter frame and scale
    const auto m = meter.getBounds().toFloat();
    auto bars = analog ? m.reduced (9.0f) : m.withTrimmedTop ((float) LevelMeter::topSpace);
    if (analog)
    {
        g.setColour (juce::Colour (0xff0b0b0b));
        g.fillRoundedRectangle (m.expanded (1.0f), 4.0f);
        g.setColour (Colours::edge.withAlpha (0.6f));
        g.drawRoundedRectangle (m.expanded (1.0f), 4.0f, 1.0f);
        g.setFont (uiFont (11.0f));
        g.setColour (Colours::text);
        const float cw = (bars.getWidth() - 4.0f) * 0.5f;
        crispText (g, "L", juce::Rectangle<float> (bars.getX() - 4.0f, m.getY() - 15.0f, cw + 8.0f, 12.0f), juce::Justification::centred);
        crispText (g, "R", juce::Rectangle<float> (bars.getX() + cw, m.getY() - 15.0f, cw + 8.0f, 12.0f), juce::Justification::centred);
    }
    g.setFont (uiFont (11.0f));
    g.setColour (analog ? Colours::text : juce::Colour (0xff8d969d));
    for (int db : { 0, 6, 12, 18, 24, 36, 48 })
    {
        const float y = bars.getY() + bars.getHeight() * (float) db / 48.0f + (db == 0 ? 4.0f : db == 48 ? -4.0f : 0.0f);
        crispText (g, juce::String (db), juce::Rectangle<float> (m.getRight() + (analog ? 5.0f : 0.0f), y - 7.0f, 20.0f, 14.0f),
                    juce::Justification::centredLeft);
    }
}

void StructQAudioProcessorEditor::resized()
{
    face = {};
    proc.editorWidth.store (getWidth());
    proc.editorHeight.store (getHeight());

    // One layout for every mode, so nothing moves when the console changes.
    const int W = getWidth(), H = getHeight(), fy = H - footerH;
    display.setBounds (0, headerH, W - meterW, fy - headerH);
    meter.setBounds (W - 65, headerH + 21, 43, fy - headerH - 28);

    // ---------------- header
    vu.setBounds (130, 2, 212, headerH - 8);
    const int hy = 10, cx = W / 2;
    int x = juce::jmin (cx - 85, W - 683);
    auto place = [&x] (juce::Component& c, int y, int w, int gap) { c.setBounds (x, y, w, 24); x += w + gap; };
    place (aBtn, hy, 27, 1);
    place (bBtn, hy, 27, 1);
    place (copyBtn, hy, 45, 8);
    place (undoBtn, hy, 45, 1);
    place (redoBtn, hy, 45, 1);
    infoBtn.setBounds (W - 39, hy, 24, 24);
    infoBox.setBounds (getLocalBounds());

    // ---------------- footer: console section from the left, output section from the right
    const int by = fy + 5;
    x = 10;
    place (consoleBtn, by, 144, 18);
    place (driveSl, by, 84, 2);
    place (trimSl, by, 84, 2);
    place (mixSl, by, 86, 2);
    place (osBox, by, 58, 1);
    place (orderBtn, by, 66, 0);

    outVal.setBounds (W - 90, by, 66, 24);
    scaleVal.setBounds (W - 146, by, 52, 24);
    invBtn.setBounds (W - 182, by, 32, 24);
    autoBtn.setBounds (W - 266, by, 82, 24);
    anaBtn.setBounds (W - 404, by, 132, 24);
    modeBox.setBounds (W - 507, by, 100, 24);

    // the footer buttons fill the strip, their lamps sit on its edge
    for (auto* c : { (juce::Component*) &consoleBtn, (juce::Component*) &osBox, (juce::Component*) &orderBtn, (juce::Component*) &modeBox,
                     (juce::Component*) &anaBtn, (juce::Component*) &autoBtn, (juce::Component*) &invBtn })
        c->setBounds (c->getX(), fy, c->getWidth(), footerH);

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

    const auto area = display.getBounds();
    constexpr int mainW = BandPanel::mainWidth;
    const int hgt = BandPanel::panelHeight;
    const auto node = display.getNodePosition (b) + display.getPosition().toFloat();

    const float target = juce::jlimit ((float) area.getX() + 6.0f, (float) juce::jmax (area.getX() + 6, area.getRight() - mainW - 6),
                                       node.x - (float) mainW * 0.5f);
    if (panelX < 0.0f || ! animate)
        panelX = target;
    else
        panelX += (target - panelX) * 0.25f;
    panelBand = b;

    // docked at the bottom; moves to the top when the selected node sits behind it
    const float bottomY = (float) (area.getBottom() - hgt - 4);
    const float targetY = node.y > bottomY - 26.0f ? (float) area.getY() + 10.0f : bottomY;
    if (panelY < 0.0f || ! animate) panelY = targetY;
    else panelY += (targetY - panelY) * 0.3f;
    panel.setBounds (panel.placeAround (juce::roundToInt (panelX), juce::roundToInt (panelY), area));

    panelAlpha = juce::jmin (1.0f, panelAlpha + (animate ? 0.2f : 1.0f));
    panel.setAlpha (panelAlpha);
}

bool StructQAudioProcessorEditor::isCovered()
{
   #if JUCE_MAC
    auto* peer = getPeer();
    if (peer == nullptr) return false;
    const auto view = (id) peer->getNativeHandle();
    const auto window = reinterpret_cast<id (*) (id, SEL)> (objc_msgSend) (view, sel_registerName ("window"));
    const bool visible = window == nil || (reinterpret_cast<unsigned long (*) (id, SEL)> (objc_msgSend) (window, sel_registerName ("occlusionState")) & 2) != 0;
    seenVisible = seenVisible || (window != nil && visible);
    return seenVisible && ! visible;        // a host where the window never counts as visible: always draw
   #else
    return false;
   #endif
}

void StructQAudioProcessorEditor::onFrame()
{
    // Fast screens: about 60 pictures a second are enough. Everything that moves per refresh is told how many
    // refreshes went by, so it looks the same. (Dragging repaints at the full rate by itself.)
    const double time = juce::Time::getMillisecondCounterHiRes();
    if (time - lastFrame < 12.0) { ++skippedFrames; return; }
    const int frames = juce::jmin (4, skippedFrames + 1);
    lastFrame = time;
    skippedFrames = 0;

    Fingerprint settings;
    for (auto* p : proc.getParameters()) settings.add (p->getValue());
    const bool mouseHeld = juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown();
    if (settings.value != lastSettings || mouseHeld || proc.undoManager.wantsRefresh())
    {
        lastSettings = settings.value;
        proc.undoManager.refreshIdle (mouseHeld);
    }
    if (auto* peer = getPeer(); peer == nullptr || ! peer->isShowing()) return;   // a hidden window draws nothing
    if (isCovered()) return;                                                      // nor one behind other windows

    // the whole look follows the console; saturation off = digital
    const bool on = proc.apvts.getRawParameterValue (ID::analogEq)->load() > 0.5f;
    const int model = juce::jlimit (0, 2, juce::roundToInt (proc.apvts.getRawParameterValue (ID::driveType)->load()));
    const int now = on ? 1 + model : 0;
    if (now != console)
    {
        console = now;
        lnf.setDeskStyle (on ? (DeskStyle) model : DeskStyle::Digital);
        for (auto* b : { &osBox, &modeBox }) b->setColour (juce::ComboBox::textColourId, shelfInk());
        consoleBtn.setButtonText ("Console: " + (on ? driveTypeNames()[model] : juce::String ("Off")));
        consoleBtn.setToggleState (on, juce::dontSendNotification);
        for (auto* c : { (juce::Component*) &driveSl, (juce::Component*) &trimSl, (juce::Component*) &mixSl, (juce::Component*) &orderBtn, (juce::Component*) &osBox })
            c->setEnabled (on);
        vu.setVisible (on);
        sendLookAndFeelChange();
        repaint();
    }

    display.refresh (frames, settings.value);
    vu.push (proc.takeDrivePeak (0), proc.takeDrivePeak (1));
    {
        const float l = juce::Decibels::gainToDecibels (proc.takeOutputPeak (0), -100.0f);
        meter.push (l, juce::Decibels::gainToDecibels (proc.takeOutputPeak (1), -100.0f), frames);
    }
    panel.refreshFromParams();
    for (int i = 0; i < frames; ++i) positionPanel (true);
    updateAnalyzerText();

    undoBtn.setEnabled (proc.undoManager.canUndo());
    redoBtn.setEnabled (proc.undoManager.canRedo());
    copyBtn.setEnabled (proc.undoManager.slotsDiffer());
    updateABButtons();

    const bool ag = proc.apvts.getRawParameterValue (ID::autoGain)->load() > 0.5f;
    const float agv = proc.getAutoGainDB();
    autoBtn.setTooltip (ag ? "Auto Gain: " + juce::String (agv > 0 ? "+" : "") + juce::String (agv, 1) + " dB" : juce::String ("Auto Gain (off)"));
    modeBox.setTooltip (proc.apvts.getRawParameterValue (ID::phaseMode)->load() > 0.5f
                            ? "Processing mode - latency " + juce::String (proc.getLatencySamples()) + " samples"
                            : juce::String ("Processing mode"));
    orderBtn.setButtonText (juce::String::fromUTF8 (orderBtn.getToggleState() ? "EQ \xe2\x80\xba Sat" : "Sat \xe2\x80\xba EQ"));
}
