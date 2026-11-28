#include "EQDisplay.h"
#include "LookAndFeel.h"
#include "Widgets.h"

using namespace sq;

namespace
{
void strokeStyled (juce::Graphics& g, const juce::Path& path, float thickness, Placement pl)
{
    juce::PathStrokeType st (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    if (pl == Placement::All)
    {
        g.strokePath (path, st);
        return;
    }
    const float dashT[] = { 9.0f, 5.0f };
    const float dashS[] = { 2.0f, 4.0f };
    juce::Path dashed;
    st.createDashedStroke (dashed, path, pl == Placement::Transient ? dashT : dashS, 2);
    g.fillPath (dashed);
}

juce::String noteName (double f)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int midi = juce::roundToInt (69.0 + 12.0 * std::log2 (f / 440.0));
    if (midi < 0 || midi > 140) return {};
    return juce::String (names[midi % 12]) + juce::String (midi / 12 - 1);
}

float meterY (float db, juce::Rectangle<float> r)
{
    const float t = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
    return r.getBottom() - t * r.getHeight();
}

float toDB (double mag) { return (float) (20.0 * std::log10 (juce::jmax (1.0e-6, mag))); }
}

EQDisplay::EQDisplay (StructQAudioProcessor& p)
    : proc (p), preAna (p.preFifo), postAna (p.postFifo), scAna (p.scFifo)
{
    setWantsKeyboardFocus (true);
    setOpaque (true);

    rangeBtn.setTooltip ("Display range");
    rangeBtn.onClick = [this] { showRangeMenu(); };
    addAndMakeVisible (rangeBtn);
}

float EQDisplay::analyzerRange() const
{
    static const float r[] = { 60.0f, 90.0f, 120.0f };
    return r[juce::jlimit (0, 2, juce::roundToInt (raw (ID::anaRange)))];
}

void EQDisplay::showRangeMenu()
{
    const int cur = juce::roundToInt (raw (ID::dispRange));
    const int ar = juce::roundToInt (raw (ID::anaRange));
    juce::PopupMenu m, ana;
    m.addSectionHeader ("EQ Display Range");
    const char* names[] = { "3 dB", "6 dB", "12 dB", "30 dB" };
    for (int i = 0; i < 4; ++i)
        m.addItem (1 + i, names[i], true, cur == i);
    const char* anames[] = { "60 dB", "90 dB", "120 dB" };
    for (int i = 0; i < 3; ++i)
        ana.addItem (10 + i, anames[i], true, ar == i);
    m.addSeparator();
    m.addSubMenu ("Analyzer Range", ana);

    juce::Component::SafePointer<EQDisplay> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rangeBtn),
        [safe] (int r)
        {
            if (safe == nullptr || r == 0) return;
            const char* id = r >= 10 ? ID::anaRange : ID::dispRange;
            const float v = (float) (r >= 10 ? r - 10 : r - 1);
            if (auto* p = safe->proc.apvts.getParameter (id))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 (v));
                p->endChangeGesture();
            }
            safe->background = {};
        });
}

// ================================================================ mapping
juce::Rectangle<float> EQDisplay::getPlotArea() const
{
    return getLocalBounds().toFloat().withTrimmedRight (meterWidth);
}

float EQDisplay::xForFreq (double f) const
{
    const auto p = getPlotArea();
    return p.getX() + p.getWidth() * (float) (std::log (juce::jmax (f, fMin) / fMin) / std::log (fMax / fMin));
}

double EQDisplay::freqForX (float x) const
{
    const auto p = getPlotArea();
    const double t = (double) ((x - p.getX()) / juce::jmax (1.0f, p.getWidth()));
    return fMin * std::pow (fMax / fMin, t);
}

float EQDisplay::displayRange() const
{
    static const float r[] = { 3.0f, 6.0f, 12.0f, 30.0f };
    return r[juce::jlimit (0, 3, juce::roundToInt (raw (ID::dispRange)))];
}

float EQDisplay::gainScale() const { return raw (ID::gainScale) / 100.0f; }
float EQDisplay::displayGain (const BandParams& p) const { return p.gain * gainScale(); }

float EQDisplay::yForDB (float db) const
{
    const auto p = getPlotArea();
    return p.getCentreY() - db / displayRange() * p.getHeight() * 0.42f;
}

float EQDisplay::dbForY (float y) const
{
    const auto p = getPlotArea();
    return (p.getCentreY() - y) / (p.getHeight() * 0.42f) * displayRange();
}

float EQDisplay::yForSpec (float db) const
{
    const auto p = getPlotArea();
    return p.getY() + (specTop - db) / analyzerRange() * p.getHeight();
}

// ================================================================ params
float EQDisplay::raw (const juce::String& id) const
{
    if (auto* v = proc.apvts.getRawParameterValue (id))
        return v->load();
    return 0.0f;
}

float EQDisplay::bandValue (int band, const char* name) const { return raw (ID::band (band, name)); }

