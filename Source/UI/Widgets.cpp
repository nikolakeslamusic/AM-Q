#include "Widgets.h"
#include "LookAndFeel.h"

namespace sq
{
void drawFilterShapeIcon (juce::Graphics& g, juce::Rectangle<float> a, FilterType type, juce::Colour colour, float th)
{
    using juce::Path;
    const float l = a.getX(), r = a.getRight(), t = a.getY(), b = a.getBottom();
    const float w = a.getWidth(), mid = a.getCentreY();
    Path p;

    switch (type)
    {
        case FilterType::Bell:
            p.startNewSubPath (l, mid + 2.0f);
            p.lineTo (l + w * 0.28f, mid + 2.0f);
            p.cubicTo (l + w * 0.42f, mid + 2.0f, l + w * 0.42f, t, l + w * 0.5f, t);
            p.cubicTo (l + w * 0.58f, t, l + w * 0.58f, mid + 2.0f, l + w * 0.72f, mid + 2.0f);
            p.lineTo (r, mid + 2.0f);
            break;
        case FilterType::LowShelf:
            p.startNewSubPath (l, t + 1.0f);
            p.lineTo (l + w * 0.3f, t + 1.0f);
            p.cubicTo (l + w * 0.5f, t + 1.0f, l + w * 0.5f, b - 1.0f, l + w * 0.7f, b - 1.0f);
            p.lineTo (r, b - 1.0f);
            break;
        case FilterType::HighShelf:
            p.startNewSubPath (l, b - 1.0f);
            p.lineTo (l + w * 0.3f, b - 1.0f);
            p.cubicTo (l + w * 0.5f, b - 1.0f, l + w * 0.5f, t + 1.0f, l + w * 0.7f, t + 1.0f);
            p.lineTo (r, t + 1.0f);
            break;
        case FilterType::LowCut:
            p.startNewSubPath (l + w * 0.08f, b);
            p.cubicTo (l + w * 0.3f, t + 3.0f, l + w * 0.38f, t + 1.0f, l + w * 0.55f, t + 1.0f);
            p.lineTo (r, t + 1.0f);
            break;
        case FilterType::HighCut:
            p.startNewSubPath (l, t + 1.0f);
            p.lineTo (l + w * 0.45f, t + 1.0f);
            p.cubicTo (l + w * 0.62f, t + 1.0f, l + w * 0.7f, t + 3.0f, l + w * 0.92f, b);
            break;
        case FilterType::Notch:
            p.startNewSubPath (l, t + 2.0f);
            p.lineTo (l + w * 0.36f, t + 2.0f);
            p.cubicTo (l + w * 0.46f, t + 2.0f, l + w * 0.47f, b, l + w * 0.5f, b);
            p.cubicTo (l + w * 0.53f, b, l + w * 0.54f, t + 2.0f, l + w * 0.64f, t + 2.0f);
            p.lineTo (r, t + 2.0f);
            break;
        case FilterType::BandPass:
            p.startNewSubPath (l + w * 0.05f, b);
            p.cubicTo (l + w * 0.3f, b, l + w * 0.38f, t + 1.0f, l + w * 0.5f, t + 1.0f);
            p.cubicTo (l + w * 0.62f, t + 1.0f, l + w * 0.7f, b, l + w * 0.95f, b);
            break;
        case FilterType::TiltShelf:
            p.startNewSubPath (l, b - 2.0f);
            p.lineTo (l + w * 0.25f, b - 2.0f);
            p.cubicTo (l + w * 0.45f, b - 2.0f, l + w * 0.55f, t + 2.0f, l + w * 0.75f, t + 2.0f);
            p.lineTo (r, t + 2.0f);
            break;
    }

    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ------------------------------------------------------------------ ShapeButton
ShapeButton::ShapeButton (FilterType t) : juce::Button ("shape"), type (t)
{
    static const char* names[] = { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass", "Tilt Shelf" };
    setTooltip (names[(int) t]);
}

void ShapeButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    applyThemeFor (*this);
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = getToggleState();
    if (on)
    {
        g.setColour (accent.withAlpha (0.20f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (accent.withAlpha (0.6f));
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }
    else if (highlighted || down)
    {
        g.setColour (juce::Colours::white.withAlpha (down ? 0.10f : 0.06f));
        g.fillRoundedRectangle (r, 5.0f);
    }

    const auto icon = r.reduced (r.getWidth() * 0.18f, r.getHeight() * 0.26f);
    drawFilterShapeIcon (g, icon, type, on ? accent.brighter (0.3f) : (highlighted ? Colours::text : Colours::textDim), 1.6f);
}

// ------------------------------------------------------------------ IconButton
IconButton::IconButton (Icon i, const juce::String& name) : juce::Button (name), icon (i)
{
    setTooltip (name);
}

void IconButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    applyThemeFor (*this);
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    if (highlighted || down)
    {
        g.setColour (juce::Colours::white.withAlpha (down ? 0.12f : 0.07f));
        g.fillEllipse (r);
    }

    const auto c = r.getCentre();
    const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.28f;
    juce::Path p;

    juce::Colour col = highlighted ? Colours::text : Colours::textDim;
    if (icon == Icon::Solo)
    {
        // headphones
        col = getToggleState() ? accent.brighter (0.3f) : col;
        if (getToggleState())
        {
            g.setColour (accent.withAlpha (0.22f));
            g.fillEllipse (r);
        }
        p.addCentredArc (c.x, c.y + 1.0f, s * 1.1f, s * 1.1f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
        p.addRoundedRectangle (c.x - s * 1.35f, c.y + 0.5f, s * 0.55f, s * 1.1f, 1.0f);
        p.addRoundedRectangle (c.x + s * 0.8f, c.y + 0.5f, s * 0.55f, s * 1.1f, 1.0f);
    }
    else if (icon == Icon::Undo || icon == Icon::Redo)
    {
        const float dir = icon == Icon::Undo ? 1.0f : -1.0f;
        p.addCentredArc (c.x, c.y + 1.0f, s, s, 0.0f, dir * -1.9f, dir * 1.1f, true);
        const float ax = c.x - dir * s * 0.95f, ay = c.y - s * 0.25f;
        p.startNewSubPath (ax - dir * 0.0f, ay - s * 0.55f);
        p.lineTo (ax, ay + 0.5f);
        p.lineTo (ax + dir * s * 0.6f, ay + 0.5f);
    }
    else if (icon == Icon::Copy)
    {
        p.addRoundedRectangle (c.x - s, c.y - s * 0.6f, s * 1.3f, s * 1.6f, 1.5f);
        p.addRoundedRectangle (c.x - s * 0.4f, c.y - s * 1.1f, s * 1.3f, s * 1.6f, 1.5f);
    }
    else if (icon == Icon::Gear)
    {
        col = getToggleState() ? accent.brighter (0.3f) : col;
        const int teeth = 8;
        for (int i = 0; i < teeth; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) teeth;
            p.startNewSubPath (c.x + std::cos (a) * s * 0.95f, c.y + std::sin (a) * s * 0.95f);
            p.lineTo (c.x + std::cos (a) * s * 1.45f, c.y + std::sin (a) * s * 1.45f);
        }
        p.addEllipse (c.x - s * 0.9f, c.y - s * 0.9f, s * 1.8f, s * 1.8f);
        p.addEllipse (c.x - s * 0.35f, c.y - s * 0.35f, s * 0.7f, s * 0.7f);
    }
    else if (icon == Icon::Prev || icon == Icon::Next)
    {
        const float d = icon == Icon::Prev ? 1.0f : -1.0f;
        p.startNewSubPath (c.x + d * s * 0.45f, c.y - s * 0.9f);
        p.lineTo (c.x - d * s * 0.45f, c.y);
        p.lineTo (c.x + d * s * 0.45f, c.y + s * 0.9f);
    }
    else if (icon == Icon::PhaseInv)
    {
        col = getToggleState() ? accent.brighter (0.3f) : col;
        p.addEllipse (c.x - s, c.y - s, s * 2.0f, s * 2.0f);
        p.startNewSubPath (c.x + s * 1.2f, c.y - s * 1.4f);
        p.lineTo (c.x - s * 1.2f, c.y + s * 1.4f);
    }
    else if (icon == Icon::AutoGain)
    {
        col = getToggleState() ? accent.brighter (0.3f) : col;
        // level bar with up / down arrows
        p.startNewSubPath (c.x - s * 1.3f, c.y); p.lineTo (c.x + s * 1.3f, c.y);
        p.startNewSubPath (c.x - s * 0.5f, c.y - s * 1.4f); p.lineTo (c.x - s * 0.5f, c.y - s * 0.35f);
        p.startNewSubPath (c.x - s * 0.9f, c.y - s * 0.8f); p.lineTo (c.x - s * 0.5f, c.y - s * 0.35f); p.lineTo (c.x - s * 0.1f, c.y - s * 0.8f);
        p.startNewSubPath (c.x + s * 0.5f, c.y + s * 1.4f); p.lineTo (c.x + s * 0.5f, c.y + s * 0.35f);
        p.startNewSubPath (c.x + s * 0.1f, c.y + s * 0.8f); p.lineTo (c.x + s * 0.5f, c.y + s * 0.35f); p.lineTo (c.x + s * 0.9f, c.y + s * 0.8f);
    }
    else if (icon == Icon::Power)
    {
        // toggle state ON means bypassed -> dim; OFF -> band active -> accent
        col = getToggleState() ? Colours::textDim.withAlpha (0.6f) : accent;
        p.addCentredArc (c.x, c.y + 0.5f, s, s, 0.0f, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
        p.startNewSubPath (c.x, c.y - s - 1.0f);
        p.lineTo (c.x, c.y);
    }
    else
    {
        p.startNewSubPath (c.x - s, c.y - s); p.lineTo (c.x + s, c.y + s);
        p.startNewSubPath (c.x + s, c.y - s); p.lineTo (c.x - s, c.y + s);
    }

    g.setColour (col);
    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ------------------------------------------------------------------ ValueLabel
ValueLabel::ValueLabel()
{
    setSliderStyle (juce::Slider::LinearBarVertical);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setMouseDragSensitivity (220);
    setVelocityBasedMode (false);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void ValueLabel::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    auto r = getLocalBounds().toFloat();
    const bool over = isMouseOverOrDragging();
    if (over)
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillRoundedRectangle (r.reduced (0.5f, 3.0f), 3.0f);
    }
    g.setColour (isAnalogTheme() ? shelfInk() : Colours::text);
    g.setFont (uiFont (13.4f));
    crispText (g, getTextFromValue (getValue()), r.reduced (3.0f, 0.0f), justification);
}

// ------------------------------------------------------------------ MiniKnob
MiniKnob::MiniKnob (const juce::String& name)
{
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setRotaryParameters (juce::MathConstants<float>::pi * 1.222f, juce::MathConstants<float>::pi * 2.778f, true);
    setMouseDragSensitivity (200);
    getProperties().set (inlineName, name);
}

void MiniKnob::mouseDoubleClick (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    editor = std::make_unique<juce::TextEditor>();
    editor->setFont (uiFont (12.5f));
    editor->setText (getTextFromValue (getValue()), false);
    editor->setBounds (getLocalBounds().withTrimmedLeft (getHeight()).reduced (0, 1));
    addAndMakeVisible (*editor);
    editor->grabKeyboardFocus();
    editor->selectAll();
    auto finish = [this] (bool apply)
    {
        if (editor == nullptr) return;
        auto e = std::move (editor);   // a focus change while closing must not run this twice
        if (apply && e->getText().containsAnyOf ("0123456789"))
        {
            if (onType) onType();
            setValue (getValueFromText (e->getText()), juce::sendNotificationSync);
        }
        juce::MessageManager::callAsync ([p = std::shared_ptr<juce::TextEditor> (std::move (e))] {});   // delete after its callback
        repaint();
    };
    editor->onReturnKey = [finish] { finish (true); };
    editor->onFocusLost = [finish] { finish (true); };
    editor->onEscapeKey = [finish] { finish (false); };
}

// ------------------------------------------------------------------ LevelMeter
LevelMeter::LevelMeter()
{
    setOpaque (true);
    setTooltip ("Output level (click to reset the peak)");
}

void LevelMeter::push (float l, float r, int frames)
{
    const float in[2] { l, r };
    for (int c = 0; c < 2; ++c)
    {
        const float db = in[c];
        level[c] = db > level[c] ? db : juce::jmax (db, level[c] - 0.9f * (float) frames);
        if (db >= hold[c]) { hold[c] = db; holdCounter[c] = 60; }
        else if ((holdCounter[c] -= frames) <= 0) hold[c] = juce::jmax (level[c], hold[c] - 0.6f * (float) frames);
        maxPeak = juce::jmax (maxPeak, db);
    }
    // repaint only when something visible moved (quarter dB steps)
    bool changed = false;
    for (int i = 0; i < 4; ++i)
    {
        const int v = juce::roundToInt (juce::jlimit (-48.0f, 6.0f, i < 2 ? level[i] : hold[i - 2]) * 4.0f);
        if (v != shown[i]) { shown[i] = v; changed = true; }
    }
    if (changed) repaint();
}

void LevelMeter::paintLamps (juce::Graphics& g, juce::Rectangle<float> r, bool on)
{
    using juce::Colour;
    const bool led = currentTheme() == DeskStyle::British;
    const int n = led ? 40 : 22;
    const float gap = 4.0f, w = (r.getWidth() - gap) * 0.5f, sg = led ? 2.4f : 4.0f, sh = (r.getHeight() - sg * (float) (n - 1)) / (float) n;
    g.fillAll (Colour (0xff0b0b0b));
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            const auto s = juce::Rectangle<float> (r.getX() + (float) c * (w + gap), r.getBottom() - (float) (i + 1) * sh - (float) i * sg, w, sh);
            const float q = (float) i / (float) n;
            if (led)
                g.setColour (Colour (q >= 0.9f ? (on ? 0xfffff1cf : 0xff35322b) : q >= 0.68f ? (on ? 0xffffb53a : 0xff33270f) : (on ? 0xff63c46d : 0xff152a18)));
            else if (on)
                g.setGradientFill (juce::ColourGradient (Colour (q >= 0.82f ? 0xffffffff : 0xffffe2a0), s.getCentreX(), s.getCentreY(),
                                                         Colour (q >= 0.82f ? 0xffffe9bd : 0xffe79a34), s.getCentreX() + sh * 0.7f, s.getCentreY(), true));
            else
                g.setColour (Colour (0xff33291a));
            g.fillRoundedRectangle (s, led ? 1.0f : 3.0f);
        }
}

void LevelMeter::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    using juce::Colour;
    const auto style = currentTheme();
    if (std::exchange (lampStyle, style) != style) lampsOn = lampsOff = {};
    auto r = getLocalBounds().toFloat();
    if (style == DeskStyle::British || style == DeskStyle::ClassA)
        drawKept (g, lampsOff, getLocalBounds(), true, [&] (juce::Graphics& k) { paintLamps (k, r.reduced (9.0f), false); });
    else
        g.fillAll (Colour (style == DeskStyle::Digital ? 0xff15181b : 0xff0b0b0b));
    const auto clip = Colour (0xffff5a4a);

    if (style == DeskStyle::Digital)
    {
        const auto top = r.removeFromTop ((float) topSpace);
        const auto text = maxPeak < -99.0f ? juce::String ("-inf") : juce::String (maxPeak, 1);
        if (std::exchange (peakText, text) != text) peakPicture = {};
        drawKept (g, peakPicture, top.toNearestInt(), true, [&] (juce::Graphics& k)
        {
            k.fillAll (Colour (0xff15181b));
            k.setColour (maxPeak > 0.0f ? clip : juce::Colours::white);
            k.setFont (uiFont (13.4f));
            crispText (k, text, top, juce::Justification::centredTop);
        });
    }
    else
        r = r.reduced (9.0f);

    const float gap = style == DeskStyle::Digital ? 3.0f : 4.0f;
    if (style == DeskStyle::Digital) r = r.withSizeKeepingCentre (25.0f, r.getHeight());
    const float w = (r.getWidth() - gap) * 0.5f, h = r.getHeight();
    auto pos = [] (float db) { return juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f); };

    for (int c = 0; c < 2; ++c)
    {
        const auto bar = juce::Rectangle<float> (r.getX() + (float) c * (w + gap), r.getY(), w, h);
        const float v = pos (level[c]);
        const bool over = hold[c] > 0.0f;
        if (style == DeskStyle::British || style == DeskStyle::ClassA)
        {
            // the pictures of all lamps off and on, cut in the gap above the last lit one
            const bool led = style == DeskStyle::British;                     // LED ladder / round-cornered lamps
            const int n = led ? 40 : 22, lit = (int) std::ceil (v * (float) n);
            const float sg = led ? 2.4f : 4.0f, sh = (h - sg * (float) (n - 1)) / (float) n;
            {
                juce::Graphics::ScopedSaveState state (g);
                const int cut = juce::roundToInt (bar.getBottom() - (float) lit * (sh + sg) + sg * 0.5f);
                g.reduceClipRegion (juce::Rectangle<int>::leftTopRightBottom (c == 0 ? 0 : juce::roundToInt (bar.getX() - gap * 0.5f), lit > 0 ? cut : getHeight(),
                                                                              c == 0 ? juce::roundToInt (bar.getRight() + gap * 0.5f) : getWidth(), getHeight()));
                drawKept (g, lampsOn, getLocalBounds(), true, [&] (juce::Graphics& k) { paintLamps (k, r, true); });
            }
            if (over)
            {
                g.setColour (clip);
                g.fillRoundedRectangle (bar.withHeight (sh), led ? 1.0f : 3.0f);
            }
        }
        else if (style == DeskStyle::Abbey)                                  // light columns behind cream glass
        {
            g.setColour (Colour (0xff2b271d));
            g.fillRoundedRectangle (bar, 1.5f);
            g.setGradientFill (juce::ColourGradient (Colour (0xfffff6d8), 0, bar.getBottom() - h * v, Colour (0xffecc877), 0, bar.getBottom(), false));
            g.fillRoundedRectangle (bar.withTop (bar.getBottom() - h * v), 1.5f);
            if (over) { g.setColour (clip); g.fillRoundedRectangle (bar.withHeight (h / 24.0f), 1.5f); }
            g.setColour (Colour (0xff0b0b0b).withAlpha (0.7f));
            for (int i = 1; i < 24; ++i)
            {
                const float t = i % 3 ? 0.6f : 1.4f;
                g.fillRect (bar.getX(), bar.getY() + h * (float) i / 24.0f - t * 0.5f, w, t);
            }
        }
        else
        {
            g.setColour (Colour (0xff0c0e10));
            g.fillRect (bar);
            if (barFill.isNull())
            {
                barFill = juce::Image (juce::Image::RGB, 1, 256, false);
                juce::Graphics k (barFill);
                k.setGradientFill (juce::ColourGradient (Colour (0xfff1d56b), 0, 0, Colour (0xff5fb98f), 0, 256, false));
                k.fillAll();
            }
            if (v > 0.0f) g.drawImage (barFill, bar.withTop (bar.getBottom() - h * v));
            if (hold[c] > -48.0f)
            {
                g.setColour (over ? clip : Colour (0xffe9eef0));
                g.fillRect (bar.getX(), juce::jmin (bar.getBottom() - h * pos (hold[c]), bar.getBottom() - 1.6f), w, 1.6f);
            }
        }
    }
}

// ------------------------------------------------------------------ VuMeter
namespace
{
    // -24 dBFS .. 0 dBFS, the needle moves in proportion to the level itself (not to its dB value)
    float vuPosition (float gain) noexcept { return juce::jlimit (0.0f, 1.0f, (gain - 0.0631f) / (1.0f - 0.0631f)); }
}

VuMeter::VuMeter() { setTooltip ("Console output level, after Drive and Trim (peak, dBFS)"); }

void VuMeter::push (float l, float r)
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = (float) juce::jlimit (0.0, 0.1, now - lastTime);
    lastTime = now;
    const float rise = 1.0f - std::exp (-dt / 0.025f), fall = std::pow (10.0f, -26.5f * dt / 20.0f);
    const float in[2] { l, r };
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float x = juce::jmin (1.0f, in[c]);
        level[c] = x > level[c] ? level[c] + (x - level[c]) * rise : juce::jmax (x, level[c] * fall);
        const int v = juce::roundToInt (vuPosition (level[c]) * 300.0f);
        if (v != shown[c]) { shown[c] = v; changed = true; }
    }
    if (changed) repaint();
}

