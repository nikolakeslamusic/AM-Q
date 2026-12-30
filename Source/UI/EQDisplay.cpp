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

bool isShelf (FilterType t) { return t == FilterType::LowShelf || t == FilterType::HighShelf; }
bool isCut (FilterType t)   { return t == FilterType::LowCut || t == FilterType::HighCut; }

/** What the overall curve gives when it is pulled at a frequency. */
FilterType curveShape (double f)
{
    return f < 15.0 ? FilterType::LowCut : f < 40.0 ? FilterType::LowShelf : f <= 10000.0 ? FilterType::Bell : f <= 20000.0 ? FilterType::HighShelf : FilterType::HighCut;
}

/** Bands copied from any AM-Q in this host. */
constexpr const char* bandFields[] = { "freq", "gain", "q", "type", "slope", "chan", "place", "dyn", "thr", "range", "sc", "bypass",
                                      "auto", "below", "att", "rel", "ratio", "knee", "look", "amt", "adur", "sdur", "classic" };
std::vector<std::array<float, std::size (bandFields)>> copiedBands;

/** Static, dynamic, transient, sustain. */
void drawModeIcon (juce::Graphics& g, juce::Rectangle<float> r, int mode, juce::Colour c)
{
    auto at = [&r] (float x, float y) { return juce::Point<float> (r.getX() + r.getWidth() * x, r.getBottom() - r.getHeight() * y); };
    juce::Path p;
    if (mode == 0) { p.startNewSubPath (at (0, 0)); p.cubicTo (at (0.4f, 0), at (0.32f, 1), at (0.5f, 1)); p.cubicTo (at (0.68f, 1), at (0.6f, 0), at (1, 0)); }
    if (mode == 1)
    {
        p.startNewSubPath (at (0.5f, -0.1f)); p.lineTo (at (0.5f, 1.1f));
        p.startNewSubPath (at (0.28f, 0.8f)); p.lineTo (at (0.5f, 1.1f)); p.lineTo (at (0.72f, 0.8f));
        p.startNewSubPath (at (0.28f, 0.2f)); p.lineTo (at (0.5f, -0.1f)); p.lineTo (at (0.72f, 0.2f));
    }
    if (mode == 2) { p.startNewSubPath (at (0, 0)); p.lineTo (at (0.22f, 0)); p.lineTo (at (0.34f, 1.1f)); p.quadraticTo (at (0.42f, 0), at (0.72f, 0)); p.lineTo (at (1, 0)); }
    if (mode == 3) { p.startNewSubPath (at (0, 0)); p.quadraticTo (at (0.08f, 0.9f), at (0.3f, 0.85f)); p.quadraticTo (at (0.7f, 0.75f), at (1, 0)); }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

/** The first four digits. */
juce::String exactFrequency (double f) { return juce::String (f, f < 100.0 ? 2 : f < 1000.0 ? 1 : 0) + " Hz"; }

float toDB (double mag) { return (float) (20.0 * std::log10 (juce::jmax (1.0e-6, mag))); }
float toDB (std::complex<double> h) { return 10.0f * std::log10 ((float) juce::jmax (1.0e-12, h.real() * h.real() + h.imag() * h.imag())); }
}

EQDisplay::EQDisplay (StructQAudioProcessor& p)
    : proc (p), preAna (p.preFifo), postAna (p.postFifo), scAna (p.scFifo)
{
    setLookAndFeel (&plotLnf);
    setWantsKeyboardFocus (true);
    setOpaque (true);

    rangeBtn.setTooltip ("Display range");
    rangeBtn.onClick = [this] { showRangeMenu(); };
    addAndMakeVisible (rangeBtn);
    rangeBtn.setBufferedToImage (true);

    proc.undoManager.getSelection = [this]
    {
        juce::uint32 bits = 0;
        for (int b = 0; b < kNumBands; ++b) if (sel[(size_t) b]) bits |= 1u << b;
        return bits;
    };
    proc.undoManager.setSelection = [this] (juce::uint32 bits)
    {
        const int before = primary;
        primary = -1;
        for (int b = 0; b < kNumBands; ++b)
        {
            sel[(size_t) b] = (bits >> b & 1u) != 0 && bandValue (b, "active") > 0.5f;
            if (sel[(size_t) b] && (primary < 0 || b == before)) primary = b;
        }
        notifySelection();
    };

    addChildComponent (entry);
    entry.setFont (uiFont (11.5f));
    entry.setJustification (juce::Justification::centred);
    entry.setBorder ({});
    entry.setIndents (0, 0);
    entry.setSelectAllWhenFocused (true);
    entry.onReturnKey = entry.onFocusLost = [this] { closeEntry (true); };
    entry.onEscapeKey = [this] { closeEntry (false); };
    entry.setTabKeyUsedAsCharacter (true);
    entry.onTextChange = [this]
    {
        if (! entry.getText().containsChar ('\t')) return;
        entry.setText (entry.getText().removeCharacters ("\t"), juce::dontSendNotification);
        const int b = entryBand, row = entryRow;
        closeEntry (true);
        openEntry (b, (row + 1) % 3);
    };
}

// ================================================================ typed values
void EQDisplay::openEntry (int band, int row)
{
    if (band < 0 || bandValue (band, "active") < 0.5f) return;
    if (row == 1 && ! typeHasGain (proc.getBandParams (band).type)) row = 2;
    static const char* names[] = { "freq", "gain", "q" };
    labelBand = entryBand = band;
    entryRow = row;
    const auto r = labelBounds (band);
    entry.setBounds (juce::Rectangle<float> (r.getX() + 22.0f, r.getY() + 2.0f + 15.5f * (float) row, r.getWidth() - 66.0f, 15.0f).toNearestInt());
    const float v = bandValue (band, names[row]);
    entry.setText (row == 0 ? exactFrequency (v) : juce::String (v, row == 1 ? 2 : 3), juce::dontSendNotification);
    entry.setVisible (true);
    entry.grabKeyboardFocus();
    entry.selectAll();
}

void EQDisplay::closeEntry (bool apply)
{
    if (entryBand < 0) return;
    const int b = std::exchange (entryBand, -1);
    const auto text = entry.getText().trim();
    entry.setVisible (false);
    if (apply && text.isNotEmpty())
    {
        proc.undoManager.beginNewTransaction();
        if (entryRow == 0) { const float f = stringToFreq (text); if (f > 0.0f) setBandValueWithGesture (b, "freq", juce::jlimit (10.0f, 30000.0f, f)); }
        else if (entryRow == 1) setBandValueWithGesture (b, "gain", juce::jlimit (-30.0f, 30.0f, text.getFloatValue()));
        else if (text.getFloatValue() > 0.0f) setBandValueWithGesture (b, "q", juce::jlimit (0.025f, 40.0f, text.getFloatValue()));
    }
    repaint();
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
    return getLocalBounds().toFloat();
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
    return p.getY() + p.getHeight() * (zeroAt - db / displayRange() * rangeHeight);
}

float EQDisplay::dbForY (float y) const
{
    const auto p = getPlotArea();
    return (zeroAt - (y - p.getY()) / p.getHeight()) / rangeHeight * displayRange();
}