void EQDisplay::setBandValue (int band, const char* name, float value)
{
    if (auto* p = proc.apvts.getParameter (ID::band (band, name)))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void EQDisplay::beginGesture (int band, const char* name)
{
    if (auto* p = proc.apvts.getParameter (ID::band (band, name)))
        p->beginChangeGesture();
}

void EQDisplay::endGesture (int band, const char* name)
{
    if (auto* p = proc.apvts.getParameter (ID::band (band, name)))
        p->endChangeGesture();
}

void EQDisplay::setBandValueWithGesture (int band, const char* name, float value)
{
    beginGesture (band, name);
    setBandValue (band, name, value);
    endGesture (band, name);
}

// ================================================================ selection
int EQDisplay::countSelected() const
{
    int n = 0;
    for (bool s : sel) n += s ? 1 : 0;
    return n;
}

void EQDisplay::clearSelection()
{
    sel.fill (false);
    primary = -1;
}

void EQDisplay::notifySelection()
{
    if (onSelectionChanged) onSelectionChanged (primary);
    repaint();
}

void EQDisplay::setSelectedBand (int band)
{
    clearSelection();
    if (band >= 0) { sel[(size_t) band] = true; primary = band; }
    notifySelection();
}

void EQDisplay::navigateBand (int direction)
{
    std::vector<std::pair<float, int>> act;
    for (int b = 0; b < kNumBands; ++b)
        if (bandValue (b, "active") > 0.5f) act.push_back ({ bandValue (b, "freq"), b });
    if (act.empty()) return;
    std::sort (act.begin(), act.end());
    int idx = 0;
    for (int i = 0; i < (int) act.size(); ++i) if (act[(size_t) i].second == primary) idx = i;
    idx = (idx + direction + (int) act.size()) % (int) act.size();
    setSelectedBand (act[(size_t) idx].second);
}

// ================================================================ node label
juce::Rectangle<float> EQDisplay::labelBounds (int band) const
{
    const auto bpm = proc.getBandParams (band);
    const auto pos = getNodePosition (band);
    const auto p = getPlotArea();
    constexpr float w = 128.0f, h = 50.0f, gap = 20.0f;
    bool above = ! typeHasGain (bpm.type) || displayGain (bpm) >= 0.0f;
    if (above && pos.y - gap - h < p.getY() + 2.0f) above = false;
    // below the node only if it stays clear of the band panel docked at the bottom
    if (! above && pos.y + gap + h > p.getBottom() - 150.0f) above = true;
    const float x = juce::jlimit (p.getX() + 4.0f, p.getRight() - w - 4.0f, pos.x - w * 0.5f);
    return { x, above ? pos.y - gap - h : pos.y + gap, w, h };
}

EQDisplay::LabelPart EQDisplay::labelPartAt (juce::Point<float> pt) const
{
    if (labelBand < 0) return LabelPart::None;
    const auto r = labelBounds (labelBand);
    if (! r.contains (pt)) return LabelPart::None;
    const float lx = pt.x - r.getX(), ly = pt.y - r.getY();
    if (ly < 18.0f)
    {
        if (lx < 22.0f) return LabelPart::Power;
        if (lx > r.getWidth() - 22.0f) return LabelPart::Close;
        if (lx > r.getWidth() - 44.0f) return LabelPart::Solo;
    }
    else if (ly > 32.0f)
    {
        if (lx < 22.0f) return LabelPart::Shape;
        if (lx > r.getWidth() - 22.0f) return LabelPart::Menu;
    }
    return LabelPart::Body;
}

void EQDisplay::updateLabelBand (juce::Point<float> pos)
{
    if (dragging) { labelBand = primary; labelHover = LabelPart::None; return; }

    const int h = hitTestNode (pos);
    if (h >= 0)
        labelBand = h;
    else if (labelBand >= 0 && bandValue (labelBand, "active") > 0.5f)
    {
        // keep the label while the pointer travels from the node to the label (hover bridge)
        const auto node = getNodePosition (labelBand);
        const auto bridge = labelBounds (labelBand).getUnion (juce::Rectangle<float> (node.x - 14.0f, node.y - 14.0f, 28.0f, 28.0f))
                                                   .expanded (4.0f);
        if (! bridge.contains (pos)) labelBand = -1;
    }
    else
        labelBand = -1;

    labelHover = labelPartAt (pos);
}

void EQDisplay::drawNodeLabel (juce::Graphics& g, int band)
{
    if (band < 0) return;
    const auto bpm = proc.getBandParams (band);
    if (! bpm.active) return;

    const auto r = labelBounds (band);
    const auto node = getNodePosition (band);
    const auto col = bandColour (band);
    const bool soloOn = proc.soloBand.load() == band;

    // box + small pointer towards the node
    juce::Path box;
    box.addRoundedRectangle (r, 6.0f);
    const bool above = r.getBottom() <= node.y;
    const float px = juce::jlimit (r.getX() + 10.0f, r.getRight() - 10.0f, node.x);
    if (above) box.addTriangle (px - 5.0f, r.getBottom(), px + 5.0f, r.getBottom(), px, r.getBottom() + 5.0f);
    else       box.addTriangle (px - 5.0f, r.getY(), px + 5.0f, r.getY(), px, r.getY() - 5.0f);
    g.setColour (Colours::popup.withAlpha (0.94f));
    g.fillPath (box);
    g.setColour (col.withAlpha (0.45f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    auto hoverBg = [&] (LabelPart part, juce::Rectangle<float> a)
    {
        if (labelHover == part)
        {
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.fillRoundedRectangle (a, 3.0f);
        }
    };
    const juce::PathStrokeType st (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // row 1: power | frequency | headphones | close
    auto pw = juce::Rectangle<float> (r.getX() + 3.0f, r.getY() + 2.0f, 17.0f, 15.0f);
    hoverBg (LabelPart::Power, pw);
    {
        const auto c = pw.getCentre(); const float s = 4.2f;
        juce::Path p;
        p.addCentredArc (c.x, c.y + 0.5f, s, s, 0.0f, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
        p.startNewSubPath (c.x, c.y - s - 1.0f); p.lineTo (c.x, c.y);
        g.setColour (bpm.bypass ? Colours::textDim.withAlpha (0.6f) : col);
        g.strokePath (p, st);
    }
    auto cl = juce::Rectangle<float> (r.getRight() - 20.0f, r.getY() + 2.0f, 17.0f, 15.0f);
    hoverBg (LabelPart::Close, cl);
    {
        const auto c = cl.getCentre(); const float s = 3.5f;
        juce::Path p;
        p.startNewSubPath (c.x - s, c.y - s); p.lineTo (c.x + s, c.y + s);
        p.startNewSubPath (c.x + s, c.y - s); p.lineTo (c.x - s, c.y + s);
        g.setColour (labelHover == LabelPart::Close ? Colours::text : Colours::textDim);
        g.strokePath (p, st);
    }
    auto hp = juce::Rectangle<float> (r.getRight() - 41.0f, r.getY() + 2.0f, 18.0f, 15.0f);
    if (soloOn) { g.setColour (col.withAlpha (0.3f)); g.fillRoundedRectangle (hp, 3.0f); }
    hoverBg (LabelPart::Solo, hp);
    {
        const auto c = hp.getCentre(); const float s = 4.4f;
        juce::Path p;
        p.addCentredArc (c.x, c.y + 1.0f, s, s, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
        p.addRoundedRectangle (c.x - s * 1.25f, c.y + 0.5f, s * 0.55f, s * 1.05f, 1.0f);
        p.addRoundedRectangle (c.x + s * 0.7f, c.y + 0.5f, s * 0.55f, s * 1.05f, 1.0f);
        g.setColour (soloOn ? col.brighter (0.4f) : (labelHover == LabelPart::Solo ? Colours::text : Colours::textDim));
        g.strokePath (p, st);
    }

    g.setFont (uiFont (11.5f));
    g.setColour (Colours::text);
    g.drawText (freqToString (bpm.freq), juce::Rectangle<float> (r.getX() + 20.0f, r.getY() + 1.0f, r.getWidth() - 62.0f, 17.0f),
                juce::Justification::centred, false);

    // row 2: gain (or note for shapes without gain)
    juce::String row2;
    if (typeHasGain (bpm.type))
    {
        const float gd = displayGain (bpm);
        row2 << (gd > 0.0f ? "+" : "") << juce::String (gd, 2) << " dB";
    }
    else
        row2 = noteName (bpm.freq);
    g.drawText (row2, juce::Rectangle<float> (r.getX() + 20.0f, r.getY() + 16.0f, r.getWidth() - 40.0f, 17.0f),
                juce::Justification::centred, false);

    // row 3: shape | Q | menu
    auto sh = juce::Rectangle<float> (r.getX() + 3.0f, r.getY() + 33.0f, 18.0f, 14.0f);
    hoverBg (LabelPart::Shape, sh);
    drawFilterShapeIcon (g, sh.reduced (3.0f, 3.0f), bpm.type, Colours::textDim, 1.2f);
    g.setColour (Colours::text);
    g.drawText ("Q: " + juce::String (bpm.q, 3), juce::Rectangle<float> (r.getX() + 20.0f, r.getY() + 32.0f, r.getWidth() - 40.0f, 16.0f),
                juce::Justification::centred, false);
    auto mn = juce::Rectangle<float> (r.getRight() - 20.0f, r.getY() + 33.0f, 17.0f, 14.0f);
    hoverBg (LabelPart::Menu, mn);
    {
        const auto c = mn.getCentre();
        juce::Path p;
        p.startNewSubPath (c.x - 3.5f, c.y - 1.5f); p.lineTo (c.x, c.y + 2.0f); p.lineTo (c.x + 3.5f, c.y - 1.5f);
        g.setColour (labelHover == LabelPart::Menu ? Colours::text : Colours::textDim);
        g.strokePath (p, st);
    }
}

juce::Point<float> EQDisplay::getNodePosition (int band) const
{
    const auto bpm = proc.getBandParams (band);
    const auto p = getPlotArea();
    const float x = xForFreq (bpm.freq);
    const float y = typeHasGain (bpm.type) ? yForDB (displayGain (bpm)) : yForDB (0.0f);
    return { juce::jlimit (p.getX(), p.getRight(), x), juce::jlimit (p.getY() + 2.0f, p.getBottom() - 2.0f, y) };
}

juce::Point<float> EQDisplay::rangeHandlePos (int b) const
{
    const auto bp = proc.getBandParams (b);
    const auto p = getPlotArea();
    const float y = juce::jlimit (p.getY(), p.getBottom(), yForDB ((bp.gain + bp.range) * gainScale()));
    return { getNodePosition (b).x, y };
}

int EQDisplay::hitTestRange (juce::Point<float> pos) const
{
    int best = -1;
    float bestD = 9.0f;
    for (int b = 0; b < kNumBands; ++b)
    {
        if (bandValue (b, "active") < 0.5f || bandValue (b, "dyn") < 0.5f || bandValue (b, "bypass") > 0.5f) continue;
        const auto bp = proc.getBandParams (b);
        if (! typeHasGain (bp.type)) continue;
        const float d = rangeHandlePos (b).getDistanceFrom (pos);
        if (d < bestD && getNodePosition (b).getDistanceFrom (pos) > 6.0f) { bestD = d; best = b; }
    }
    return best;
}

int EQDisplay::hitTestNode (juce::Point<float> pos) const
{
    int best = -1;
    float bestD = 13.0f;
    for (int b = 0; b < kNumBands; ++b)
    {
        if (bandValue (b, "active") < 0.5f) continue;
        const float d = getNodePosition (b).getDistanceFrom (pos);
        if (d < bestD || (d <= bestD + 0.01f && b == primary))
        {
            bestD = d;
            best = b;
        }
    }
    return best;
}

int EQDisplay::createBandAt (juce::Point<float> pos)
{
    int free = -1;
    for (int b = 0; b < kNumBands; ++b)
        if (bandValue (b, "active") < 0.5f) { free = b; break; }
    if (free < 0) return -1;

    proc.undoManager.beginNewTransaction ("Add band");

    const float f = (float) juce::jlimit (10.0, 30000.0, freqForX (pos.x));
    const float scale = gainScale();
    float g = juce::jlimit (-30.0f, 30.0f, dbForY (pos.y));
    g = std::abs (scale) > 0.01f ? juce::jlimit (-30.0f, 30.0f, g / scale) : 0.0f;

    FilterType type = FilterType::Bell;
    if (f < 30.0f) type = FilterType::LowCut;
    else if (f > 17000.0f) type = FilterType::HighCut;

    setBandValueWithGesture (free, "type", (float) (int) type);
    setBandValueWithGesture (free, "freq", f);
    setBandValueWithGesture (free, "gain", type == FilterType::Bell ? g : 0.0f);
    setBandValueWithGesture (free, "q", 1.0f);
    setBandValueWithGesture (free, "slope", type == FilterType::Bell ? 1.0f : 3.0f);
    setBandValueWithGesture (free, "chan", 0.0f);
    setBandValueWithGesture (free, "place", 0.0f);
    setBandValueWithGesture (free, "dyn", 0.0f);
    setBandValueWithGesture (free, "sc", 0.0f);
    setBandValueWithGesture (free, "bypass", 0.0f);
    setBandValueWithGesture (free, "thr", -30.0f);
    setBandValueWithGesture (free, "range", -6.0f);
    setBandValueWithGesture (free, "active", 1.0f);

    cache[(size_t) free].valid = false;
    setSelectedBand (free);
    return free;
}

void EQDisplay::deleteBand (int band)
{
    if (band < 0) return;
    proc.undoManager.beginNewTransaction ("Delete band");
    setBandValueWithGesture (band, "active", 0.0f);
    if (proc.soloBand.load() == band) proc.soloBand.store (-1);
    sel[(size_t) band] = false;
    if (primary == band)
    {
        primary = -1;
        for (int b = 0; b < kNumBands; ++b) if (sel[(size_t) b]) { primary = b; break; }
    }
    if (hover == band) hover = -1;
    if (labelBand == band) labelBand = -1;
    notifySelection();
}

void EQDisplay::showBandMenu (int band)
{
    juce::PopupMenu m;
    const int place = juce::roundToInt (bandValue (band, "place"));
    const int chan = juce::roundToInt (bandValue (band, "chan"));
    const bool byp = bandValue (band, "bypass") > 0.5f;
    m.addSectionHeader ("Band " + juce::String (band + 1));

    juce::PopupMenu shapes, placements, channels;
    const auto names = filterTypeNames();
    const int type = juce::roundToInt (bandValue (band, "type"));
    for (int i = 0; i < names.size(); ++i)
        shapes.addItem (20 + i, names[i], true, type == i);
    const auto pn = placementNames();
    for (int i = 0; i < pn.size(); ++i)
        placements.addItem (10 + i, pn[i], true, place == i);
    const auto cn = channelNames();
    for (int i = 0; i < cn.size(); ++i)
        channels.addItem (40 + i, cn[i], true, chan == i);

    m.addSubMenu ("Shape", shapes);
    if (raw (ID::tsOn) > 0.5f)
        m.addSubMenu ("T/S Placement", placements);
    m.addSubMenu ("Stereo Placement", channels);
    m.addSeparator();
    m.addItem (2, "Bypass", true, byp);
    m.addItem (3, "Dynamic EQ", true, bandValue (band, "dyn") > 0.5f);
    m.addItem (4, "Solo (audition)", true, proc.soloBand.load() == band);
    m.addSeparator();
    m.addItem (5, "Reset Gain");
    m.addItem (1, countSelected() > 1 ? "Delete Selected Bands" : "Delete Band");

    juce::Component::SafePointer<EQDisplay> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
        [safe, band] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto* d = safe.getComponent();
            d->proc.undoManager.beginNewTransaction();
            if (r == 1)
            {
                for (int b = 0; b < kNumBands; ++b)
                    if (d->sel[(size_t) b] && b != band) d->deleteBand (b);
                d->deleteBand (band);
            }
            else if (r == 2) d->setBandValueWithGesture (band, "bypass", d->bandValue (band, "bypass") > 0.5f ? 0.0f : 1.0f);
            else if (r == 3) d->setBandValueWithGesture (band, "dyn", d->bandValue (band, "dyn") > 0.5f ? 0.0f : 1.0f);
            else if (r == 4) d->proc.soloBand.store (d->proc.soloBand.load() == band ? -1 : band);
            else if (r == 5) d->setBandValueWithGesture (band, "gain", 0.0f);
            else if (r >= 10 && r <= 12) d->setBandValueWithGesture (band, "place", (float) (r - 10));
            else if (r >= 20 && r < 20 + kNumTypes) d->setBandValueWithGesture (band, "type", (float) (r - 20));
            else if (r >= 40 && r <= 44) d->setBandValueWithGesture (band, "chan", (float) (r - 40));
        });
}

// ================================================================ mouse
void EQDisplay::mouseMove (const juce::MouseEvent& e)
{
    cursor = e.position;
    cursorInside = true;
    const int h = hitTestNode (e.position);
    if (h != hover) hover = h;
    updateLabelBand (e.position);
    const int rh = h >= 0 ? -1 : hitTestRange (e.position);
    if (rh != rangeHover) { rangeHover = rh; repaint(); }
    if (rh >= 0) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); return; }
    const bool onLabelButton = labelHover != LabelPart::None && labelHover != LabelPart::Body;
    setMouseCursor (h >= 0 || onLabelButton ? juce::MouseCursor::PointingHandCursor
                                            : (labelHover == LabelPart::Body ? juce::MouseCursor::NormalCursor
                                                                             : juce::MouseCursor::CrosshairCursor));
}

void EQDisplay::mouseExit (const juce::MouseEvent&)
{
    cursorInside = false;
    hover = -1;
    if (! dragging && labelPressed == LabelPart::None) { labelBand = -1; labelHover = LabelPart::None; }
}

void EQDisplay::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    proc.undoManager.beginNewTransaction();
    lastMouse = e.position;

    // node label buttons (power / solo / close / menu)
    if (labelBand >= 0 && ! e.mods.isPopupMenu())
    {
        const auto part = labelPartAt (e.position);
        if (part != LabelPart::None)
        {
            const int b = labelBand;
            labelPressed = part;
            switch (part)
            {
                case LabelPart::Power:
                    setBandValueWithGesture (b, "bypass", bandValue (b, "bypass") > 0.5f ? 0.0f : 1.0f);
                    break;
                case LabelPart::Solo:
                    soloWasOn = proc.soloBand.load() == b;
                    proc.soloBand.store (b);
                    soloPressMs = juce::Time::getMillisecondCounter();
                    soloSweepBand = b;
                    soloSweepFreq = bandValue (b, "freq");
                    soloSweepX = e.position.x;
                    soloSwept = false;
                    beginGesture (b, "freq");
                    break;
                case LabelPart::Close:
                    labelPressed = LabelPart::None;
                    labelBand = -1;
                    deleteBand (b);
                    break;
                case LabelPart::Menu:
                case LabelPart::Shape:
                    labelPressed = LabelPart::None;
                    if (! sel[(size_t) b]) { clearSelection(); sel[(size_t) b] = true; }
                    primary = b;
                    notifySelection();
                    showBandMenu (b);
                    break;
                default:
                    if (! sel[(size_t) b]) { clearSelection(); sel[(size_t) b] = true; }
                    primary = b;
                    notifySelection();
                    break;
            }
            repaint();
            return;
        }
    }

    if (! e.mods.isPopupMenu())
    {
        const int rb = hitTestRange (e.position);
        if (rb >= 0)
        {
            if (! sel[(size_t) rb]) { clearSelection(); sel[(size_t) rb] = true; }
            primary = rb;
            notifySelection();
            rangeDragBand = rb;
            rangeGrabOffset = e.position.y - rangeHandlePos (rb).y;
            beginGesture (rb, "range");
            repaint();
            return;
        }
    }

    const int h = hitTestNode (e.position);

    if (e.mods.isPopupMenu())
    {
        if (h >= 0)
        {
            if (! sel[(size_t) h]) { clearSelection(); sel[(size_t) h] = true; }
            primary = h;
            notifySelection();
            showBandMenu (h);
        }
        return;
    }

    if (h < 0)
    {
        if (! e.mods.isShiftDown()) clearSelection();
        if (! e.mods.isShiftDown() && getPlotArea().contains (e.position))
        {
            // Pro-Q: press on an empty spot and drag -> a new band follows the mouse
            pendingCreate = true;
            pendingPos = e.position;
            notifySelection();
            return;
        }
        lassoActive = true;
        lassoStart = e.position;
        lassoRect = {};
        notifySelection();
        return;
    }

    if (e.mods.isCommandDown() && ! e.mods.isShiftDown())
    {
        setBandValueWithGesture (h, "bypass", bandValue (h, "bypass") > 0.5f ? 0.0f : 1.0f);
        return;
    }

    if (e.mods.isShiftDown())
    {
        sel[(size_t) h] = ! sel[(size_t) h];
        if (sel[(size_t) h]) primary = h;
        else if (primary == h)
        {
            primary = -1;
            for (int b = 0; b < kNumBands; ++b) if (sel[(size_t) b]) { primary = b; break; }
        }
    }
    else
    {
        if (! sel[(size_t) h]) clearSelection();
        sel[(size_t) h] = true;
        primary = h;
    }
    notifySelection();

    if (! sel[(size_t) h]) return;

    if (e.mods.isAltDown())
    {
        proc.soloBand.store (h);
        soloByDrag = true;
    }

    startNodeDrag (h);
}

void EQDisplay::startNodeDrag (int h)
{
    dragging = true;
    dragAnchor = getNodePosition (h);
    dragAccum = {};
    const float scale = gainScale();
    for (int b = 0; b < kNumBands; ++b)
    {
        if (! sel[(size_t) b]) continue;
        const auto bp = proc.getBandParams (b);
        startFreq[(size_t) b] = bp.freq;
        startGain[(size_t) b] = bp.gain * scale;
        startHasGain[(size_t) b] = typeHasGain (bp.type);
        beginGesture (b, "freq");
        if (startHasGain[(size_t) b]) beginGesture (b, "gain");
    }
}

void EQDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (rangeDragBand >= 0)
    {
        const auto bp = proc.getBandParams (rangeDragBand);
        const float gs = gainScale();
        if (std::abs (gs) > 0.01f)
        {
            const float target = dbForY (e.position.y - rangeGrabOffset) / gs;
            const float fine = e.mods.isShiftDown() ? 0.25f : 1.0f;
            const float r = bp.range + (target - bp.gain - bp.range) * fine;
            setBandValue (rangeDragBand, "range", juce::jlimit (-30.0f, 30.0f, r));
        }
        return;
    }

    if (labelPressed == LabelPart::Solo && soloSweepBand >= 0)
    {
        // hold the headphone and drag left/right: sweep the soloed band's frequency
        if (std::abs (e.position.x - soloSweepX) > 2.0f) soloSwept = true;
        if (soloSwept)
        {
            const double ratio = freqForX (e.position.x) / juce::jmax (1.0, freqForX (soloSweepX));
            setBandValue (soloSweepBand, "freq", (float) juce::jlimit (10.0, 30000.0, (double) soloSweepFreq * ratio));
        }
        return;
    }

    if (pendingCreate)
    {
        if (e.position.getDistanceFrom (pendingPos) < 3.0f) return;
        pendingCreate = false;
        const int b = createBandAt (pendingPos);
        if (b < 0) return;
        clearSelection();
        sel[(size_t) b] = true;
        primary = b;
        notifySelection();
        startNodeDrag (b);
        lastMouse = pendingPos;
    }

    if (lassoActive)
    {
        lassoRect = juce::Rectangle<float> (lassoStart, e.position);
        if (! e.mods.isShiftDown()) sel.fill (false);
        primary = -1;
        for (int b = 0; b < kNumBands; ++b)
        {
            if (bandValue (b, "active") < 0.5f) continue;
            if (lassoRect.contains (getNodePosition (b)))
            {
                sel[(size_t) b] = true;
                if (primary < 0) primary = b;
            }
        }
        if (primary < 0)
            for (int b = 0; b < kNumBands; ++b) if (sel[(size_t) b]) { primary = b; break; }
        repaint();
        return;
    }

    if (! dragging || primary < 0) return;

    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    dragAccum += (e.position - lastMouse) * fine;
    lastMouse = e.position;

    const auto p = getPlotArea();
    auto target = dragAnchor + dragAccum;
    target.x = juce::jlimit (p.getX(), p.getRight(), target.x);
    target.y = juce::jlimit (p.getY(), p.getBottom(), target.y);

    const double ratio = freqForX (target.x) / juce::jmax (1.0f, startFreq[(size_t) primary]);
    const float dDB = dbForY (target.y) - (startHasGain[(size_t) primary] ? startGain[(size_t) primary] : 0.0f);
    const float scale = gainScale();

    for (int b = 0; b < kNumBands; ++b)
    {
        if (! sel[(size_t) b]) continue;
        setBandValue (b, "freq", (float) juce::jlimit (10.0, 30000.0, (double) startFreq[(size_t) b] * ratio));
        if (startHasGain[(size_t) b] && std::abs (scale) > 0.01f)
        {
            const float gd = juce::jlimit (-30.0f, 30.0f, startGain[(size_t) b] + dDB);
            setBandValue (b, "gain", juce::jlimit (-30.0f, 30.0f, gd / scale));
        }
    }
}