void VuMeter::paintDial (juce::Graphics& g)
{
    using juce::Colour;
    const auto style = currentTheme();
    const auto face = Colour (style == DeskStyle::ClassA ? 0xfff3dca6 : style == DeskStyle::Abbey ? 0xffebebe8 : 0xffe6e1d0);
    const auto ink = Colour (0xff25221c), red = Colour (0xffb5362b);
    const float gap = 4.0f, w = ((float) getWidth() - gap) * 0.5f, h = (float) getHeight();

    for (int c = 0; c < 2; ++c)
    {
        const auto r = juce::Rectangle<float> ((float) c * (w + gap), 0.0f, w, h);
        g.setColour (Colour (0xff0b0b0b));
        g.fillRoundedRectangle (r, 3.0f);
        const auto in = r.reduced (1.5f);
        // a small lamp behind the scale: hot in the middle, amber towards the corners
        const auto glow = style == DeskStyle::ClassA ? Colour (0xffffe39a) : style == DeskStyle::Abbey ? Colour (0xfffff3cf) : Colour (0xffffeab0);
        const auto rim = style == DeskStyle::ClassA ? Colour (0xffa8641c) : style == DeskStyle::Abbey ? Colour (0xffa98a55) : Colour (0xffab7a34);
        juce::ColourGradient lamp (glow.brighter (0.35f), 0.0f, 0.0f, rim, 1.0f, 0.0f, true);
        lamp.addColour (0.30, glow);
        lamp.addColour (0.62, face.interpolatedWith (glow, 0.35f).interpolatedWith (rim, 0.18f));
        juce::FillType light (lamp);
        light.transform = juce::AffineTransform::scale (in.getWidth() * 0.60f, in.getHeight() * 1.12f).translated (in.getCentreX(), in.getBottom() - in.getHeight() * 0.26f);
        g.setFillType (light);
        g.fillRoundedRectangle (in, 2.0f);
        // the frame shades the glass, the lamp shines onto the frame below
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.34f), 0, in.getY(), juce::Colours::transparentBlack, 0, in.getY() + 6.0f, false));
        g.fillRoundedRectangle (in, 2.0f);
        g.setColour (glow.withAlpha (0.55f));
        g.fillRect (in.getX() + in.getWidth() * 0.2f, r.getBottom() - 1.4f, in.getWidth() * 0.6f, 0.8f);

        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (in.toNearestInt());
        const float radius = h * 1.9f;
        const juce::Point<float> pivot (r.getCentreX(), r.getY() + 12.5f + radius);
        const float swing = std::asin (juce::jmin (0.95f, (w * 0.5f - 12.0f) / radius));
        auto at = [&] (float p, float rad) { return pivot.getPointOnCircumference (rad, (2.0f * p - 1.0f) * swing); };
        auto dB = [] (float v) { return vuPosition (std::pow (10.0f, v / 20.0f)); };

        juce::Path scale, hot;
        scale.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, -swing, (2.0f * dB (-3.0f) - 1.0f) * swing, true);
        hot.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, (2.0f * dB (-3.0f) - 1.0f) * swing, swing, true);
        g.setColour (ink); g.strokePath (scale, juce::PathStrokeType (0.9f));
        g.setColour (red); g.strokePath (hot, juce::PathStrokeType (2.0f));

        g.setFont (uiFont (7.6f, true));
        for (int v : { -24, -12, -8, -6, -5, -4, -3, -2, -1, 0 })
        {
            const float p = dB ((float) v);
            g.setColour (v >= -3 ? red : ink);
            g.drawLine ({ at (p, radius), at (p, radius + 2.6f) }, 0.8f);
            if (v == -5 || v == -4 || v == -2 || v == -1 || v == -10) continue;   // tick only
            const auto t = at (p, radius + 6.6f);
            crispText (g, juce::String (-v), juce::Rectangle<float> (t.x - 9.0f, t.y - 4.5f, 18.0f, 9.0f), juce::Justification::centred);
        }
    }
}