float EQDisplay::yForSpec (float db) const
{
    const auto p = getPlotArea();
    return p.getY() + p.getHeight() * (specTop - db / analyzerRange() * specHeight);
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
    constexpr float w = 128.0f, h = 51.0f;
    bool above = ! typeHasGain (bpm.type) || displayGain (bpm) >= 0.0f;
    // clear of the handle of the dynamic range
    float gap = 20.5f;
    if (bpm.dyn && typeHasGain (bpm.type) && ! dragging)
        gap += juce::jmax (0.0f, (rangeHandlePos (band).y - pos.y) * (above ? -1.0f : 1.0f));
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

// ---- the strip of filter shapes under the label (opens from its shape icon)
static constexpr FilterType stripShapes[] = { FilterType::Bell, FilterType::LowShelf, FilterType::LowCut, FilterType::HighShelf,
                                              FilterType::HighCut, FilterType::Notch, FilterType::BandPass, FilterType::TiltShelf };
static constexpr int numShapes = (int) std::size (stripShapes), numModes = 4;
static constexpr const char* modeNames[numModes] = { "Static", "Dynamic", "Transient", "Sustain" };
static constexpr float stripCell = 26.0f, shapeRow = 20.0f, modeRow = 20.0f;

bool EQDisplay::stripOpen() const { return stripBand >= 0 && bandValue (stripBand, "active") > 0.5f; }

juce::Rectangle<float> EQDisplay::stripBounds() const
{
    const auto r = labelBounds (stripBand);
    const auto p = getPlotArea();
    constexpr float w = stripCell * 4.0f + 8.0f, h = shapeRow * 2.0f + modeRow * (float) numModes + 15.0f;
    const bool right = r.getRight() + 4.0f + w < p.getRight() - 4.0f;
    const float y = juce::jlimit (p.getY() + 4.0f, p.getBottom() - 164.0f - h, r.getY());      // clear of the band panel
    return { right ? r.getRight() + 4.0f : r.getX() - 4.0f - w, y, w, h };
}

juce::Rectangle<float> EQDisplay::stripCellBounds (int i) const
{
    const auto r = stripBounds().reduced (4.0f);
    if (i < numShapes) return { r.getX() + stripCell * (float) (i % 4), r.getY() + shapeRow * (float) (i / 4), stripCell, shapeRow };
    return { r.getX(), r.getY() + shapeRow * 2.0f + 7.0f + modeRow * (float) (i - numShapes), r.getWidth(), modeRow };
}

int EQDisplay::stripCellAt (juce::Point<float> pos) const
{
    if (! stripOpen()) return -1;
    for (int i = 0; i < numShapes + numModes; ++i) if (stripCellBounds (i).contains (pos)) return i;
    return -1;
}

int EQDisplay::modeOf (int b) const
{
    const auto bp = proc.getBandParams (b);
    return bp.pl == Placement::Transient ? 2 : bp.pl == Placement::Sustain ? 3 : bp.dyn && typeHasGain (bp.type) ? 1 : 0;
}

void EQDisplay::setMode (int b, int mode)
{
    if (mode == modeOf (b) || (mode == 1 && ! typeHasGain (proc.getBandParams (b).type))) return;
    setBandValueWithGesture (b, "dyn", mode == 1 ? 1.0f : 0.0f);
    setBandValueWithGesture (b, "place", mode < 2 ? 0.0f : (float) (mode - 1));
    setBandValueWithGesture (b, "classic", 0.0f);
}

void EQDisplay::chooseFromStrip (int cell)
{
    const auto chosen = sel;
    if (cell >= numShapes)
    {
        const int mode = cell - numShapes;
        for (int b = 0; b < kNumBands; ++b)
            if ((b == stripBand || (chosen[(size_t) stripBand] && chosen[(size_t) b])) && bandValue (b, "active") > 0.5f)
                setMode (b, mode);
        stripBand = -1;
        return;
    }
    const int type = (int) stripShapes[cell];
    for (int b = 0; b < kNumBands; ++b)      // a selected band takes the whole selection with it
        if ((b == stripBand || (chosen[(size_t) stripBand] && chosen[(size_t) b])) && bandValue (b, "active") > 0.5f
            && juce::roundToInt (bandValue (b, "type")) != type)
            setBandValueWithGesture (b, "type", (float) type);
    stripBand = -1;
}

void EQDisplay::drawStrip (juce::Graphics& g)
{
    const auto r = stripBounds();
    const auto now = proc.getBandParams (stripBand).type;
    const auto accent = graphColours (desk).line;
    g.setColour (Colours::popup);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    const int mode = modeOf (stripBand);
    for (int i = 0; i < numShapes + numModes; ++i)
    {
        const auto cell = stripCellBounds (i);
        const bool on = i < numShapes ? stripShapes[i] == now : i - numShapes == mode;
        if (on || i == stripHover)
        {
            g.setColour (on ? accent.withAlpha (0.28f) : juce::Colours::white.withAlpha (0.09f));
            g.fillRoundedRectangle (cell.reduced (1.0f), 3.0f);
        }
        const bool offered = i != numShapes + 1 || typeHasGain (now);       // Dynamic needs a gain
        const auto ink = (on || i == stripHover ? juce::Colours::white : Colours::textDim).withMultipliedAlpha (offered ? 1.0f : 0.4f);
        if (i < numShapes) { drawFilterShapeIcon (g, cell.withSizeKeepingCentre (13.0f, 8.0f), stripShapes[i], ink, 1.4f); continue; }
        drawModeIcon (g, cell.withWidth (24.0f).withSizeKeepingCentre (13.0f, 9.0f), i - numShapes, ink);
        g.setFont (uiFont (12.0f));
        g.setColour (ink);
        crispText (g, modeNames[i - numShapes], cell.withTrimmedLeft (26.0f), juce::Justification::centredLeft);
    }
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRect (r.getX() + 5.0f, r.getY() + 7.0f + shapeRow * 2.0f, r.getWidth() - 10.0f, 1.0f);
}

void EQDisplay::updateLabelBand (juce::Point<float> pos)
{
    if (stripOpen())      // stays until something is chosen or clicked
    {
        stripHover = stripCellAt (pos);
        areaHover = -1;
        labelBand = stripBand;
        labelHover = stripHover >= 0 ? LabelPart::None : labelPartAt (pos);
        return;
    }
    stripBand = -1;

    if (dragging) { labelBand = primary; labelHover = LabelPart::None; return; }

    if (entryBand >= 0) { labelBand = entryBand; labelHover = LabelPart::None; return; }

    const int h = hitTestNode (pos);
    areaHover = h >= 0 || nearCurve (pos, 6.75f) ? -1 : areaBandAt (pos);
    if (h >= 0)
        labelBand = h;
    else if (labelBand >= 0 && bandValue (labelBand, "active") > 0.5f)
    {
        // keep the label while the pointer travels from the node to the label (hover bridge)
        const auto node = getNodePosition (labelBand);
        const auto bridge = labelBounds (labelBand).getUnion (juce::Rectangle<float> (node.x - 14.0f, node.y - 14.0f, 28.0f, 28.0f))
                                                   .expanded (30.0f, 10.0f).withBottom (juce::jmax (node.y, labelBounds (labelBand).getBottom()) + 44.0f);
        if (! bridge.contains (pos)) labelBand = areaHover;
    }
    else
        labelBand = areaHover;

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
    crispText (g, exactFrequency (bpm.freq), juce::Rectangle<float> (r.getX() + 20.0f, r.getY() + 2.5f, r.getWidth() - 62.0f, 17.0f),
                juce::Justification::centred);

    // row 2: gain (or note for shapes without gain)
    juce::String row2;
    if (typeHasGain (bpm.type))
    {
        const float gd = displayGain (bpm);
        row2 << (gd > 0.0f ? "+" : "") << juce::String (gd, 2) << " dB";
    }
    else
        row2 = "Q: " + juce::String (bpm.q, 3);
    crispText (g, row2, juce::Rectangle<float> (r.getX() + 20.0f, r.getY() + 16.5f, r.getWidth() - 40.0f, 17.0f),
                juce::Justification::centred);

    // row 3: shape | Q | menu
    auto sh = juce::Rectangle<float> (r.getX() + 3.0f, r.getY() + 33.0f, 18.0f, 14.0f);
    hoverBg (LabelPart::Shape, sh);
    const bool shapeLit = labelHover == LabelPart::Shape || stripBand == band;
    drawFilterShapeIcon (g, sh.reduced (3.0f, 3.0f), bpm.type, shapeLit ? graphColours (desk).line : Colours::textDim, 1.2f);
    g.setColour (Colours::text);
    crispText (g, typeHasGain (bpm.type) ? "Q: " + juce::String (bpm.q, 3) : juce::String (slopeValue (bpm.slope)) + " dB/oct", juce::Rectangle<float> (r.getX() + 20.0f, r.getY() + 31.0f, r.getWidth() - 40.0f, 16.0f),
                juce::Justification::centred);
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
    const auto bpm = shownParams (band);
    const auto p = getPlotArea();
    const float x = xForFreq (bpm.freq);
    // a shelf is held in the middle of its slope
    const float y = typeHasGain (bpm.type) ? yForDB (displayGain (bpm) * (isShelf (bpm.type) ? 0.5f : 1.0f)) : yForDB (0.0f);
    return { juce::jlimit (p.getX(), p.getRight(), x), juce::jlimit (p.getY() + 2.0f, p.getBottom() - 2.0f, y) };
}

juce::Point<float> EQDisplay::rangeHandlePos (int b) const
{
    const auto bp = shownParams (b);
    const auto p = getPlotArea();
    const float y = juce::jlimit (p.getY(), p.getBottom(), yForDB ((bp.gain + bp.range) * gainScale() * (isShelf (bp.type) ? 0.5f : 1.0f)));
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
    float bestD = 11.0f;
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

float EQDisplay::curveY (float x) const
{
    const auto p = getPlotArea();
    if (total.size() < 2) return yForDB (0.0f);
    const float at = juce::jlimit (0.0f, (float) total.size() - 1.001f, (x - p.getX()) / juce::jmax (1.0f, p.getWidth()) * (float) (xs.size() - 1));
    const auto i = (size_t) at;
    return yForDB (total[i] + (total[i + 1] - total[i]) * (at - (float) i));
}

bool EQDisplay::nearCurve (juce::Point<float> pos, float distance) const
{
    return getPlotArea().contains (pos) && std::abs (pos.y - curveY (pos.x)) < distance;
}

int EQDisplay::areaBandAt (juce::Point<float> pos) const
{
    const auto p = getPlotArea();
    if (! p.contains (pos) || xs.size() < 2) return -1;
    const auto i = (size_t) juce::jmax (0, juce::roundToInt ((pos.x - p.getX()) / p.getWidth() * (float) (xs.size() - 1)));
    const float db = dbForY (pos.y);
    int best = -1;
    float bestD = 1.0e9f;
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto& c = cache[(size_t) b];
        if (! c.valid || ! c.params.active || c.params.bypass || i >= c.dbStatic.size()) continue;
        const float v = c.dbStatic[i], to = c.dbRange.empty() ? 0.0f : c.dbRange[i];
        if (db < juce::jmin (v, to, 0.0f) || db > juce::jmax (v, to, 0.0f)) continue;
        const float d = std::abs (getNodePosition (b).x - pos.x);
        if (d < bestD) { bestD = d; best = b; }
    }
    return best;
}

EQDisplay::NewBand EQDisplay::newBandAt (juce::Point<float> pos) const
{
    // zones: shelves below 40 Hz and above 10 kHz, cuts in the lower part, a notch at the very bottom
    const auto p = getPlotArea();
    const float f = (float) juce::jlimit (10.0, 30000.0, freqForX (pos.x)), db = dbForY (pos.y), scale = gainScale();
    const float zero = yForDB (0.0f), down = (pos.y - zero) / (p.getBottom() - 11.0f - zero);
    const float g = juce::jlimit (-30.0f, 30.0f, std::abs (scale) > 0.01f ? db / scale : 0.0f);
    auto limit = [] (float v) { return juce::jlimit (10.0f, 30000.0f, v); };

    if (down >= 11.0f / 12.0f && f >= 15.0f && f <= 20000.0f) return { FilterType::Notch, f, 0.0f, 5.0f };
    if (down > 11.0f / 18.0f || db < -30.0f)
    {
        // the curve goes through the mouse
        const float k = std::pow (std::pow (10.0f, -db * 0.1f) - 1.0f, 0.25f);
        const float gain = f < 15.0f || f > 20000.0f ? 0.0f : g;
        return f < 2548.0f ? NewBand { FilterType::LowCut, limit (f * k), gain, 1.0f } : NewBand { FilterType::HighCut, limit (f / k), gain, 1.0f };
    }
    const bool on = nearCurve (pos, 12.25f);
    if (f < 40.0f)    return { FilterType::LowShelf, limit (on ? f : f * 2.0f), g, 1.0f };
    if (f > 10000.0f) return { FilterType::HighShelf, limit (on ? f : f * 0.5f), g, 1.0f };
    return { FilterType::Bell, f, g, 1.0f };
}

int EQDisplay::createBand (const NewBand& n, bool dynamic)
{
    int free = -1;
    for (int b = 0; b < kNumBands; ++b)
        if (bandValue (b, "active") < 0.5f) { free = b; break; }
    if (free < 0) return -1;

    const bool dyn = dynamic && typeHasGain (n.type);
    setBandValueWithGesture (free, "type", (float) (int) n.type);
    setBandValueWithGesture (free, "freq", n.freq);
    setBandValueWithGesture (free, "gain", dyn ? 0.0f : n.gain);
    setBandValueWithGesture (free, "q", n.q);
    setBandValueWithGesture (free, "slope", 1.0f);
    setBandValueWithGesture (free, "chan", 0.0f);
    setBandValueWithGesture (free, "place", 0.0f);
    setBandValueWithGesture (free, "dyn", dyn ? 1.0f : 0.0f);
    setBandValueWithGesture (free, "sc", 0.0f);
    setBandValueWithGesture (free, "bypass", 0.0f);
    setBandValueWithGesture (free, "thr", -30.0f);
    setBandValueWithGesture (free, "range", dyn ? n.gain : -6.0f);
    for (auto* name : { "auto", "below", "att", "rel", "ratio", "knee", "look", "amt", "adur", "sdur", "classic" })
    {
        const auto* p = proc.apvts.getParameter (ID::band (free, name));
        const float v = p->convertFrom0to1 (p->getDefaultValue());
        if (bandValue (free, name) != v) setBandValueWithGesture (free, name, v);
    }
    setBandValueWithGesture (free, "active", 1.0f);

    cache[(size_t) free].valid = false;
    lastCreated = free;
    lastCreatedMs = juce::Time::getMillisecondCounter();
    return free;
}

void EQDisplay::fitDisplayRange (float gainDB)
{
    static const float ranges[] = { 3.0f, 6.0f, 12.0f, 30.0f };
    if (std::abs (gainDB) <= displayRange()) return;
    int i = 0;
    while (i < 3 && ranges[i] < std::abs (gainDB)) ++i;
    if (auto* p = proc.apvts.getParameter (ID::dispRange))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
        p->endChangeGesture();
    }
}