void EQDisplay::mouseUp (const juce::MouseEvent&)
{
    pendingCreate = false;
    if (rangeDragBand >= 0)
    {
        endGesture (rangeDragBand, "range");
        rangeDragBand = -1;
        repaint();
        return;
    }
    if (labelPressed != LabelPart::None)
    {
        if (labelPressed == LabelPart::Solo)
        {
            const bool held = juce::Time::getMillisecondCounter() - soloPressMs > 350;
            if (held || soloWasOn || soloSwept) proc.soloBand.store (-1);   // hold/sweep = momentary audition, click = toggle
            if (soloSweepBand >= 0) endGesture (soloSweepBand, "freq");
            soloSweepBand = -1;
        }
        labelPressed = LabelPart::None;
        repaint();
        return;
    }
    if (dragging)
    {
        for (int b = 0; b < kNumBands; ++b)
        {
            if (! sel[(size_t) b]) continue;
            endGesture (b, "freq");
            if (startHasGain[(size_t) b]) endGesture (b, "gain");
        }
    }
    if (soloByDrag)
    {
        proc.soloBand.store (-1);
        soloByDrag = false;
    }
    if (lassoActive)
    {
        lassoActive = false;
        notifySelection();
    }
    dragging = false;
    repaint();
}

void EQDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (labelPartAt (e.position) != LabelPart::None) return;
    const int h = hitTestNode (e.position);
    if (h >= 0) deleteBand (h);
    else if (getPlotArea().contains (e.position)) createBandAt (e.position);
}

void EQDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    proc.undoManager.wheelTouched();
    const int h = hitTestNode (e.position);
    std::array<bool, kNumBands> targets {};
    if (h >= 0 && ! sel[(size_t) h]) targets[(size_t) h] = true;
    else targets = sel;

    const float dir = w.isReversed ? -1.0f : 1.0f;
    const float delta = (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : w.deltaX) * dir;
    const float factor = std::pow (2.0f, delta * (e.mods.isShiftDown() ? 0.3f : 1.5f));

    for (int b = 0; b < kNumBands; ++b)
    {
        if (! targets[(size_t) b] || bandValue (b, "active") < 0.5f) continue;
        setBandValueWithGesture (b, "q", juce::jlimit (0.025f, 40.0f, bandValue (b, "q") * factor));
    }
}

bool EQDisplay::keyPressed (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();

    if (mods.isCommandDown() && k.getKeyCode() == 'Z')
    {
        if (mods.isShiftDown()) proc.undoManager.redo(); else proc.undoManager.undo();
        return true;
    }
    if (mods.isCommandDown() && k.getKeyCode() == 'A')
    {
        clearSelection();
        for (int b = 0; b < kNumBands; ++b)
            if (bandValue (b, "active") > 0.5f) { sel[(size_t) b] = true; if (primary < 0) primary = b; }
        notifySelection();
        return true;
    }
    if (k == juce::KeyPress::escapeKey) { clearSelection(); notifySelection(); return true; }

    if (countSelected() == 0) return false;

    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)
    {
        for (int b = 0; b < kNumBands; ++b)
            if (sel[(size_t) b]) deleteBand (b);
        return true;
    }

    const bool fine = mods.isShiftDown();
    const int code = k.getKeyCode();
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey
        || code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        proc.undoManager.beginNewTransaction();
        for (int b = 0; b < kNumBands; ++b)
        {
            if (! sel[(size_t) b]) continue;
            if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
            {
                const float step = (fine ? 0.1f : 0.5f) * (code == juce::KeyPress::upKey ? 1.0f : -1.0f);
                setBandValueWithGesture (b, "gain", juce::jlimit (-30.0f, 30.0f, bandValue (b, "gain") + step));
            }
            else
            {
                const float semis = (fine ? 0.1f : 1.0f) * (code == juce::KeyPress::rightKey ? 1.0f : -1.0f);
                setBandValueWithGesture (b, "freq", juce::jlimit (10.0f, 30000.0f, bandValue (b, "freq") * std::pow (2.0f, semis / 12.0f)));
            }
        }
        return true;
    }
    return false;
}