void VuMeter::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    using juce::Colour;
    if (std::exchange (dialStyle, currentTheme()) != currentTheme()) dial = {};
    drawKept (g, dial, getLocalBounds(), false, [this] (juce::Graphics& k) { paintDial (k); });

    const float gap = 4.0f, w = ((float) getWidth() - gap) * 0.5f, h = (float) getHeight();
    for (int c = 0; c < 2; ++c)
    {
        const auto r = juce::Rectangle<float> ((float) c * (w + gap), 0.0f, w, h);
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (r.reduced (1.5f).toNearestInt());
        const float radius = h * 1.9f;
        const juce::Point<float> pivot (r.getCentreX(), r.getY() + 12.5f + radius);
        const float swing = std::asin (juce::jmin (0.95f, (w * 0.5f - 12.0f) / radius));
        auto at = [&] (float p, float rad) { return pivot.getPointOnCircumference (rad, (2.0f * p - 1.0f) * swing); };

        const float p = vuPosition (level[c]);
        g.setColour (Colour (0x30000000));
        g.drawLine ({ at (p, radius * 0.5f).translated (1.2f, 0.8f), at (p, radius + 1.5f).translated (1.2f, 0.8f) }, 1.4f);
        g.setColour (Colour (0xff100e0b));
        g.drawLine ({ at (p, radius * 0.5f), at (p, radius + 1.5f) }, 1.3f);
    }
}

