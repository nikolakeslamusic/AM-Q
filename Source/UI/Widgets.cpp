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
    g.setColour (over ? Colours::text : Colours::text.withAlpha (0.85f));
    g.setFont (uiFont (11.5f));
    g.drawText (getTextFromValue (getValue()), r.reduced (3.0f, 0.0f), justification, false);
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
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool over = isMouseOver();
    g.setColour (juce::Colours::white.withAlpha (over ? 0.08f : 0.045f));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (r, 5.0f, 1.0f);

    auto iconArea = r.removeFromLeft (34.0f).reduced (7.0f, r.getHeight() * 0.28f);
    drawFilterShapeIcon (g, iconArea, shape, accent, 1.7f);

    g.setColour (Colours::text);
    g.setFont (uiFont (12.0f, true));
    g.drawText (shapeName (shape), r.withTrimmedRight (16.0f), juce::Justification::centredLeft);

    const float ax = r.getRight() - 9.0f, ay = r.getCentreY();
    juce::Path chevron;
    chevron.startNewSubPath (ax - 3.5f, ay - 1.5f);
    chevron.lineTo (ax, ay + 2.0f);
    chevron.lineTo (ax + 3.5f, ay - 1.5f);
    g.setColour (Colours::textDim);
    g.strokePath (chevron, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void ShapeSelector::mouseDown (const juce::MouseEvent&)
{
    juce::PopupMenu m;
    for (int i = 0; i < kNumTypes; ++i)
    {
        juce::Image img (juce::Image::ARGB, 56, 32, true);
        {
            juce::Graphics g (img);
            drawFilterShapeIcon (g, { 6.0f, 8.0f, 44.0f, 16.0f }, (FilterType) i, i == (int) shape ? accent : Colours::text, 3.0f);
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
        if (segmentBounds (i, r).contains (p.x, r.getCentreY()))
            return i;
    return items.isEmpty() ? -1 : items.size() - 1;
}

void SegmentedControl::paint (juce::Graphics& g)
{
    applyThemeFor (*this);
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float rad = r.getHeight() * 0.5f;
    g.setColour (juce::Colours::black.withAlpha (0.30f));
    g.fillRoundedRectangle (r, rad);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (r, rad, 1.0f);

    for (int i = 0; i < items.size(); ++i)
    {
        auto seg = segmentBounds (i, r);
        const auto col = i < colours.size() ? colours[i] : Colours::accent;
        if (i == selected)
        {
            auto pill = seg.reduced (2.0f);
            g.setColour (col.withAlpha (0.22f));
            g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
            g.setColour (col.withAlpha (0.65f));
            g.drawRoundedRectangle (pill, pill.getHeight() * 0.5f, 1.0f);
        }
        else if (i == hover)
        {
            auto pill = seg.reduced (2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
        }

        g.setColour (i == selected ? col.brighter (0.4f) : (i == hover ? Colours::text : Colours::textDim));
        g.setFont (uiFont (11.5f, i == selected));
        g.drawText (items[i], seg, juce::Justification::centred, false);
    }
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