// ================================================================ caches
void EQDisplay::resized()
{
    geomWidth = -1.0f;
    background = {};
    const auto p = getPlotArea();
    rangeBtn.setBounds (juce::roundToInt (p.getRight()) - 62, 6, 56, 20);
}

void EQDisplay::updateGeometry()
{
    const auto p = getPlotArea();
    const double fs = proc.getDisplaySampleRate();
    if (p.getWidth() == geomWidth && fs == geomFs) return;

    geomWidth = p.getWidth();
    geomFs = fs;
    const int np = juce::jmax (2, (int) (p.getWidth() / 2.0f) + 1);
    xs.resize ((size_t) np);
    ws.resize ((size_t) np);
    int last = np - 1;
    for (int i = 0; i < np; ++i)
    {
        xs[(size_t) i] = p.getX() + p.getWidth() * (float) i / (float) (np - 1);
        const double f = freqForX (xs[(size_t) i]);
        if (f >= fs * 0.4999 && last == np - 1) last = juce::jmax (1, i - 1);
        ws[(size_t) i] = 2.0 * kPi * juce::jmin (f, fs * 0.4999) / fs;
    }
    curveCount = last + 1;
    for (auto& c : cache) c.valid = false;
}

void EQDisplay::updateCurveCache (int b, const BandParams& bp, float dyn)
{
    auto& c = cache[(size_t) b];
    const float scale = gainScale();
    if (c.valid && c.params == bp && std::abs (c.dyn - dyn) < 0.01f && c.scale == scale)
        return;

    const double fs = geomFs;
    auto spec = toSpec (bp);
    spec.gainDB *= scale;
    const SectionSet ssStatic = FilterDesign::design (spec, fs);
    spec.gainDB += dyn;
    const bool dynamic = std::abs (dyn) > 0.001f;
    const SectionSet ss = dynamic ? FilterDesign::design (spec, fs) : ssStatic;

    c.db.resize ((size_t) curveCount);
    c.dbStatic.resize ((size_t) curveCount);
    for (int i = 0; i < curveCount; ++i)
    {
        c.db[(size_t) i] = toDB (std::abs (ss.response (ws[(size_t) i])));
        c.dbStatic[(size_t) i] = dynamic ? toDB (std::abs (ssStatic.response (ws[(size_t) i]))) : c.db[(size_t) i];
    }
    c.params = bp;
    c.dyn = dyn;
    c.scale = scale;
    c.valid = true;
}