// ------------------------------------------------------------------ ShapeSelector
namespace
{
    const char* shapeName (FilterType t)
    {
        static const char* names[] = { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass", "Tilt Shelf" };
        return names[(int) t];
    }
}

ShapeSelector::ShapeSelector() { setTooltip ("Filter shape"); }

void ShapeSelector::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    drawKey (g, getLocalBounds().toFloat(), shapeName (shape), false, true, isMouseOver(), false, true);
}

void ShapeSelector::mouseDown (const juce::MouseEvent&)
{
    juce::PopupMenu m;
    for (int i = 0; i < kNumTypes; ++i)
    {
        juce::Image img (juce::Image::ARGB, 56, 32, true);
        {
            juce::Graphics g (img);
            drawFilterShapeIcon (g, { 6.0f, 8.0f, 44.0f, 16.0f }, (FilterType) i, i == (int) shape ? accent : Colours::popupText, 3.0f);
        }
        auto d = std::make_unique<juce::DrawableImage>();
        d->setImage (img);
        juce::PopupMenu::Item item (shapeName ((FilterType) i));
        item.setID (i + 1);
        item.setTicked (i == (int) shape);
        item.setImage (std::move (d));
        m.addItem (std::move (item));
    }

    juce::Component::SafePointer<ShapeSelector> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                     [safe] (int r)
                     {
                         if (safe == nullptr || r <= 0) return;
                         safe->setShape ((FilterType) (r - 1));
                         if (safe->onChange) safe->onChange ((FilterType) (r - 1));
                     });
}