void EQDisplay::deleteBand (int band)
{
    if (band < 0) return;
    setBandValueWithGesture (band, "active", 0.0f);
    if (proc.soloBand.load() == band) proc.soloBand.store (-1);
    sel[(size_t) band] = false;
    if (primary == band)
    {
        primary = -1;
        for (int b = 0; b < kNumBands; ++b) if (sel[(size_t) b]) { primary = b; break; }
    }
    if (hover == band) hover = -1;
    if (areaHover == band) areaHover = -1;
    if (labelBand == band) labelBand = -1;
    notifySelection();
}

void EQDisplay::copyBands (bool onlySelected)
{
    copiedBands.clear();
    for (int b = 0; b < kNumBands; ++b)
    {
        if (bandValue (b, "active") < 0.5f || (onlySelected && ! sel[(size_t) b])) continue;
        auto& c = copiedBands.emplace_back();
        for (size_t i = 0; i < c.size(); ++i) c[i] = bandValue (b, bandFields[i]);
    }
}

void EQDisplay::pasteBands()
{
    clearSelection();
    size_t next = 0;
    for (int b = 0; b < kNumBands && next < copiedBands.size(); ++b)
    {
        if (bandValue (b, "active") > 0.5f) continue;
        const auto& c = copiedBands[next++];
        for (size_t i = 0; i < c.size(); ++i) setBandValueWithGesture (b, bandFields[i], c[i]);
        setBandValueWithGesture (b, "active", 1.0f);
        sel[(size_t) b] = true;
        if (primary < 0) primary = b;
    }
    notifySelection();
}

void EQDisplay::showEmptyMenu()
{
    juce::PopupMenu m;
    bool any = false;
    for (int b = 0; b < kNumBands && ! any; ++b) any = bandValue (b, "active") > 0.5f;
    m.addItem (1, "Copy", any);
    m.addItem (2, "Paste", ! copiedBands.empty());
    juce::Component::SafePointer<EQDisplay> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        safe->proc.undoManager.beginNewTransaction();
        if (r == 1) safe->copyBands (false); else safe->pasteBands();
    });
}

void EQDisplay::showBandMenu (int band)
{
    const auto bp = proc.getBandParams (band);
    const bool hasGain = typeHasGain (bp.type);
    juce::PopupMenu m, shapes, slopes, modes, channels;
    const auto names = filterTypeNames(), sn = slopeNames(), cn = channelNames();
    const int mode = modeOf (band);
    for (int i = 0; i < names.size(); ++i) shapes.addItem (20 + i, names[i], true, (int) bp.type == i);
    for (int i = 0; i < sn.size(); ++i)    slopes.addItem (60 + i, sn[i], true, bp.slope == i);
    for (int i = 0; i < numModes; ++i)     modes.addItem (10 + i, modeNames[i], i != 1 || hasGain, mode == i);
    for (int i = 0; i < cn.size(); ++i)    channels.addItem (40 + i, cn[i], true, (int) bp.ch == i);

    m.addItem (2, bp.bypass ? "Enable" : "Disable");
    m.addItem (5, "Invert Gain", hasGain);
    m.addItem (3, mode == 1 ? "Clear Dynamics" : "Make Dynamic", hasGain);
    m.addSeparator();
    m.addSubMenu ("Shape", shapes);
    m.addSubMenu ("Slope", slopes);
    m.addSubMenu ("Stereo Placement", channels);
    m.addSubMenu ("Mode", modes);
    m.addSeparator();
    m.addItem (6, "Cut");
    m.addItem (7, "Copy");
    m.addItem (8, "Paste", ! copiedBands.empty());
    m.addSeparator();
    m.addItem (9, "Split", bp.ch == ChannelRoute::Stereo);
    m.addItem (1, "Delete");

    juce::Component::SafePointer<EQDisplay> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
        [safe, bp, mode] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto* d = safe.getComponent();
            d->proc.undoManager.beginNewTransaction();
            if (r == 6 || r == 7) d->copyBands (true);
            if (r == 7) return;
            if (r == 8) { d->pasteBands(); return; }
            const auto chosen = d->sel;            // a command works on all selected bands
            for (int b = 0; b < kNumBands; ++b)
            {
                if (! chosen[(size_t) b]) continue;
                const auto each = d->proc.getBandParams (b);
                if (! each.active) continue;
                const bool gain = typeHasGain (each.type);
                if (r == 1 || r == 6) d->deleteBand (b);
                else if (r == 2) d->setBandValueWithGesture (b, "bypass", bp.bypass ? 0.0f : 1.0f);
                else if (r == 3 && gain) d->setMode (b, mode == 1 ? 0 : 1);
                else if (r == 5 && gain) d->setBandValueWithGesture (b, "gain", -each.gain);
                else if (r == 9 && each.ch == ChannelRoute::Stereo)
                {
                    int free = -1;
                    for (int k = 0; k < kNumBands && free < 0; ++k) if (d->bandValue (k, "active") < 0.5f) free = k;
                    if (free < 0) return;
                    for (auto* name : bandFields) d->setBandValueWithGesture (free, name, d->bandValue (b, name));
                    d->setBandValueWithGesture (b, "chan", (float) (int) ChannelRoute::Left);
                    d->setBandValueWithGesture (free, "chan", (float) (int) ChannelRoute::Right);
                    d->setBandValueWithGesture (free, "active", 1.0f);
                }
                else if (r >= 10 && r < 10 + numModes) d->setMode (b, r - 10);
                else if (r >= 20 && r < 20 + kNumTypes) d->setBandValueWithGesture (b, "type", (float) (r - 20));
                else if (r >= 40 && r <= 44) d->setBandValueWithGesture (b, "chan", (float) (r - 40));
                else if (r >= 60 && r < 60 + kNumSlopes) d->setBandValueWithGesture (b, "slope", (float) (r - 60));
            }
        });
}

// ================================================================ mouse
void EQDisplay::mouseMove (const juce::MouseEvent& e)
{
    cursor = e.position;
    cursorInside = true;
    const int h = stripCellAt (e.position) >= 0 ? -1 : hitTestNode (e.position);
    if (h != hover) hover = h;
    updateLabelBand (e.position);
    const int rh = h >= 0 || stripHoverShown() ? -1 : hitTestRange (e.position);
    if (rh != rangeHover) { rangeHover = rh; repaint(); }
    if (previewShown() && nearCurve (e.position, 6.75f)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); return; }
    if (rh >= 0) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); return; }
    const bool onLabelButton = stripHoverShown() || (labelHover != LabelPart::None && labelHover != LabelPart::Body);
    setMouseCursor (h >= 0 || onLabelButton ? juce::MouseCursor::PointingHandCursor
                                            : (labelHover == LabelPart::Body ? juce::MouseCursor::NormalCursor
                                                                             : juce::MouseCursor::NormalCursor));
}

void EQDisplay::mouseExit (const juce::MouseEvent&)
{
    cursorInside = false;
    hover = areaHover = stripHover = -1;
    if (! dragging && labelPressed == LabelPart::None && ! stripOpen()) { labelBand = -1; labelHover = LabelPart::None; }
}

void EQDisplay::mouseDown (const juce::MouseEvent& e)
{
    closeEntry (true);
    grabKeyboardFocus();
    proc.undoManager.beginNewTransaction();
    lastMouse = pressPos = e.position;
    press = Press::None;
    pressBand = -1;
    pullFreq = false;
    addedOnDown = false;
    hadSelection = countSelected() > 0;

    stripPress = false;
    if (stripOpen())
    {
        if (! e.mods.isPopupMenu() && stripCellAt (e.position) >= 0) { stripPress = true; repaint(); return; }     // chosen on release
        // any other click only closes the strip
        stripBand = -1;
        updateLabelBand (e.position);
        repaint();
        if (! e.mods.isPopupMenu()) { stripPress = true; return; }
    }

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
                case LabelPart::Shape:
                    labelPressed = LabelPart::None;
                    stripBand = b;
                    stripPress = true;
                    updateLabelBand (e.position);
                    break;
                case LabelPart::Menu:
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
                    startValueDrag (b, e);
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
            rangeStart = bandValue (rb, "range");
            dragGain = 0.0f;
            dragPerDB = yForDB (0.0f) - yForDB (1.0f);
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
        else showEmptyMenu();
        return;
    }

    if (h < 0)
    {
        // second click of a double click that made a band: take that band
        if (e.getNumberOfClicks() > 1 && lastCreated >= 0 && juce::Time::getMillisecondCounter() - lastCreatedMs < 600)
        {
            setSelectedBand (lastCreated);
            return;
        }
        press = nearCurve (e.position, 6.75f) ? Press::Curve : Press::Empty;
        return;
    }

    press = Press::Node;
    pressBand = h;
    const bool plain = ! e.mods.isAltDown();
    if (sel[(size_t) h]) { primary = h; notifySelection(); return; }
    if (plain && e.mods.isShiftDown() && primary >= 0)
    {
        // every band between the last one and this
        const float a = bandValue (primary, "freq"), z = bandValue (h, "freq");
        for (int b = 0; b < kNumBands; ++b)
            if (bandValue (b, "active") > 0.5f && bandValue (b, "freq") >= juce::jmin (a, z) && bandValue (b, "freq") <= juce::jmax (a, z)) sel[(size_t) b] = true;
    }
    else if (! (plain && e.mods.isCommandDown())) clearSelection();
    sel[(size_t) h] = true;
    addedOnDown = true;
    primary = h;
    notifySelection();
}