void EQDisplay::rebuildBackground()
{
    const auto bounds = getLocalBounds();
    if (bounds.isEmpty()) return;
    float scaleF = 2.0f;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
        scaleF = juce::jmax (1.0f, (float) d->scale);

    background = juce::Image (juce::Image::ARGB, juce::roundToInt ((float) bounds.getWidth() * scaleF),
                              juce::roundToInt ((float) bounds.getHeight() * scaleF), true);
    juce::Graphics g (background);
    g.addTransform (juce::AffineTransform::scale (scaleF));

    const auto p = getPlotArea();
    g.setGradientFill (juce::ColourGradient (Colours::plotTop, 0, p.getY(), Colours::plotBottom, 0, p.getBottom(), false));
    g.fillRect (p);
    if (! isAnalogTheme())
    {
    juce::ColourGradient glow (Colours::accent.withAlpha ((juce::uint8) 0x16), p.getCentreX(), p.getCentreY(), juce::Colour (0x00000000), p.getX(), p.getY(), true);
    g.setGradientFill (glow);
    g.fillRect (p);
    }

    for (double decade = 10.0; decade <= 10000.0; decade *= 10.0)
        for (int m = 1; m <= 9; ++m)
        {
            const double f = decade * m;
            if (f < fMin || f > fMax) continue;
            g.setColour (juce::Colours::white.withAlpha (m == 1 ? 0.075f : 0.03f));
            g.drawVerticalLine (juce::roundToInt (xForFreq (f)), p.getY(), p.getBottom());
        }

    const float range = displayRange();
    const float step = range <= 3.0f ? 1.0f : range <= 6.0f ? 2.0f : range <= 12.0f ? 3.0f : 6.0f;
    for (float db = -range; db <= range + 0.01f; db += step)
    {
        const bool zero = std::abs (db) < 0.01f;
        g.setColour (juce::Colours::white.withAlpha (zero ? 0.12f : 0.035f));
        g.drawHorizontalLine (juce::roundToInt (yForDB (db)), p.getX(), p.getRight());
    }

    g.setFont (uiFont (10.0f));
    g.setColour (Colours::textDim.withAlpha (0.85f));
    const double labels[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
    for (double f : labels)
    {
        const float x = xForFreq (f);
        const juce::String s = f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f);
        g.drawText (s, juce::Rectangle<float> (x - 20.0f, p.getBottom() - 17.0f, 40.0f, 14.0f), juce::Justification::centred);
    }
    // EQ scale (warm) + analyzer scale (grey), right edge
    for (float d = -range; d <= range + 0.01f; d += step)
    {
        const float y = yForDB (d);
        if (y < p.getY() + 30.0f || y > p.getBottom() - 22.0f) continue;
        g.setColour (std::abs (d) < 0.01f ? Colours::text.withAlpha (0.85f) : juce::Colour (0xffe0b45a).withAlpha (0.8f));
        const float dv = std::abs (d - std::round (d)) > 0.01f ? d : std::round (d);
        g.drawText ((dv > 0 ? "+" : "") + juce::String (dv, std::abs (dv - std::round (dv)) > 0.01f ? 1 : 0),
                    juce::Rectangle<float> (p.getRight() - 66.0f, y - 7.0f, 30.0f, 14.0f), juce::Justification::centredRight);
    }
    {
        const float ar = analyzerRange();
        const float astep = ar <= 60.0f ? 10.0f : ar <= 90.0f ? 10.0f : 20.0f;
        g.setFont (uiFont (9.5f));
        for (float d = 0.0f; d >= -ar + 0.01f; d -= astep)
        {
            const float y = yForSpec (d);
            if (y < p.getY() + 30.0f || y > p.getBottom() - 22.0f) continue;
            g.setColour (Colours::textDim.withAlpha (0.45f));
            g.drawText (juce::String ((int) d), juce::Rectangle<float> (p.getRight() - 32.0f, y - 7.0f, 28.0f, 14.0f), juce::Justification::centredRight);
        }
    }

    auto m = bounds.toFloat().removeFromRight (meterWidth);
    g.setColour (Colours::plotBottom.brighter (0.02f));
    g.fillRect (m);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawVerticalLine (bounds.getWidth() - (int) meterWidth, 0.0f, (float) bounds.getHeight());

    bgRange = range;
    bgScale = analyzerRange();
}

// ================================================================ frame update
void EQDisplay::refresh()
{
    const double fs = proc.getDisplaySampleRate();
    SpectrumAnalyzer::Settings s;
    s.resolution = juce::roundToInt (raw (ID::anaRes));
    s.speed = juce::roundToInt (raw (ID::anaSpeed));
    s.tilt = raw (ID::anaTilt);
    s.peakHold = raw (ID::anaHold) > 0.5f;
    s.freeze = raw (ID::anaFreeze) > 0.5f;

    const int mode = juce::roundToInt (raw (ID::anaMode));
    if (mode == 1 || mode >= 3) preAna.update (fs, s);
    if (mode >= 2) postAna.update (fs, s);
    if (mode == 4) scAna.update (fs, s);

    const juce::String rt = juce::String ((int) displayRange()) + " dB";
    if (rangeBtn.getButtonText() != rt) rangeBtn.setButtonText (rt);

    for (int c = 0; c < 2; ++c)
    {
        const float db = juce::Decibels::gainToDecibels (proc.takeOutputPeak (c), -100.0f);
        meterLevel[c] = db > meterLevel[c] ? db : juce::jmax (db, meterLevel[c] - 0.9f);
        if (db >= meterHold[c]) { meterHold[c] = db; holdCounter[c] = 60; }
        else if (--holdCounter[c] <= 0) meterHold[c] = juce::jmax (meterLevel[c], meterHold[c] - 0.6f);
    }

    for (int b = 0; b < kNumBands; ++b)
    {
        const float target = (b == hover || (dragging && sel[(size_t) b])) ? 1.0f : 0.0f;
        hoverAnim[(size_t) b] += (target - hoverAnim[(size_t) b]) * 0.3f;
    }

    repaint();
}

// ================================================================ drawing
void EQDisplay::drawSpectrum (juce::Graphics& g, juce::Rectangle<float> p, const SpectrumAnalyzer& ana,
                              bool filled, bool peak, juce::Colour colour)
{
    if (! ana.hasData()) return;

    const float step = 2.0f;
    const int n = (int) (p.getWidth() / step) + 2;
    std::vector<float> lv ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const float x = p.getX() + (float) i * step;
        lv[(size_t) i] = ana.getLevel (freqForX (x - step * 0.5f), freqForX (x + step * 0.5f), peak);
    }

    juce::Path path;
    for (int i = 0; i < n; ++i)
    {
        float acc = 0.0f, wsum = 0.0f;
        for (int k = -2; k <= 2; ++k)
        {
            const int j = juce::jlimit (0, n - 1, i + k);
            const float w = k == 0 ? 3.0f : (std::abs (k) == 1 ? 2.0f : 1.0f);
            acc += lv[(size_t) j] * w;
            wsum += w;
        }
        const float x = p.getX() + (float) i * step;
        const float y = juce::jlimit (p.getY(), p.getBottom() + 2.0f, yForSpec (acc / wsum));
        if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
    }

    if (filled)
    {
        juce::Path fill (path);
        fill.lineTo (p.getRight() + step, p.getBottom() + 2.0f);
        fill.lineTo (p.getX(), p.getBottom() + 2.0f);
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.30f), 0, p.getY() + p.getHeight() * 0.25f,
                                                 colour.withAlpha (0.03f), 0, p.getBottom(), false));
        g.fillPath (fill);
        g.setColour (colour.withAlpha (0.45f));
        g.strokePath (path, juce::PathStrokeType (1.0f));
    }
    else
    {
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (1.0f));
    }
}