// ------------------------------------------------------------------ SegmentedControl
// ------------------------------------------------------------------ BarSlider, ThresholdSlider, SideTab
BarSlider::BarSlider()
{
    setSliderStyle (juce::Slider::LinearBar);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
}

void BarSlider::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    const float a = isEnabled() ? 1.0f : 0.4f;
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (0xff0f1215).withMultipliedAlpha (isEnabled() ? 1.0f : 0.6f));
    g.fillRoundedRectangle (r, 3.0f);
    const float w = (r.getWidth() - 2.0f) * (float) valueToProportionOfLength (getValue());
    if (w > 0.5f)
    {
        g.setColour (findColour (juce::Slider::rotarySliderFillColourId).withMultipliedSaturation (0.75f).withAlpha (0.6f * a));
        g.fillRoundedRectangle (r.reduced (1.0f).withWidth (w), 2.0f);
    }
    g.setColour (juce::Colours::white.withAlpha ((isMouseOverOrDragging() ? 0.35f : 0.16f) * a));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (a));
    g.setFont (uiFont (11.6f));
    crispText (g, getTextFromValue (getValue()), r, juce::Justification::centred);
}

ThresholdSlider::ThresholdSlider()
{
    setSliderStyle (juce::Slider::LinearBarVertical);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
}