// the numbers in the label: drag up / down changes them, cmd-click sets the default (all selected bands)
void EQDisplay::startValueDrag (int b, const juce::MouseEvent& e)
{
    const auto r = labelBounds (b);
    const float lx = e.position.x - r.getX();
    const float ly = e.position.y - r.getY();
    int row = ly < 18.0f ? 0 : ly < 32.0f ? 1 : 2;
    if (lx < 22.0f || lx > r.getWidth() - (row == 0 ? 44.0f : 22.0f)) return;
    if (! typeHasGain (proc.getBandParams (b).type))
    {
        if (row == 2) return;       // the slope
        if (row == 1) row = 2;      // Q is in the second line
    }
    static const char* names[] = { "freq", "gain", "q" };
    static constexpr float defaults[] = { 1000.0f, 0.0f, 1.0f };
    valueName = names[row];
    valueReset = e.mods.isCommandDown() && ! e.mods.isShiftDown();
    valueMoving = false;
    lastValueTime = e.eventTime;
    lastMouse = e.position;
    dragGain = 0.0f;
    dragPerDB = yForDB (0.0f) - yForDB (1.0f);
    for (int k = 0; k < kNumBands; ++k)
    {
        valueBands[(size_t) k] = sel[(size_t) k];
        if (! sel[(size_t) k]) continue;
        const auto bp = proc.getBandParams (k);
        startFreq[(size_t) k] = bp.freq;
        startGain[(size_t) k] = bp.gain * gainScale();
        startQ[(size_t) k] = bp.q;
        startHasGain[(size_t) k] = typeHasGain (bp.type);
        beginGesture (k, valueName);
        if (valueReset) setBandValue (k, valueName, defaults[row]);
    }
    proc.undoManager.markStep();        // each press on a number is a step
}

void EQDisplay::dragValue (const juce::MouseEvent& e)
{
    if (valueReset) return;
    const float dy = lastMouse.y - e.position.y, ms = (float) juce::jlimit (20.0, 1000.0, (double) (e.eventTime - lastValueTime).inMilliseconds());
    lastValueTime = e.eventTime;
    if (! valueMoving && e.position.getDistanceFrom (pressPos) < 4.5f) { lastMouse = e.position; return; }
    valueMoving = true;
    // slow movements are finer
    dragGain += dy * juce::jmin (1.0f, 0.1f + 9.0f * std::abs (dy) / ms) * (e.mods.isShiftDown() ? 0.1f : 1.0f);
    lastMouse = e.position;

    const juce::String name (valueName);
    const float scale = gainScale(), from = startGain[(size_t) primary], to = juce::jlimit (-30.0f, 30.0f, from + dragGain / dragPerDB);
    float loudest = 0.0f;
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto i = (size_t) b;
        if (! valueBands[i]) continue;
        // 200 pixels = the whole range
        if (name == "freq")      setBandValue (b, "freq", juce::jlimit (10.0f, 30000.0f, startFreq[i] * std::pow (3000.0f, dragGain / 200.0f)));
        else if (name == "q")    setBandValue (b, "q", juce::jlimit (0.025f, 40.0f, startQ[i] * std::pow (1600.0f, dragGain / 200.0f)));
        else if (startHasGain[i] && std::abs (scale) > 0.01f)
        {
            const float g = juce::jlimit (-30.0f, 30.0f, (b == primary ? to : std::abs (from) < 0.005f ? startGain[i] + to : startGain[i] * to / from) / scale);
            setBandValue (b, "gain", g);
            loudest = juce::jmax (loudest, std::abs (g * scale));
        }
    }
    fitDisplayRange (loudest);
}

void EQDisplay::startNodeDrag (int h)
{
    dragging = true;
    dragAnchor = getNodePosition (h);
    dragX = dragGain = dragQ = 0.0f;
    dragTravel = {};
    dragPerDB = yForDB (0.0f) - yForDB (1.0f);
    const float scale = gainScale();
    for (int b = 0; b < kNumBands; ++b)
    {
        if (! sel[(size_t) b]) continue;
        const auto bp = proc.getBandParams (b);
        startFreq[(size_t) b] = bp.freq;
        startGain[(size_t) b] = bp.gain * scale;
        startQ[(size_t) b] = bp.q;
        startHasGain[(size_t) b] = typeHasGain (bp.type);
        for (auto* name : { "freq", "gain", "q" }) beginGesture (b, name);
    }
}

void EQDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (stripPress) { cursor = e.position; updateLabelBand (e.position); repaint(); return; }

    if (rangeDragBand >= 0)
    {
        const float gs = gainScale();
        const float fine = e.mods.isShiftDown() ? 0.1f : 1.0f;
        dragGain += (lastMouse.y - e.position.y) * fine;
        if (pullFreq)
        {
            dragAnchor.x += (e.position.x - lastMouse.x) * fine;
            setBandValue (rangeDragBand, "freq", (float) juce::jlimit (10.0, 30000.0, freqForX (dragAnchor.x)));
        }
        lastMouse = e.position;
        if (std::abs (gs) > 0.01f)
        {
            const float v = juce::jlimit (-30.0f, 30.0f, rangeStart + dragGain / dragPerDB / gs);
            setBandValue (rangeDragBand, "range", v);
            fitDisplayRange ((bandValue (rangeDragBand, "gain") + v) * gs);
        }
        return;
    }

    if (labelPressed == LabelPart::Body)
    {
        if (valueName != nullptr) dragValue (e);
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

    if (press != Press::None)
    {
        if (e.position.getDistanceFrom (pressPos) < 2.0f) return;
        const auto what = std::exchange (press, Press::None);
        if (what == Press::Empty)
        {
            lassoActive = true;
            lassoStart = pressPos;
            lassoRect = {};
            if (! e.mods.isShiftDown()) clearSelection();
            notifySelection();
        }
        else if (what == Press::Curve)
        {
            // pull a new band out of the curve; near another band it starts narrower
            const double f = freqForX (pressPos.x);
            NewBand n { curveShape (f), (float) f, 0.0f, 1.0f };
            double nearest = 100.0;
            for (int b = 0; b < kNumBands; ++b)
                if (bandValue (b, "active") > 0.5f) nearest = juce::jmin (nearest, std::abs (std::log2 (f / (double) bandValue (b, "freq"))));
            if (n.type == FilterType::Bell) n.q = (float) juce::jlimit (1.0, 5.0, 1.5 / juce::jmax (0.01, nearest));
            const int b = createBand (n, e.mods.isAltDown());
            if (b < 0) return;
            setSelectedBand (b);
            lastMouse = pressPos;
            pullFreq = e.mods.isAltDown();
            if (pullFreq && typeHasGain (n.type))
            {
                dragAnchor = pressPos;
                beginGesture (b, "freq");
                rangeDragBand = b;
                rangeStart = dragGain = 0.0f;
                dragPerDB = yForDB (0.0f) - yForDB (1.0f);
                beginGesture (b, "range");
                mouseDrag (e);
                return;
            }
            startNodeDrag (b);
        }
        else
        {
            startNodeDrag (pressBand);
            lastMouse = pressPos;
        }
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

    auto move = (e.position - lastMouse) * (e.mods.isShiftDown() ? 0.1f : 1.0f);
    lastMouse = e.position;
    if (e.mods.isAltDown() && ! pullFreq)        // one direction only: the one with more travel
    {
        dragTravel += move;
        const bool sideways = std::abs (dragTravel.x) >= std::abs (dragTravel.y);
        if (sideways) { dragX = dragTravel.x; dragGain = dragQ = 0.0f; }
        else          { dragX = 0.0f; (e.mods.isCommandDown() ? dragQ : dragGain) = dragTravel.y; }
    }
    else
    {
        dragX += move.x;
        (e.mods.isCommandDown() ? dragQ : dragGain) += move.y;
        dragTravel = { dragX, dragGain };
    }

    const double ratio = freqForX (dragAnchor.x + dragX) / juce::jmax (1.0, freqForX (dragAnchor.x));
    const float scale = gainScale(), from = startGain[(size_t) primary];
    const float to = juce::jlimit (-30.0f, 30.0f, from - dragGain / dragPerDB);
    const bool gainDrag = startHasGain[(size_t) primary];
    float loudest = 0.0f;

    for (int b = 0; b < kNumBands; ++b)
    {
        if (! sel[(size_t) b]) continue;
        setBandValue (b, "freq", (float) juce::jlimit (10.0, 30000.0, (double) startFreq[(size_t) b] * ratio));
        // 200 pixels = the whole range; away from the zero line is wider, for shelves down
        const bool upWider = from >= 0.0f && ! isShelf (proc.getBandParams (primary).type);
        float octaves = gainDrag ? dragQ * (upWider ? 0.05322f : -0.05322f) : 0.0f;
        if (gainDrag)
        {
            if (startHasGain[(size_t) b] && std::abs (scale) > 0.01f)
            {
                // the other bands keep their share of the gain
                const float own = startGain[(size_t) b];
                const float g = juce::jlimit (-30.0f, 30.0f, (b == primary ? to : std::abs (from) < 0.005f ? own + to : own * to / from) / scale);
                setBandValue (b, "gain", g);
                loudest = juce::jmax (loudest, std::abs (g * scale));
            }
        }
        else if (! startHasGain[(size_t) b])
        {
            const auto type = proc.getBandParams (b).type;
            octaves += isCut (type) ? -dragGain / 100.0f : (dragGain + dragQ) / (type == FilterType::Notch ? -40.0f : 40.0f);
        }
        setBandValue (b, "q", juce::jlimit (0.025f, 40.0f, startQ[(size_t) b] * std::exp2 (octaves)));
    }
    fitDisplayRange (loudest);
}

void EQDisplay::mouseUp (const juce::MouseEvent& e)
{
    mouseUpMs = juce::Time::getMillisecondCounter();
    if (std::exchange (stripPress, false))
    {
        stripMs = mouseUpMs;
        if (const int cell = stripCellAt (e.position); cell >= 0) chooseFromStrip (cell);
        updateLabelBand (e.position);
        repaint();
        return;
    }
    const auto what = std::exchange (press, Press::None);     // still set: the mouse did not move
    if (what == Press::Node)
    {
        const int b = pressBand;
        if (e.mods.isAltDown())
        {
            const auto bp = proc.getBandParams (b);
            if (e.mods.isCommandDown())
            {
                static const FilterType order[] = { FilterType::Bell, FilterType::LowShelf, FilterType::LowCut, FilterType::HighShelf,
                                                    FilterType::HighCut, FilterType::Notch, FilterType::BandPass, FilterType::TiltShelf };
                int i = 0;
                while (i < kNumTypes - 1 && order[i] != bp.type) ++i;
                setBandValueWithGesture (b, "type", (float) (int) order[(i + 1) % kNumTypes]);
            }
            else if (e.mods.isShiftDown())
            {
                const int lowest = bp.type == FilterType::Bell || bp.type == FilterType::Notch ? 1 : 0;
                setBandValueWithGesture (b, "slope", (float) (bp.slope + 1 < kNumSlopes ? bp.slope + 1 : lowest));
            }
            else setBandValueWithGesture (b, "bypass", bp.bypass ? 0.0f : 1.0f);
        }
        else if (e.mods.isCommandDown() && ! addedOnDown)
        {
            sel[(size_t) b] = false;
            if (primary == b)
            {
                primary = -1;
                for (int k = 0; k < kNumBands; ++k) if (sel[(size_t) k]) { primary = k; break; }
            }
            notifySelection();
        }
        return;
    }
    if (what == Press::Empty || what == Press::Curve)
    {
        const int area = what == Press::Empty ? areaBandAt (e.position) : -1;
        const bool inArea = area >= 0 || (what == Press::Empty && labelBand >= 0);
        if (area >= 0 && ! e.mods.isAnyModifierKeyDown())
        {
            // close under its curve a click takes the band
            const auto& db = cache[(size_t) area].dbStatic;
            const auto i = (size_t) juce::jlimit (0, (int) db.size() - 1, juce::roundToInt (e.position.x / getPlotArea().getWidth() * (float) (xs.size() - 1)));
            if (std::abs (yForDB (db[i]) - e.position.y) < 27.0f) { setSelectedBand (area); return; }
        }
        if (e.mods.isCommandDown() || (! hadSelection && ! inArea)) createBand (newBandAt (e.position), e.mods.isAltDown());
        else if (hadSelection) { clearSelection(); notifySelection(); }
        updateLabelBand (e.position);
        repaint();
        return;
    }
    if (rangeDragBand >= 0)
    {
        if (pullFreq) endGesture (rangeDragBand, "freq");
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
        if (valueName != nullptr)
        {
            for (int b = 0; b < kNumBands; ++b) if (valueBands[(size_t) b]) endGesture (b, valueName);
            valueName = nullptr;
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
            for (auto* name : { "freq", "gain", "q" }) endGesture (b, name);
        }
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
    if (juce::Time::getMillisecondCounter() - stripMs < 600) return;      // the first of the two clicks was on the strip
    const auto part = labelPartAt (e.position);
    if (part == LabelPart::Body && ! e.mods.isCommandDown())
        openEntry (labelBand, juce::jlimit (0, 2, (int) ((e.position.y - labelBounds (labelBand).getY()) / 16.5f)));
    if (part != LabelPart::None || e.mods.isPopupMenu()) return;

    const bool justMade = lastCreated >= 0 && juce::Time::getMillisecondCounter() - lastCreatedMs < 600;
    if (justMade) { if (bandValue (lastCreated, "active") > 0.5f) setSelectedBand (lastCreated); return; }
    if (pressBand >= 0) { if (! e.mods.isAnyModifierKeyDown()) openEntry (pressBand, 0); return; }
    if (hitTestRange (e.position) >= 0) return;
    const int b = createBand (newBandAt (e.position), e.mods.isAltDown());
    if (b >= 0) setSelectedBand (b);
}

void EQDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (juce::Time::getMillisecondCounter() - mouseUpMs < 250) return;       // a wheel still rolling after a click
    proc.undoManager.wheelTouched();
    int h = dragging ? primary : hitTestNode (e.position);
    if (h < 0) h = labelPartAt (e.position) != LabelPart::None ? labelBand : nearCurve (e.position, 6.75f) ? -1 : areaBandAt (e.position);
    if (h < 0 || dragging) return;
    std::array<bool, kNumBands> targets {};
    if (sel[(size_t) h]) targets = sel;
    else targets[(size_t) h] = true;

    if (targets != wheelTargets) proc.undoManager.beginNewTransaction();      // another band, another step
    wheelTargets = targets;

    const float delta = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : w.deltaX;    // Shift turns the wheel sideways
    const float fine = e.mods.isShiftDown() ? 0.1f : 1.0f, dB = delta * 6.144f * fine;
    const bool gainKey = e.mods.isCommandDown(), rangeKey = e.mods.isAltDown();

    // cuts: one slope per push of the wheel, more when it keeps turning
    int slopeStep = 0;
    if (! gainKey && ! rangeKey && isCut (proc.getBandParams (h).type))
    {
        const auto now = juce::Time::getMillisecondCounter();
        const bool fresh = now - slopeWheelMs > 400;
        slopeWheelMs = now;
        slopeWheel = fresh ? 0.0f : slopeWheel + delta;
        if ((fresh && std::abs (delta) > 0.0f) || (std::abs (slopeWheel) > 0.29f && now - slopeStepMs > 250))
        {
            slopeStep = delta > 0.0f ? 1 : -1;
            slopeWheel = 0.0f;
            slopeStepMs = now;
        }
    }

    for (int b = 0; b < kNumBands; ++b)
    {
        const auto bp = proc.getBandParams (b);
        if (! targets[(size_t) b] || ! bp.active) continue;
        if (gainKey || rangeKey)
        {
            if (! typeHasGain (bp.type)) continue;
            if (gainKey) setBandValueWithGesture (b, "gain", juce::jlimit (-30.0f, 30.0f, bp.gain + dB));
            if (rangeKey && (bp.dyn || bp.pl == Placement::All))
            {
                const float r = juce::jlimit (-30.0f, 30.0f, (bp.dyn ? bp.range : 0.0f) + (gainKey ? -dB : dB));
                setBandValueWithGesture (b, "range", r);
                setBandValueWithGesture (b, "dyn", std::abs (r) > 0.004f ? 1.0f : 0.0f);
            }
        }
        else if (isCut (bp.type))
        {
            if (slopeStep != 0) setBandValueWithGesture (b, "slope", (float) juce::jlimit (0, kNumSlopes - 1, bp.slope + slopeStep));
        }
        else
            setBandValueWithGesture (b, "q", juce::jlimit (0.025f, 40.0f, bp.q * std::exp2 (-10.9f * delta * fine)));
    }
}

bool EQDisplay::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey && stripOpen()) { stripBand = -1; repaint(); return true; }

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
        proc.undoManager.beginNewTransaction();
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
    overlayChanged = true;
    const auto p = getPlotArea();
    rangeBtn.setBounds (juce::roundToInt (p.getRight()) - 62, 6, 56, 20);
}