void EQDisplay::drawCurves (juce::Graphics& g, juce::Rectangle<float> p)
{
    const int count = curveCount;
    if (count < 2) return;

    std::vector<float> compT ((size_t) count, 0.0f), compS ((size_t) count, 0.0f);
    bool anyTS = false, anyBand = false;
    const float y0 = yForDB (0.0f);
    const int solo = proc.soloBand.load();

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (p.toNearestInt());

    auto makePath = [&] (const std::vector<float>& v)
    {
        juce::Path path;
        for (int i = 0; i < count; ++i)
        {
            const float y = juce::jlimit (p.getY() - 20.0f, p.getBottom() + 20.0f, yForDB (v[(size_t) i]));
            if (i == 0) path.startNewSubPath (xs[(size_t) i], y);
            else path.lineTo (xs[(size_t) i], y);
        }
        return path;
    };

    std::vector<int> order;
    for (int b = 0; b < kNumBands; ++b) if (! sel[(size_t) b]) order.push_back (b);
    for (int b = 0; b < kNumBands; ++b) if (sel[(size_t) b] && b != primary) order.push_back (b);
    if (primary >= 0) order.push_back (primary);

    for (int b : order)
    {
        auto bpm = proc.getBandParams (b);
        if (raw (ID::tsOn) < 0.5f) bpm.pl = Placement::All;
        if (! bpm.active) { cache[(size_t) b].valid = false; continue; }
        anyBand = true;

        const bool dynamic = bpm.dyn && typeHasGain (bpm.type) && ! bpm.bypass;
        const float dynOff = dynamic ? proc.getBandDynamicOffset (b) : 0.0f;
        updateCurveCache (b, bpm, dynOff);
        const auto& c = cache[(size_t) b];

        if (! bpm.bypass)
        {
            for (int i = 0; i < count; ++i)
            {
                if (bpm.pl != Placement::Sustain)   compT[(size_t) i] += c.db[(size_t) i];
                if (bpm.pl != Placement::Transient) compS[(size_t) i] += c.db[(size_t) i];
            }
            if (bpm.pl != Placement::All) anyTS = true;
        }

        const bool isSel = sel[(size_t) b], isPrim = b == primary;
        const float hv = hoverAnim[(size_t) b];
        const bool dimmed = solo >= 0 && solo != b;
        const juce::Colour col = bpm.bypass ? Colours::textDim : bandColour (b);
        const juce::Path curve = makePath (c.db);

        float alphaTop = bpm.bypass ? 0.04f : isPrim ? 0.30f : isSel ? 0.22f : 0.09f + 0.11f * hv;
        if (dimmed) alphaTop *= 0.3f;
        if (solo == b) alphaTop = 0.45f;
        const float yPeak = juce::jlimit (p.getY(), p.getBottom(), typeHasGain (bpm.type) ? yForDB (displayGain (bpm)) : y0 - 40.0f);

        juce::Path area (curve);
        area.lineTo (xs[(size_t) count - 1], y0);
        area.lineTo (xs[0], y0);
        area.closeSubPath();
        g.setGradientFill (juce::ColourGradient (col.withAlpha (alphaTop), 0, yPeak, col.withAlpha (alphaTop * 0.2f), 0, y0, false));
        g.fillPath (area);

        if (dynamic && std::abs (dynOff) > 0.05f)
        {
            g.setColour (col.withAlpha (0.35f));
            strokeStyled (g, makePath (c.dbStatic), 1.0f, bpm.pl);
        }

        float lineA = isPrim ? 1.0f : isSel ? 0.85f : 0.40f + 0.45f * hv;
        if (dimmed) lineA *= 0.4f;
        g.setColour (col.withAlpha (lineA));
        strokeStyled (g, curve, isPrim ? 1.8f : 1.2f, bpm.pl);
    }

    if (! anyBand)
    {
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.drawHorizontalLine (juce::roundToInt (y0), p.getX(), p.getRight());
        return;
    }

    auto drawComposite = [&] (const std::vector<float>& v, juce::Colour c, Placement style)
    {
        const auto path = makePath (v);
        g.setColour (c.withAlpha (0.08f));
        g.strokePath (path, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c.withAlpha (0.16f));
        g.strokePath (path, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c);
        strokeStyled (g, path, 2.0f, style);
    };

    if (anyTS)
    {
        drawComposite (compT, Colours::transient, Placement::Transient);
        drawComposite (compS, Colours::sustain, Placement::Sustain);
    }
    else
    {
        drawComposite (compT, juce::Colour (0xfff6ead8), Placement::All);
    }
}