void ThresholdSlider::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    const float a = isEnabled() ? 1.0f : 0.4f;
    const auto r = getLocalBounds().toFloat();
    const auto lane = r.withSizeKeepingCentre (8.0f, r.getHeight() - 10.0f);
    g.setColour (juce::Colour (0xff0f1215));
    g.fillRoundedRectangle (lane.expanded (1.0f), 3.0f);
    const float h = lane.getHeight() * (float) valueToProportionOfLength (juce::jlimit (getMinimum(), getMaximum(), (double) (fill ? (float) getValue() : level)));
    if (h > 0.5f)
    {
        if (fill) g.setColour (findColour (juce::Slider::rotarySliderFillColourId).withMultipliedAlpha (a));
        else g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8b04a), 0, lane.getY(), juce::Colour (0xff4f9a5a), 0, lane.getBottom(), false));
        g.fillRoundedRectangle (lane.withTop (lane.getBottom() - h), 2.0f);
    }
    const float y = lane.getBottom() - lane.getHeight() * (float) valueToProportionOfLength (getValue());
    if (isEnabled())
        drawKey (g, { r.getCentreX() - 11.0f, y - 6.0f, 22.0f, 12.0f }, {}, false, true, isMouseOverOrDragging(), false);
    else
    {
        g.setColour (Colours::text.withAlpha (a));
        g.fillRect (r.getCentreX() - 8.0f, y - 0.5f, 16.0f, 1.0f);
    }
}