void EQDisplay::updateGeometry()
{
    const auto p = getPlotArea();
    if (p.getWidth() == geomWidth) return;

    geomWidth = p.getWidth();
    const int np = juce::jmax (2, (int) (p.getWidth() / 2.0f) + 1);
    xs.resize ((size_t) np);
    ws.resize ((size_t) np);
    for (int i = 0; i < np; ++i)
    {
        xs[(size_t) i] = p.getX() + p.getWidth() * (float) i / (float) (np - 1);
        ws[(size_t) i] = 2.0 * kPi * freqForX (xs[(size_t) i]) / curveFs;
    }
    curveCount = np;
    for (auto& c : cache) c.valid = false;
}

void EQDisplay::updateCurveCache (int b, const BandParams& bp, float dyn)
{
    auto& c = cache[(size_t) b];
    const float scale = gainScale();
    const bool same = c.valid && c.params == bp && c.scale == scale;
    if (same && std::abs (c.dyn - dyn) < 0.01f)
        return;

    const auto n = (size_t) curveCount;
    const auto respond = [&] (double gainDB, std::vector<std::complex<double>>& h)
    {
        auto spec = toSpec (bp);
        spec.gainDB = gainDB;
        const SectionSet set = FilterDesign::design (spec, curveFs);
        h.resize (n);
        for (size_t i = 0; i < n; ++i) h[i] = set.response (ws[i]);
    };
    const auto inDB = [&] (const std::vector<std::complex<double>>& h, std::vector<float>& db)
    {
        db.resize (n);
        for (size_t i = 0; i < n; ++i) db[i] = toDB (h[i]);
    };

    const double gain = bp.gain * scale, range = bp.range * scale;
    if (! same)
    {
        respond (gain, c.still);
        inDB (c.still, c.dbStatic);
        c.dbRange.clear();
        if (bp.dyn && typeHasGain (bp.type) && ! bp.bypass)       // where the band can go to
        {
            respond (gain + range, c.far);
            inDB (c.far, c.dbRange);
        }
    }

    if (std::abs (dyn) <= 0.001f || c.dbRange.empty())
        c.db = c.dbStatic;
    else if (bp.classic)
    {
        std::vector<std::complex<double>> h;
        respond (gain + dyn, h);
        inDB (h, c.db);
    }
    else
    {
        const double share = dynamicShare (dyn, range);
        c.db.resize (n);
        for (size_t i = 0; i < n; ++i) c.db[i] = toDB (c.still[i] + share * (c.far[i] - c.still[i]));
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
    const float scaleF = bgPixels;

    areaFade = lineFade = {};
    background = juce::Image (juce::Image::ARGB, juce::roundToInt ((float) bounds.getWidth() * scaleF),
                              juce::roundToInt ((float) bounds.getHeight() * scaleF), true);
    juce::Graphics g (background);
    g.addTransform (juce::AffineTransform::scale (scaleF));

    const auto p = getPlotArea();
    const juce::Colour ink (0xffc9ced2), inkDim (0xff7d868d);
    const auto colours = graphColours (desk);
    g.setGradientFill (juce::ColourGradient (colours.top, 0, p.getY(),
                                             colours.bottom, 0, p.getBottom(), false));
    g.fillRect (p);
    for (double decade = 10.0; decade <= 10000.0; decade *= 10.0)
        for (int m = 1; m <= 9; ++m)
        {
            const double f = decade * m;
            if (f < fMin || f > fMax) continue;
            g.setColour (juce::Colours::white.withAlpha (m == 1 ? 0.13f : 0.045f));
            g.drawVerticalLine (juce::roundToInt (xForFreq (f)), p.getY(), p.getBottom());
        }

    const float range = displayRange();
    const float step = range <= 3.0f ? 1.0f : range <= 6.0f ? 2.0f : range <= 12.0f ? 3.0f : 6.0f;
    for (float db = -range; db <= range + 0.01f; db += step)
    {
        const bool zero = std::abs (db) < 0.01f;
        g.setColour (juce::Colours::white.withAlpha (zero ? 0.2f : 0.05f));
        g.drawHorizontalLine (juce::roundToInt (yForDB (db)), p.getX(), p.getRight());
    }

    g.setFont (uiFont (10.0f));
    g.setColour (inkDim.withAlpha (0.85f));
    const double labels[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
    for (double f : labels)
    {
        const float x = xForFreq (f);
        const juce::String s = f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f);
        crispText (g, s, juce::Rectangle<float> (x - 20.0f, p.getBottom() - 17.0f, 40.0f, 14.0f), juce::Justification::centred);
    }
    // EQ scale (warm) + analyzer scale (grey), right edge
    for (float d = -range; d <= range + 0.01f; d += step)
    {
        const float y = yForDB (d);
        if (y < p.getY() + 30.0f || y > p.getBottom() - 22.0f) continue;
        g.setColour (std::abs (d) < 0.01f ? ink.withAlpha (0.85f) : juce::Colour (0xffb9a24e));
        const float dv = std::abs (d - std::round (d)) > 0.01f ? d : std::round (d);
        crispText (g, (dv > 0 ? "+" : "") + juce::String (dv, std::abs (dv - std::round (dv)) > 0.01f ? 1 : 0),
                    juce::Rectangle<float> (p.getRight() - 66.0f, y - 7.0f, 30.0f, 14.0f), juce::Justification::centredRight);
    }
    {
        const float ar = analyzerRange();
        const float astep = ar <= 60.0f ? 10.0f : ar <= 90.0f ? 10.0f : 20.0f;
        g.setFont (uiFont (9.5f));
        for (float d = 0.0f; d >= -ar - 0.01f; d -= astep)
        {
            const float y = yForSpec (d);
            if (y < p.getY() + 30.0f || y > p.getBottom() - 22.0f) continue;
            g.setColour (inkDim.withAlpha (0.65f));
            crispText (g, juce::String ((int) d), juce::Rectangle<float> (p.getRight() - 32.0f, y - 7.0f, 28.0f, 14.0f), juce::Justification::centredRight);
        }
    }

    bgRange = range;
    bgScale = analyzerRange();
}

// ================================================================ frame update
void EQDisplay::refresh (int frames, juce::uint64 settings)
{
    const double fs = proc.getDisplaySampleRate();
    SpectrumAnalyzer::Settings s;
    s.resolution = juce::roundToInt (raw (ID::anaRes));
    s.speed = juce::roundToInt (raw (ID::anaSpeed));
    s.tilt = raw (ID::anaTilt);
    s.floor = -1.18f * analyzerRange();
    s.peakHold = raw (ID::anaHold) > 0.5f;
    s.freeze = raw (ID::anaFreeze) > 0.5f;

    const int mode = juce::roundToInt (raw (ID::anaMode));
    bool moved = false;
    if (mode == 1 || mode >= 3) moved |= preAna.update (fs, s);
    if (mode >= 2) moved |= postAna.update (fs, s);
    if (mode == 4) moved |= scAna.update (fs, s);

    const juce::String rt = juce::String ((int) displayRange()) + " dB";
    if (rangeBtn.getButtonText() != rt) rangeBtn.setButtonText (rt);

    const float step = 1.0f - std::pow (0.7f, (float) frames);
    for (int b = 0; b < kNumBands; ++b)
    {
        const float target = (b == hover || b == areaHover || (dragging && sel[(size_t) b])) ? 1.0f : 0.0f;
        hoverAnim[(size_t) b] += (target - hoverAnim[(size_t) b]) * step;
    }

    const auto motion = glide();
    moved |= motion == Glide::Dynamics;

    // nothing on the display moved: four pictures a second are plenty
    Fingerprint f;
    f.value = settings;
    f.add ((float) fs).add (cursor.x).add (cursor.y);
    for (int v : { (int) cursorInside, hover, (int) labelHover, (int) labelPressed, labelBand, areaHover, rangeHover, primary, (int) press, juce::ModifierKeys::currentModifiers.getRawFlags(), (int) dragging,
                   proc.soloBand.load(), (int) proc.isSidechainConnected(), entryBand, entryRow, stripBand, stripHover }) f.add ((float) v);
    for (int b = 0; b < kNumBands; ++b)
        f.add (sel[(size_t) b] ? 1.0f : 0.0f).add (std::round (hoverAnim[(size_t) b] * 200.0f));
    const bool changed = f.value != lastPicture || motion == Glide::Settings;
    lastPicture = f.value;
    const double time = juce::Time::getMillisecondCounterHiRes();
    if (! changed && ! moved && time - lastPictureTime < 245.0) return;
    lastPictureTime = time;
    if (changed || ! moved) { repaint(); return; }

    Component::repaint();     // only the analyzer or the dynamics: the bands, nodes and labels stay as they are
}

BandParams EQDisplay::shownParams (int b) const
{
    const auto& s = shown[(size_t) b];
    auto p = proc.getBandParams (b);
    if (s.valid && ! dragging && ! valueMoving && rangeDragBand < 0)      // what is held follows the hand
    {
        p.freq = s.params.freq;
        p.gain = s.params.gain;
        p.q = s.params.q;
        p.range = s.params.range;
    }
    return p;
}

/** Moves the picture on towards the settings and the dynamics as they are now. */
EQDisplay::Glide EQDisplay::glide()
{
    const double time = juce::Time::getMillisecondCounterHiRes() * 0.001, dt = juce::jlimit (0.0, 0.1, time - lastGlide);
    lastGlide = time;
    const float near = 1.0f - (float) std::exp (-dt / 0.03), soft = 1.0f - (float) std::exp (-dt / 0.016);
    const bool held = juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown();
    auto result = Glide::None;
    proc.advanceShown (dt);

    for (int b = 0; b < kNumBands; ++b)
    {
        auto& s = shown[(size_t) b];
        const auto p = proc.getBandParams (b);
        if (! p.active) { s.valid = false; s.dyn = s.dynLead = 0.0f; continue; }

        const auto was = s.params;
        const bool jump = ! s.valid || held || was.type != p.type;
        s.params = p;
        s.valid = true;
        if (! jump)
        {
            const auto move = [near] (float from, float to, float close) { return std::abs (to - from) < close ? to : from + (to - from) * near; };
            s.params.freq = std::exp (move (std::log (was.freq), std::log (p.freq), 0.0005f));
            s.params.q = std::exp (move (std::log (was.q), std::log (p.q), 0.002f));
            s.params.gain = move (was.gain, p.gain, 0.01f);
            s.params.range = move (was.range, p.range, 0.01f);
            if (std::abs (s.params.freq - p.freq) < 0.001f * p.freq) s.params.freq = p.freq;
            if (std::abs (s.params.q - p.q) < 0.003f * p.q) s.params.q = p.q;
            if (s.params.freq != was.freq || s.params.q != was.q || s.params.gain != was.gain || s.params.range != was.range) result = Glide::Settings;
        }

        // two steps one after the other: no corners in the movement
        const float target = p.dyn && typeHasGain (p.type) && ! p.bypass ? proc.getBandDynamicOffset (b) : 0.0f, before = s.dyn;
        s.dynLead += (target - s.dynLead) * soft;
        s.dyn += (s.dynLead - s.dyn) * soft;
        if (std::abs (target - s.dyn) < 0.01f && std::abs (target - s.dynLead) < 0.01f) s.dyn = s.dynLead = target;
        if (s.dyn != before && result == Glide::None) result = Glide::Dynamics;
    }
    return result;
}

// ================================================================ drawing
/** Leaves out the points that lie on a straight line between their neighbours, give or take the tolerance. */
static void straighten (std::vector<juce::Point<float>>& v, float tolerance)
{
    if (v.size() < 3) return;
    size_t kept = 1;
    auto from = v[0];
    float least = -1.0e9f, most = 1.0e9f;     // slopes that pass all points since the last kept one
    for (size_t i = 1; i < v.size(); ++i)
    {
        const auto last = v[i - 1], to = v[i];
        if (const float slope = (to.y - from.y) / (to.x - from.x); slope < least || slope > most)
        {
            v[kept++] = from = last;
            least = -1.0e9f;
            most = 1.0e9f;
        }
        const float dx = to.x - from.x;
        least = juce::jmax (least, (to.y - tolerance - from.y) / dx);
        most = juce::jmin (most, (to.y + tolerance - from.y) / dx);
    }
    const auto end = v.back();
    v[kept++] = end;
    v.resize (kept);
}

/** Draws the area in one plain colour and gives back the line. */
juce::Path EQDisplay::drawSpectrum (juce::Graphics& g, juce::Rectangle<float> p, const SpectrumAnalyzer& ana,
                                    bool peak, juce::Colour area) const
{
    juce::Path path;
    if (! ana.hasData()) return path;

    // every point shows the highest level around it, from 2 pixels before to half a pixel after;
    // a smooth curve runs through the points
    const float step = 2.0f, perDB = p.getHeight() * specHeight / analyzerRange();
    const int n = (int) (p.getWidth() / step) + 2;
    const double perPixel = std::pow (fMax / fMin, 1.0 / juce::jmax (1.0, (double) p.getWidth()));
    const double ratio = std::pow (perPixel, step), span = std::pow (perPixel, 2.5);
    double f1 = freqForX (p.getX() - 2.0f);
    std::vector<float> ys ((size_t) n);
    for (auto& y : ys)
    {
        y = juce::jlimit (p.getY(), p.getBottom() + 2.0f, p.getY() + p.getHeight() * specTop - ana.getLevel (f1, f1 * span, peak) * perDB);
        f1 *= ratio;
    }

    // corner points of the line, and of the area: it ends where the line begins
    std::vector<juce::Point<float>> corners, edge;
    corners.reserve ((size_t) (2 * n));
    edge.reserve ((size_t) n);
    corners.push_back ({ p.getX(), ys[0] });
    edge.push_back ({ p.getX(), ys[0] + 0.5f });
    for (int i = 1; i < n; ++i)
    {
        const float y0 = ys[(size_t) juce::jmax (0, i - 2)], y1 = ys[(size_t) i - 1], y2 = ys[(size_t) i], y3 = ys[(size_t) juce::jmin (n - 1, i + 1)];
        const float x = p.getX() + (float) i * step;
        const float bend = (y1 + y2 - y0 - y3) / 16.0f;
        if (std::abs (bend) > 0.1f) corners.push_back ({ x - step * 0.5f, 0.5f * (y1 + y2) + bend });
        corners.push_back ({ x, y2 });
        edge.push_back ({ x, y2 + 0.25f * (std::hypot (1.0f, (y2 - y1) / step) + std::hypot (1.0f, (y3 - y2) / step)) });
    }
    straighten (corners, 0.05f);
    straighten (edge, 0.4f);     // very faint and under the line

    path.preallocateSpace (3 * (int) corners.size());
    path.startNewSubPath (corners[0]);
    for (size_t k = 1; k < corners.size(); ++k) path.lineTo (corners[k]);
    if (! area.isTransparent())
    {
        juce::Path fill;
        fill.preallocateSpace (3 * (int) edge.size() + 24);
        fill.startNewSubPath (edge[0]);
        for (size_t k = 1; k < edge.size(); ++k) fill.lineTo (edge[k]);
        fill.lineTo (p.getRight() + step, p.getBottom() + 2.0f);
        fill.lineTo (p.getX(), p.getBottom() + 2.0f);
        fill.closeSubPath();
        g.setColour (area);
        g.fillPath (fill);
    }
    return path;
}

/** The background again, on top of the spectrum: it lets the areas fade evenly from the top to the bottom of the
    window, and near the bottom areas and lines once more. Much lighter than fills with a gradient. */
void EQDisplay::makeFades (juce::Rectangle<float> p)
{
    const float h = p.getHeight(), top = p.getY() - 0.072f * h, bottom = p.getY() + 1.056f * h, fadeStart = p.getY() + 0.817f * h;
    const int w = background.getWidth(), rows = background.getHeight();
    areaFade = juce::Image (juce::Image::ARGB, w, rows, false);
    lineFade = juce::Image (juce::Image::ARGB, w, rows, false);
    const juce::Image::BitmapData from (background, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData areas (areaFade, juce::Image::BitmapData::writeOnly), lines (lineFade, juce::Image::BitmapData::writeOnly);
    const auto cover = [&] (juce::Image::BitmapData& to, int row, float seen)       // seen: how much of the spectrum stays
    {
        const auto hide = (juce::uint32) juce::roundToInt (256.0f * (1.0f - juce::jlimit (0.0f, 1.0f, seen)));
        const auto* a = from.getLinePointer (row);
        auto* b = to.getLinePointer (row);
        for (int i = 0; i < 4 * w; ++i) b[i] = (juce::uint8) ((a[i] * hide + 128) >> 8);
    };
    for (int row = 0; row < rows; ++row)
    {
        const float y = ((float) row + 0.5f) / bgPixels;
        const float low = juce::jmin (1.0f, (bottom - y) / (bottom - fadeStart));
        cover (lines, row, low);
        cover (areas, row, low * (bottom - y) / (bottom - top));
    }
}

std::vector<int> EQDisplay::drawingOrder() const
{
    std::vector<int> order;
    for (int b = 0; b < kNumBands; ++b) if (! sel[(size_t) b]) order.push_back (b);
    for (int b = 0; b < kNumBands; ++b) if (sel[(size_t) b] && b != primary) order.push_back (b);
    if (primary >= 0) order.push_back (primary);
    return order;
}

juce::Path EQDisplay::curvePath (const std::vector<float>& v, juce::Rectangle<float> p) const
{
    const float zero = yForDB (0.0f), perDB = p.getHeight() * rangeHeight / displayRange();
    juce::Path path;
    path.preallocateSpace (3 * curveCount + 12);
    for (int i = 0; i < curveCount; ++i)
    {
        const float y = juce::jlimit (p.getY() - 20.0f, p.getBottom() + 20.0f, zero - v[(size_t) i] * perDB);
        if (i == 0) path.startNewSubPath (xs[(size_t) i], y);
        else path.lineTo (xs[(size_t) i], y);
    }
    return path;
}

void EQDisplay::drawBands (juce::Graphics& g, juce::Rectangle<float> p)
{
    const int count = curveCount;
    if (count < 2) return;

    const float y0 = yForDB (0.0f), perDB = p.getHeight() * rangeHeight / displayRange();
    const int solo = proc.soloBand.load();
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (p.toNearestInt());

    for (int b : drawingOrder())
    {
        auto bpm = shownParams (b);
        if (bpm.classic && raw (ID::tsOn) < 0.5f) bpm.pl = Placement::All;
        const auto& c = cache[(size_t) b];
        if (! bpm.active || ! c.valid) continue;
        const bool dynamic = bpm.dyn && typeHasGain (bpm.type) && ! bpm.bypass;

        const bool isSel = sel[(size_t) b];
        const float hv = hoverAnim[(size_t) b];
        const bool dimmed = solo >= 0 && solo != b;
        const auto col = bandColour (b);
        const float shade = bpm.bypass ? 0.35f : dimmed ? 0.4f : 1.0f;
        const auto curve = curvePath (c.dbStatic, p);
        const float x1 = xs[0], x2 = xs[(size_t) count - 1];

        if (dynamic && ! c.dbRange.empty())
        {
            // the room the band moves in, a little stronger towards the far end
            const auto far = curvePath (c.dbRange, p);
            juce::Path room (curve);
            for (int i = count - 1; i >= 0; --i)
                room.lineTo (xs[(size_t) i], juce::jlimit (p.getY() - 20.0f, p.getBottom() + 20.0f, y0 - c.dbRange[(size_t) i] * perDB));
            room.closeSubPath();
            const float a = (isSel ? 0.48f : 0.24f + 0.12f * hv) * shade, gs = gainScale();
            juce::ColourGradient fill (col.withAlpha (a * 0.85f), 0, yForDB (bpm.gain * gs), col.withAlpha (a * 1.12f), 0, yForDB ((bpm.gain + bpm.range) * gs), false);
            if (std::abs (fill.point1.y - fill.point2.y) < 1.0f) fill.point2.y += 1.0f;
            g.setGradientFill (fill);
            g.fillPath (room);
            g.setColour (col.withAlpha ((isSel ? 0.85f : 0.45f + 0.2f * hv) * shade));
            g.strokePath (far, juce::PathStrokeType (1.0f));
        }

        const float solid = solo == b ? 0.45f : (dynamic ? (isSel ? 0.10f : 0.05f * hv) : (isSel ? 0.20f : 0.0f) + (isSel ? 0.15f : 0.26f) * hv) * shade;
        if (solid > 0.004f)
        {
            // cuts are filled below the curve, everything else up to the zero line
            const bool below = isCut (bpm.type) || bpm.type == FilterType::BandPass;
            const float base = below ? p.getBottom() + 20.0f : y0;
            juce::Path area (curve);
            area.lineTo (x2, base);
            area.lineTo (x1, base);
            area.closeSubPath();
            const float peak = below ? y0 : yForDB (displayGain (bpm));
            if (below || std::abs (peak - y0) < 2.0f) g.setColour (col.withAlpha (solid));
            else g.setGradientFill (juce::ColourGradient (col.withAlpha (solid * 1.15f), 0, peak, col.withAlpha (solid * 0.65f), 0, y0, false));
            g.fillPath (area);
        }

        g.setColour (col.withAlpha ((isSel ? 0.9f : 0.5f + 0.35f * hv) * shade));
        strokeStyled (g, curve, isSel ? 1.4f : 1.1f, bpm.pl);
    }
}

void EQDisplay::drawOverall (juce::Graphics& g, juce::Rectangle<float> p)
{
    const int count = curveCount;
    if (count < 2) return;

    std::vector<float> compT ((size_t) count, 0.0f), compS ((size_t) count, 0.0f);
    bool anyTS = false, anyBand = false;
    const float y0 = yForDB (0.0f);
    for (int b = 0; b < kNumBands; ++b)
    {
        auto bpm = shownParams (b);
        if (bpm.classic && raw (ID::tsOn) < 0.5f) bpm.pl = Placement::All;
        const auto& c = cache[(size_t) b];
        if (! bpm.active || ! c.valid) continue;
        anyBand = true;
        if (bpm.bypass) continue;
        for (int i = 0; i < count; ++i)
        {
            if (bpm.pl != Placement::Sustain)   compT[(size_t) i] += c.db[(size_t) i];
            if (bpm.pl != Placement::Transient) compS[(size_t) i] += c.db[(size_t) i];
        }
        if (bpm.pl != Placement::All) anyTS = true;
    }

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (p.toNearestInt());

    total = compT;
    if (anyBand && countSelected() == 0 && areaHover < 0 && hover < 0)
    {
        auto area = curvePath (compT, p);
        area.lineTo (xs[(size_t) count - 1], y0);
        area.lineTo (xs[0], y0);
        area.closeSubPath();
        g.setColour (graphColours (desk).line.withAlpha (0.06f));
        g.fillPath (area);
    }

    if (! anyBand)
    {
        g.setColour (graphColours (desk).line);
        g.fillRect (p.getX(), y0 - 1.0f, p.getWidth(), 2.0f);
        return;
    }

    auto drawComposite = [&] (const std::vector<float>& v, juce::Colour c, Placement style)
    {
        const auto path = curvePath (v, p);
        g.setColour (c);
        strokeStyled (g, path, 2.4f, style);
    };

    if (anyTS)
    {
        drawComposite (compT, Colours::transient, Placement::Transient);
        drawComposite (compS, Colours::sustain, Placement::Sustain);
    }
    else
    {
        drawComposite (compT, graphColours (desk).line, Placement::All);
    }
}

void EQDisplay::drawNodes (juce::Graphics& g)
{
    const int solo = proc.soloBand.load();

    for (int b = 0; b < kNumBands; ++b)
    {
        auto bpm = shownParams (b);
        if (bpm.classic && raw (ID::tsOn) < 0.5f) bpm.pl = Placement::All;
        if (! bpm.active) continue;

        const auto pos = getNodePosition (b);
        const bool isSel = sel[(size_t) b];
        const float hv = hoverAnim[(size_t) b];
        const float r = 5.6f + 0.5f * hv + (isSel ? 0.8f : 0.0f);
        const auto band = bandColour (b);
        const juce::Colour col = bpm.bypass ? band.withMultipliedSaturation (0.2f).darker (0.25f) : band;

        // cuts and the tilt are held on a stem
        const auto& c = cache[(size_t) b];
        if ((isCut (bpm.type) || bpm.type == FilterType::TiltShelf) && c.valid && xs.size() > 1)
        {
            const auto i = (size_t) juce::jlimit (0, (int) c.dbStatic.size() - 1, juce::roundToInt (pos.x / juce::jmax (1.0f, getPlotArea().getWidth()) * (float) (xs.size() - 1)));
            g.setColour (band.withAlpha (0.55f));
            g.drawLine (pos.x, pos.y, pos.x, yForDB (c.dbStatic[i]), 1.0f);
        }

        if (bpm.dyn && typeHasGain (bpm.type) && ! bpm.bypass)
        {
            // handle of the dynamic range: two small arrows
            const auto at = rangeHandlePos (b);
            const bool hot = rangeDragBand == b || rangeHover == b;
            g.setColour (juce::Colours::white.withAlpha (hot ? 1.0f : 0.6f));
            juce::Path arrows;
            arrows.addTriangle (at.x - 3.6f, at.y - 3.0f, at.x + 3.6f, at.y - 3.0f, at.x, at.y - 9.0f);
            arrows.addTriangle (at.x - 3.6f, at.y + 3.0f, at.x + 3.6f, at.y + 3.0f, at.x, at.y + 9.0f);
            g.fillPath (arrows);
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

        const float a = solo >= 0 && solo != b ? 0.45f : 1.0f;
        if (hv > 0.02f || isSel)
        {
            const float glow = r + 9.0f;
            g.setGradientFill (juce::ColourGradient (col.withAlpha (0.35f * juce::jmax (hv, isSel ? 0.5f : 0.0f) * a), pos, col.withAlpha (0.0f), pos.translated (glow, 0.0f), true));
            g.fillEllipse (pos.x - glow, pos.y - glow, glow * 2.0f, glow * 2.0f);
        }
        if (isSel)
        {
            g.setColour (juce::Colours::white.withAlpha (a));
            g.fillPath (makeShape (r + 2.4f));
            g.setColour (juce::Colour (0xff15171a).withAlpha (a));
            g.fillPath (makeShape (r + 0.6f));
        }
        const auto shape = makeShape (r);
        g.setColour (col.withAlpha (a));
        g.fillPath (shape);
        if (! isSel)
        {
            g.setColour (col.brighter (0.9f).withAlpha (0.75f * a));
            g.strokePath (makeShape (r - 0.5f), juce::PathStrokeType (1.0f));
        }

        if (solo == b)
        {
            g.setColour (col);
            g.setFont (uiFont (9.0f, true));
            crispText (g, "SOLO", juce::Rectangle<float> (pos.x - 20.0f, pos.y + r + 4.0f, 40.0f, 11.0f), juce::Justification::centred);
        }
    }
}

bool EQDisplay::previewShown() const
{
    return cursorInside && ! dragging && ! lassoActive && rangeDragBand < 0 && labelPressed == LabelPart::None && entryBand < 0
        && hover < 0 && rangeHover < 0 && areaHover < 0 && labelBand < 0 && getPlotArea().withTrimmedBottom (20.0f).contains (cursor);
}

/** The band a click would make here, faintly; dashed when a click only deselects. */
void EQDisplay::drawPreview (juce::Graphics& g, juce::Rectangle<float> p)
{
    if (! previewShown() || xs.size() < 2) return;
    bool room = false;
    for (int b = 0; b < kNumBands && ! room; ++b) room = bandValue (b, "active") < 0.5f;
    if (! room) return;

    const auto line = graphColours (desk).line;
    auto glow = [&g] (juce::Point<float> c, juce::Colour colour, float size)
    {
        g.setGradientFill (juce::ColourGradient (colour, c, colour.withAlpha (0.0f), c.translated (size, 0.0f), true));
        g.fillEllipse (c.x - size, c.y - size, size * 2.0f, size * 2.0f);
    };

    if (nearCurve (cursor, 6.75f))
    {
        const juce::Point<float> at (cursor.x, curveY (cursor.x));
        glow (at, line.withAlpha (0.45f), 13.0f);
        g.setColour (line);
        g.fillEllipse (at.x - 4.6f, at.y - 4.6f, 9.2f, 9.2f);
        g.setColour (line.brighter (0.8f));
        g.drawEllipse (at.x - 4.6f, at.y - 4.6f, 9.2f, 9.2f, 1.0f);
        const double f = freqForX (cursor.x);
        drawFilterShapeIcon (g, { at.x - 6.0f, at.y - 21.0f, 12.0f, 8.0f }, curveShape (f),
                             juce::Colour (0xffc9ced2).withAlpha (0.8f), 1.2f);
        return;
    }

    const auto n = newBandAt (cursor);
    BandParams bp;
    bp.type = n.type; bp.freq = n.freq; bp.gain = n.gain * gainScale(); bp.q = n.q;
    const SectionSet filter = FilterDesign::design (toSpec (bp), curveFs);
    constexpr float reach = 125.0f;
    juce::Path path;
    bool first = true;
    for (float x = juce::jmax (p.getX(), cursor.x - reach); x <= juce::jmin (p.getRight(), cursor.x + reach); x += 1.5f)
    {
        const double w = 2.0 * kPi * freqForX (x) / curveFs;
        const float y = juce::jlimit (p.getY() - 40.0f, p.getBottom() + 40.0f, yForDB (toDB (std::abs (filter.response (w)))));
        if (std::exchange (first, false)) path.startNewSubPath (x, y); else path.lineTo (x, y);
    }
    if (path.isEmpty()) return;

    glow (cursor, line.withAlpha (0.13f), 20.0f);
    const juce::Colour ink (0xffd6d9dc);
    juce::ColourGradient fade (ink.withAlpha (0.0f), cursor.x - reach, 0, ink.withAlpha (0.0f), cursor.x + reach, 0, false);
    fade.addColour (0.5, ink.withAlpha (0.5f));
    g.setGradientFill (fade);
    juce::PathStrokeType stroke (1.3f);
    if (countSelected() > 0)
    {
        const float dash[] = { 5.0f, 4.0f };
        juce::Path dashed;
        stroke.createDashedStroke (dashed, path, dash, 2);
        g.fillPath (dashed);
    }
    else g.strokePath (path, stroke);
}

/** The frequency under the mouse, on the scale at the bottom. */
void EQDisplay::drawCursorInfo (juce::Graphics& g, juce::Rectangle<float> p)
{
    if (! cursorInside || lassoActive || ! p.contains (cursor)) return;
    const auto text = exactFrequency (freqForX (cursor.x));
    g.setFont (uiFont (11.0f));
    const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 8.0f;
    const auto r = juce::Rectangle<float> (juce::jlimit (p.getX() + 2.0f, p.getRight() - w - 2.0f, cursor.x - w * 0.5f), p.getBottom() - 18.0f, w, 16.0f);
    const auto ground = graphColours (desk).bottom;
    juce::ColourGradient back (ground.withAlpha (0.0f), r.getX() - 22.0f, 0, ground.withAlpha (0.0f), r.getRight() + 22.0f, 0, false);
    back.addColour (0.3, ground);
    back.addColour (0.7, ground);
    g.setGradientFill (back);
    g.fillRect (r.expanded (22.0f, 0.0f));
    g.setColour (juce::Colour (0xffe6e9eb));
    crispText (g, text, r, juce::Justification::centred);
}

void EQDisplay::drawOverlay (juce::Graphics& g, juce::Rectangle<float> p)
{
    drawNodes (g);

    if (lassoActive && ! lassoRect.isEmpty())
    {
        g.setColour (graphColours (desk).line.withAlpha (0.08f));
        g.fillRect (lassoRect);
        g.setColour (graphColours (desk).line.withAlpha (0.6f));
        g.drawRect (lassoRect, 1.0f);
    }

    drawPreview (g, p);
    drawCursorInfo (g, p);
    drawNodeLabel (g, dragging ? primary : labelBand);
    if (stripOpen()) drawStrip (g);

    if (raw (ID::anaFreeze) > 0.5f && juce::roundToInt (raw (ID::anaMode)) != 0)
    {
        g.setColour (graphColours (desk).line.withAlpha (0.8f));
        g.setFont (uiFont (9.5f, true));
        crispText (g, "ANALYZER FROZEN", p.reduced (12.0f, 8.0f), juce::Justification::topLeft);
    }
}

void EQDisplay::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    if (auto* parent = getParentComponent())      // the graph has a look of its own, the editor knows the console
        if (auto* l = dynamic_cast<StructQLookAndFeel*> (&parent->getLookAndFeel()))
            desk = l->getDeskStyle();
    updateGeometry();
    const float pixels = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (background.isNull() || bgPixels != pixels || bgRange != displayRange() || bgScale != analyzerRange())
    {
        bgPixels = pixels;     // follows the screen the window is on
        rebuildBackground();
    }

    const auto p = getPlotArea();
    const auto all = getLocalBounds().toFloat();
    g.drawImage (background, all);

    const int mode = juce::roundToInt (raw (ID::anaMode));
    const bool hold = raw (ID::anaHold) > 0.5f;
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (p.toNearestInt());
        const auto white = juce::Colours::white;
        std::array<std::pair<juce::Path, juce::Colour>, 4> lines;
        // Pre alone is stronger than Pre next to Post
        if (mode == 1) lines[0] = { drawSpectrum (g, p, preAna, false, white.withAlpha (0.125f)), white.withAlpha (0.17f) };
        if (mode >= 3) lines[0] = { drawSpectrum (g, p, preAna, false, white.withAlpha (0.07f)), white.withAlpha (0.096f) };
        if (mode >= 2) lines[1] = { drawSpectrum (g, p, postAna, false, white.withAlpha (0.07f)), white.withAlpha (0.35f) };
        if (mode == 4 && proc.isSidechainConnected())
            lines[2] = { drawSpectrum (g, p, scAna, false, juce::Colour (0xffffa0a5).withAlpha (0.13f)), juce::Colour (0xffff7676).withAlpha (0.6f) };
        if (hold && mode != 0)
            lines[3] = { drawSpectrum (g, p, mode == 1 ? preAna : postAna, true, {}), juce::Colour (0xffffe08a).withAlpha (0.55f) };
        if (mode != 0)
        {
            if (areaFade.isNull()) makeFades (p);
            g.setOpacity (1.0f);
            g.drawImage (areaFade, all);
            for (const auto& [path, colour] : lines)
            {
                g.setColour (colour);
                g.strokePath (path, juce::PathStrokeType (1.0f));
            }
            g.setOpacity (1.0f);
            g.drawImage (lineFade, all);
        }
    }

    for (int b = 0; b < kNumBands; ++b)
    {
        const auto bp = shownParams (b);
        if (bp.active) updateCurveCache (b, bp, shown[(size_t) b].dyn);
        else cache[(size_t) b].valid = false;
    }

    // What does not move with the sound is kept as two pictures while nothing of it changes:
    // the bands under the overall curve, nodes and labels above it. Without a dynamic band one picture holds all.
    bool live = false;
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto bp = proc.getBandParams (b);
        live = live || (bp.active && (bp.dyn || shown[(size_t) b].dyn != 0.0f));
    }
    const bool changed = std::exchange (overlayPixels, pixels) != pixels || std::exchange (overlayDesk, desk) != desk || overlayChanged;
    overlayChanged = false;
    if (changed)
    {
        bandLayer = overlay = {};
        drawBands (g, p);
        drawOverall (g, p);
        drawOverlay (g, p);
        return;
    }
    const auto keep = [&] (juce::Image& image, auto draw)
    {
        if (! image.isNull()) return;
        image = juce::Image (juce::Image::ARGB, background.getWidth(), background.getHeight(), true);
        juce::Graphics o (image);
        o.addTransform (juce::AffineTransform::scale (pixels));
        draw (o);
    };
    if (std::exchange (layersLive, live) != live) bandLayer = overlay = {};
    keep (bandLayer, [&] (juce::Graphics& o) { drawBands (o, p); if (! live) { drawOverall (o, p); drawOverlay (o, p); } });
    g.drawImage (bandLayer, all);
    if (! live) return;
    keep (overlay, [&] (juce::Graphics& o) { drawOverlay (o, p); });
    drawOverall (g, p);
    g.drawImage (overlay, all);
}