void EQDisplay::drawNodes (juce::Graphics& g)
{
    const int solo = proc.soloBand.load();

    for (int b = 0; b < kNumBands; ++b)
    {
        auto bpm = proc.getBandParams (b);
        if (raw (ID::tsOn) < 0.5f) bpm.pl = Placement::All;
        if (! bpm.active) continue;

        const auto pos = getNodePosition (b);
        const bool isSel = sel[(size_t) b], isPrim = b == primary;
        const float hv = hoverAnim[(size_t) b];
        const float r = 6.5f + 1.5f * hv + (isPrim ? 0.8f : 0.0f);
        const juce::Colour col = bpm.bypass ? Colours::textDim : bandColour (b);

        if (bpm.dyn && typeHasGain (bpm.type) && ! bpm.bypass)
        {
            const float gs = gainScale();
            const float yr = yForDB ((bpm.gain + bpm.range) * gs);
            g.setColour (col.withAlpha (0.30f));
            g.drawLine (pos.x, pos.y, pos.x, yr, 4.0f);
            // Pro-Q style dynamic range handle: an arrow pointing the way the band moves
            const float dir = bpm.range >= 0.0f ? -1.0f : 1.0f;            // screen y: up = boost
            const bool hot = rangeDragBand == b || rangeHover == b;
            const float aw = hot ? 7.5f : 6.0f, ah = hot ? 8.0f : 6.5f;
            juce::Path arrow;
            arrow.addTriangle (pos.x - aw, yr - dir * ah * 0.5f, pos.x + aw, yr - dir * ah * 0.5f, pos.x, yr + dir * ah * 0.5f);
            g.setColour (Colours::background.withAlpha (0.8f));
            g.strokePath (arrow, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (hot ? col.brighter (0.3f) : col.withAlpha (0.9f));
            g.fillPath (arrow);
            const float yd = yForDB (displayGain (bpm) + proc.getBandDynamicOffset (b));
            g.setColour (col);
            g.fillEllipse (pos.x - 2.5f, yd - 2.5f, 5.0f, 5.0f);
        }

        auto makeShape = [&] (float rr)
        {
            juce::Path s;
            switch (bpm.pl)
            {
                case Placement::Transient:
                    s.startNewSubPath (pos.x, pos.y - rr * 1.25f);
                    s.lineTo (pos.x + rr * 1.25f, pos.y);
                    s.lineTo (pos.x, pos.y + rr * 1.25f);
                    s.lineTo (pos.x - rr * 1.25f, pos.y);
                    s.closeSubPath();
                    break;
                case Placement::Sustain:
                    s.addRoundedRectangle (pos.x - rr, pos.y - rr, rr * 2.0f, rr * 2.0f, rr * 0.35f);
                    break;
                default:
                    s.addEllipse (pos.x - rr, pos.y - rr, rr * 2.0f, rr * 2.0f);
                    break;
            }
            return s;
        };

        const float glowA = juce::jmax (isPrim ? 0.22f : isSel ? 0.14f : 0.0f, 0.16f * hv);
        if (glowA > 0.01f)
        {
            g.setColour (col.withAlpha (glowA));
            g.fillPath (makeShape (r + 6.0f));
            g.setColour (col.withAlpha (glowA * 0.5f));
            g.fillPath (makeShape (r + 11.0f));
        }

        const auto shape = makeShape (r);
        if (bpm.bypass)
        {
            g.setColour (Colours::background.withAlpha (0.85f));
            g.fillPath (shape);
            g.setColour (col);
            g.strokePath (shape, juce::PathStrokeType (1.4f));
        }
        else
        {
            const float a = (solo >= 0 && solo != b) ? 0.45f : 1.0f;
            g.setGradientFill (juce::ColourGradient (col.brighter (0.35f).withAlpha (a), pos.x, pos.y - r,
                                                    col.darker (0.15f).withAlpha (a), pos.x, pos.y + r, false));
            g.fillPath (shape);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.strokePath (shape, juce::PathStrokeType (1.0f));
        }

        if (isSel)
        {
            g.setColour (juce::Colours::white.withAlpha (isPrim ? 0.95f : 0.55f));
            g.strokePath (makeShape (r + 2.5f), juce::PathStrokeType (isPrim ? 1.5f : 1.0f));
        }

        if (solo == b)
        {
            g.setColour (col);
            g.setFont (uiFont (9.0f, true));
            g.drawText ("SOLO", juce::Rectangle<float> (pos.x - 20.0f, pos.y + r + 4.0f, 40.0f, 11.0f), juce::Justification::centred);
        }

        g.setColour (bpm.bypass ? Colours::textDim : juce::Colour (0xff0b0d12));
        g.setFont (uiFont (9.5f, true));
        g.drawText (juce::String (b + 1), juce::Rectangle<float> (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f),
                    juce::Justification::centred, false);
    }
}

void EQDisplay::drawReadout (juce::Graphics& g, int band)
{
    if (band < 0) return;
    const auto bpm = proc.getBandParams (band);
    if (! bpm.active) return;

    juce::String txt = freqToString (bpm.freq) + "  " + noteName (bpm.freq);
    if (typeHasGain (bpm.type))
    {
        const float gd = displayGain (bpm);
        txt << "    " << (gd > 0 ? "+" : "") << juce::String (gd, 1) << " dB";
    }
    txt << "    Q " << juce::String (bpm.q, 2);

    const auto pos = getNodePosition (band);
    const auto font = uiFont (11.5f, true);
    const float w = juce::GlyphArrangement::getStringWidth (font, txt) + 22.0f, h = 22.0f;
    auto r = juce::Rectangle<float> (pos.x - w * 0.5f, pos.y - 42.0f, w, h);
    const auto p = getPlotArea();
    if (r.getY() < p.getY() + 4.0f) r.setY (pos.y + 22.0f);
    r.setX (juce::jlimit (p.getX() + 4.0f, p.getRight() - w - 4.0f, r.getX()));

    g.setColour (Colours::popup.withAlpha (0.91f));
    g.fillRoundedRectangle (r, h * 0.5f);
    g.setColour (bandColour (band).withAlpha (0.7f));
    g.drawRoundedRectangle (r, h * 0.5f, 1.0f);
    g.setColour (Colours::text);
    g.setFont (font);
    g.drawText (txt, r, juce::Justification::centred);
}

void EQDisplay::drawCursorInfo (juce::Graphics& g, juce::Rectangle<float> p)
{
    if (! cursorInside || dragging || lassoActive || hover >= 0 || labelBand >= 0 || ! p.contains (cursor)) return;

    const double f = freqForX (cursor.x);
    const float db = dbForY (cursor.y);
    const juce::String txt = freqToString ((float) f) + "   " + noteName (f) + "   "
                           + (db > 0 ? "+" : "") + juce::String (db, 1) + " dB";

    const auto font = uiFont (10.5f);
    const float w = juce::GlyphArrangement::getStringWidth (font, txt) + 16.0f;
    auto r = juce::Rectangle<float> (cursor.x + 14.0f, cursor.y + 14.0f, w, 18.0f);
    if (r.getRight() > p.getRight() - 4.0f) r.setX (cursor.x - 14.0f - w);
    if (r.getBottom() > p.getBottom() - 22.0f) r.setY (cursor.y - 32.0f);

    g.setColour (Colours::popup.withAlpha (0.75f));
    g.fillRoundedRectangle (r, 9.0f);
    g.setColour (Colours::textDim);
    g.setFont (font);
    g.drawText (txt, r, juce::Justification::centred);
}

void EQDisplay::drawMeter (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().removeFromRight (meterWidth).reduced (4.0f, 10.0f);
    const float bw = (area.getWidth() - 2.0f) * 0.5f;
    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (area.getX() + (float) c * (bw + 2.0f), area.getY(), bw, area.getHeight());
        g.setColour (juce::Colours::white.withAlpha (0.04f));
        g.fillRoundedRectangle (bar, 1.5f);

        juce::ColourGradient grad (juce::Colour (0xffff5a5a), 0, meterY (6.0f, bar), juce::Colour (0xff3fd97c), 0, bar.getBottom(), false);
        grad.addColour (1.0 - (60.0 / 66.0), juce::Colour (0xffffd45a));
        grad.addColour (1.0 - (54.0 / 66.0), juce::Colour (0xff8fe36b));
        g.setGradientFill (grad);
        g.fillRect (bar.withTop (meterY (meterLevel[c], bar)));

        const float hy = meterY (meterHold[c], bar);
        g.setColour (meterHold[c] > 0.0f ? juce::Colour (0xffff5a5a) : Colours::text.withAlpha (0.8f));
        g.fillRect (bar.getX(), hy - 0.5f, bar.getWidth(), 1.5f);
    }
}

void EQDisplay::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    updateGeometry();
    if (background.isNull() || bgRange != displayRange() || bgScale != analyzerRange() || bgTheme != (int) currentTheme())
    {
        bgTheme = (int) currentTheme();
        rebuildBackground();
    }

    const auto p = getPlotArea();
    g.drawImage (background, getLocalBounds().toFloat());

    const int mode = juce::roundToInt (raw (ID::anaMode));
    const bool hold = raw (ID::anaHold) > 0.5f;
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (p.withTrimmedBottom (20.0f).toNearestInt());
        if (mode == 1 || mode >= 3)
            drawSpectrum (g, p, preAna, mode == 1, false, juce::Colour (0xff5d86b8).withAlpha (mode == 1 ? 1.0f : 0.55f));
        if (mode >= 2)
            drawSpectrum (g, p, postAna, true, false, juce::Colour (0xffcfcfcf));
        if (mode == 4 && proc.isSidechainConnected())
            drawSpectrum (g, p, scAna, false, false, juce::Colour (0xffff9a6a).withAlpha (0.75f));
        if (hold && mode != 0)
            drawSpectrum (g, p, mode == 1 ? preAna : postAna, false, true, juce::Colour (0xffffe08a).withAlpha (0.55f));
    }

    drawCurves (g, p);
    drawNodes (g);

    if (lassoActive && ! lassoRect.isEmpty())
    {
        g.setColour (Colours::accent.withAlpha (0.08f));
        g.fillRect (lassoRect);
        g.setColour (Colours::accent.withAlpha (0.6f));
        g.drawRect (lassoRect, 1.0f);
    }

    drawCursorInfo (g, p);
    drawNodeLabel (g, dragging ? primary : labelBand);
    drawMeter (g);

    if (raw (ID::anaFreeze) > 0.5f && mode != 0)
    {
        g.setColour (Colours::accent.withAlpha (0.8f));
        g.setFont (uiFont (9.5f, true));
        g.drawText ("ANALYZER FROZEN", p.reduced (12.0f, 8.0f), juce::Justification::topLeft);
    }

    bool any = false;
    for (int b = 0; b < kNumBands && ! any; ++b) any = bandValue (b, "active") > 0.5f;
    if (! any)
    {
        g.setColour (Colours::textDim.withAlpha (0.6f));
        g.setFont (uiFont (13.0f));
        g.drawText ("Double-click anywhere to create a band", p.withTrimmedTop (p.getHeight() * 0.5f + 24.0f).withHeight (20.0f),
                    juce::Justification::centred);
    }

    if (isAnalogTheme())
        drawBezel (g, getLocalBounds().toFloat());
}