void SideTab::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    applyThemeFor (*this);
    auto r = getLocalBounds().toFloat();
    drawKey (g, r, {}, inUse, isEnabled(), highlighted, down);
    const auto ink = (inUse ? Colours::keyInkOn : Colours::keyInk).withMultipliedAlpha (isEnabled() ? 1.0f : 0.45f);
    g.setColour (ink);
    const juce::Point<float> c (r.getCentreX() - 0.5f, r.getY() + 9.0f);
    const float d = open == left ? 1.0f : -1.0f;
    juce::Path chevrons;
    for (float x : { -2.2f, 2.0f })
    {
        chevrons.startNewSubPath (c.x + x - 1.6f * d, c.y - 3.4f);
        chevrons.lineTo (c.x + x + 1.6f * d, c.y);
        chevrons.lineTo (c.x + x - 1.6f * d, c.y + 3.4f);
    }
    g.strokePath (chevrons, juce::PathStrokeType (1.3f));
    const auto text = r.withTrimmedTop (15.0f);
    juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, text.getCentreX(), text.getCentreY()));
    g.setFont (uiFont (9.8f).withExtraKerningFactor (0.04f));
    g.drawText (getName(), text.withSizeKeepingCentre (text.getHeight(), text.getWidth()), juce::Justification::centred);
}

// ------------------------------------------------------------------ SegmentedControl
SegmentedControl::SegmentedControl (juce::StringArray i, juce::Array<juce::Colour> c)
    : items (std::move (i)), colours (std::move (c))
{
}

void SegmentedControl::setSelected (int index, bool notify)
{
    index = juce::jlimit (0, items.size() - 1, index);
    if (index == selected) return;
    selected = index;
    repaint();
    if (notify && onChange) onChange (selected);
}

juce::Rectangle<float> SegmentedControl::segmentBounds (int i, juce::Rectangle<float> r) const
{
    if (vertical)
        return r.withHeight (r.getHeight() / (float) items.size()).translated (0.0f, r.getHeight() * (float) i / (float) items.size());
    float total = 0.0f, before = 0.0f;
    for (int k = 0; k < items.size(); ++k)
    {
        const float w = k < weights.size() ? weights[k] : 1.0f;
        if (k < i) before += w;
        total += w;
    }
    const float wi = i < weights.size() ? weights[i] : 1.0f;
    return { r.getX() + r.getWidth() * before / total, r.getY(), r.getWidth() * wi / total, r.getHeight() };
}

int SegmentedControl::indexAt (juce::Point<float> p) const
{
    const auto r = getLocalBounds().toFloat();
    for (int i = 0; i < items.size(); ++i)
        if (segmentBounds (i, r).contains (vertical ? r.getCentreX() : p.x, vertical ? p.y : r.getCentreY()))
            return i;
    return items.isEmpty() ? -1 : items.size() - 1;
}

void SegmentedControl::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    const auto r = getLocalBounds().toFloat();
    for (int i = 0; i < items.size(); ++i)
        drawKey (g, segmentBounds (i, r), items[i], i == selected, true, i == hover, false);
}

void SegmentedControl::mouseDown (const juce::MouseEvent& e)
{
    const int i = indexAt (e.position);
    if (i >= 0)
    {
        if (i != selected) setSelected (i, true);
        else if (onChange) onChange (i);
    }
}

void SegmentedControl::mouseMove (const juce::MouseEvent& e)
{
    const int i = indexAt (e.position);
    if (i != hover) { hover = i; repaint(); }
}

void SegmentedControl::mouseExit (const juce::MouseEvent&)
{
    hover = -1;
    repaint();
}
} // namespace sq
