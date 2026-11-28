#include <map>
#include "LookAndFeel.h"

namespace sq
{
juce::Colour bandColour (int band)
{
    static const juce::uint32 palette[] = {
        0xffff5a66, 0xffffb45a, 0xff7fd08a, 0xff6fb4ff, 0xffd08cff, 0xff4fd8c8,
        0xffffe066, 0xffff8f5a, 0xff9aa8ff, 0xffff7fb0, 0xffb8e36b, 0xff5ad1ff
    };
    const auto c = juce::Colour (palette[band % 12]);
    return band >= 12 ? c.withRotatedHue (0.04f).brighter (0.1f) : c;
}

juce::Font uiFont (float height, bool bold)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

static void drawPaintedSteel (juce::Graphics&, juce::Rectangle<float>, juce::Colour, float);
bool isAnalogTheme() noexcept;

void drawBrushedMetal (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base, float corner)
{
    if (isAnalogTheme()) { drawPaintedSteel (g, r, base, corner); return; }
    juce::Graphics::ScopedSaveState s (g);
    juce::Path clip;
    clip.addRoundedRectangle (r, corner);
    g.reduceClipRegion (clip);

    g.setGradientFill (juce::ColourGradient (base.brighter (0.18f), 0, r.getY(), base.darker (0.35f), 0, r.getBottom(), false));
    g.fillRect (r);

    // brushed grain
    juce::Random rng (1234);
    for (float y = r.getY(); y < r.getBottom(); y += 1.0f)
    {
        const float a = rng.nextFloat() * 0.035f;
        g.setColour ((rng.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (a));
        g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
    }

    // top highlight / bottom shadow (bevel)
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine ((int) r.getY(), r.getX(), r.getRight());
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawHorizontalLine ((int) r.getBottom() - 1, r.getX(), r.getRight());
}

void drawScrew (juce::Graphics& g, juce::Point<float> c, float r)
{
    if (isAnalogTheme())
    {
        const bool slotted = currentTheme() != DeskStyle::SSL;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (c.x - r - 0.8f, c.y - r - 0.3f, (r + 0.8f) * 2.0f, (r + 0.8f) * 2.0f);   // countersink shadow
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb9bcc0), c.x - r, c.y - r, juce::Colour (0xff3b3e42), c.x + r, c.y + r, false));
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        if (slotted)
            g.drawLine (c.x - r * 0.7f, c.y + r * 0.25f, c.x + r * 0.7f, c.y - r * 0.25f, 1.1f);
        else
        {
            g.drawLine (c.x - r * 0.6f, c.y, c.x + r * 0.6f, c.y, 0.9f);
            g.drawLine (c.x, c.y - r * 0.6f, c.x, c.y + r * 0.6f, 0.9f);
        }
        return;
    }
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff8c8380), c.x - r, c.y - r, juce::Colour (0xff2a2524), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 0.8f);
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.drawLine (c.x - r * 0.65f, c.y + r * 0.3f, c.x + r * 0.65f, c.y - r * 0.3f, 1.1f);
}


static DeskStyle gTheme = DeskStyle::Digital;
DeskStyle currentTheme() noexcept { return gTheme; }
bool isAnalogTheme() noexcept { return gTheme == DeskStyle::SSL || gTheme == DeskStyle::Neve || gTheme == DeskStyle::EMI; }

// hammertone / enamel mottling: smooth tileable blotches + fine grain (made once per kind)
static const juce::Image& mottleTile (int cells, float strength, int seed)
{
    static std::map<int, juce::Image> cache;
    const int key = cells * 1000 + seed;
    auto it = cache.find (key);
    if (it != cache.end()) return it->second;
    const int N = 128;
    std::vector<float> grid ((size_t) (cells * cells));
    juce::Random rng (seed);
    for (auto& v : grid) v = rng.nextFloat() * 2.0f - 1.0f;
    juce::Image im (juce::Image::ARGB, N, N, true);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
        {
            const float gx = (float) x * cells / N, gy = (float) y * cells / N;
            const int x0 = (int) gx, y0 = (int) gy, x1 = (x0 + 1) % cells, y1 = (y0 + 1) % cells;
            float fx = gx - x0, fy = gy - y0;
            fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
            auto G = [&] (int a, int b) { return grid[(size_t) (b * cells + a)]; };
            float v = (G (x0, y0) * (1 - fx) + G (x1, y0) * fx) * (1 - fy) + (G (x0, y1) * (1 - fx) + G (x1, y1) * fx) * fy;
            v += (rng.nextFloat() - 0.5f) * 0.6f;   // fine grain
            const auto a = (juce::uint8) juce::jlimit (0, 255, (int) (std::abs (v) * strength * 255.0f));
            im.setPixelAt (x, y, (v < 0 ? juce::Colours::black : juce::Colours::white).withAlpha (a));
        }
    return cache.emplace (key, im).first->second;
}

// fine powder-coat speckle, tiled (made once)
static const juce::Image& speckleTile()
{
    static juce::Image img = []
    {
        juce::Image im (juce::Image::ARGB, 128, 128, true);
        juce::Random rng (77);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x)
            {
                const float v = rng.nextFloat();
                const juce::uint8 a = (juce::uint8) (v < 0.5f ? 10 + rng.nextInt (14) : 6 + rng.nextInt (10));
                im.setPixelAt (x, y, (v < 0.5f ? juce::Colours::black : juce::Colours::white).withAlpha (a));
            }
        return im;
    }();
    return img;
}

// matte painted steel (British E): flat paint, speckle, sharp machined bevel
static void drawPaintedSteel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base, float corner)
{
    juce::Graphics::ScopedSaveState s (g);
    juce::Path clip;
    clip.addRoundedRectangle (r, corner);
    g.reduceClipRegion (clip);
    g.setGradientFill (juce::ColourGradient (base.brighter (0.06f), 0, r.getY(), base.darker (0.12f), 0, r.getBottom(), false));
    g.fillRect (r);
    if (gTheme == DeskStyle::Neve)      g.setTiledImageFill (mottleTile (8, 0.16f, 31), 0, 0, 1.0f);   // hammertone paint
    else if (gTheme == DeskStyle::EMI)  g.setTiledImageFill (mottleTile (4, 0.07f, 53), 0, 0, 1.0f);   // aged enamel
    else                                g.setTiledImageFill (speckleTile(), 0, 0, 1.0f);              // powder coat
    g.fillRect (r);
    if (gTheme != DeskStyle::SSL)
    {
        g.setTiledImageFill (speckleTile(), 0, 0, 0.6f);
        g.fillRect (r);
    }
    // soft light falloff from the top-left (studio light on a sloped desk)
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.035f), r.getX(), r.getY(),
                                             juce::Colours::transparentBlack, r.getX() + r.getWidth() * 0.6f, r.getBottom(), false));
    g.fillRect (r);
    // machined edge: bright chamfer top/left, dark bottom/right
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawHorizontalLine ((int) r.getY(), r.getX(), r.getRight());
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX(), r.getRight());
    g.drawVerticalLine ((int) r.getX(), r.getY(), r.getBottom());
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawHorizontalLine ((int) r.getBottom() - 1, r.getX(), r.getRight());
    g.drawVerticalLine ((int) r.getRight() - 1, r.getY(), r.getBottom());
    g.setColour (juce::Colours::black.withAlpha (0.3f));
    g.drawHorizontalLine ((int) r.getBottom() - 2, r.getX(), r.getRight());
}

void drawBezel (juce::Graphics& g, juce::Rectangle<float> r)
{
    // cut-out in the panel: dark inner shadow on top/left, catch-light on bottom/right
    for (int i = 0; i < 6; ++i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.42f - 0.065f * (float) i));
        g.drawHorizontalLine ((int) r.getY() + i, r.getX(), r.getRight());
        g.drawVerticalLine ((int) r.getX() + i, r.getY(), r.getBottom());
    }
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.drawHorizontalLine ((int) r.getBottom() - 2, r.getX(), r.getRight());
    g.drawVerticalLine ((int) r.getRight() - 2, r.getY(), r.getBottom());
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawHorizontalLine ((int) r.getBottom() - 1, r.getX(), r.getRight());
    g.drawVerticalLine ((int) r.getRight() - 1, r.getY(), r.getBottom());
}

void drawGroove (juce::Graphics& g, float x0, float x1, float y)
{
    g.setColour (juce::Colours::black.withAlpha (0.65f));
    g.drawHorizontalLine ((int) y, x0, x1);
    g.setColour (juce::Colours::white.withAlpha (0.09f));
    g.drawHorizontalLine ((int) y + 1, x0, x1);
}

void applyTheme (DeskStyle s)
{
    struct P { juce::uint32 bg, bar, panel, panelL, outl, text, dim, acc, accD, lamp, mL, mD, metal, pT, pB, pop; };
    static const P pal[] = {
        // British E: anthracite, matte, cool grey text, blue accents, green lamps
        { 0xff111214, 0xff1b1d20, 0xff212327, 0xff2d3035, 0xff3d4147, 0xffe8ebee, 0xff8c939a, 0xff4a90d9, 0xff23507f, 0xff52d66e,
          0xff34373c, 0xff121315, 0xff26292d, 0xff1a1c1f, 0xff060707, 0xf4181a1d },
        // Class A 73: blue-grey painted steel, red accents
        { 0xff161d25, 0xff222c37, 0xff28333e, 0xff354350, 0xff50606e, 0xffedf1f4, 0xff98a6b2, 0xffd23f39, 0xff7c201c, 0xffff5242,
          0xff3d4b58, 0xff141b22, 0xff2f3b48, 0xff1d2631, 0xff070a0e, 0xf41c2530 },
        // Abbey 12345: grey-green / beige, black bakelite, amber lamps
        { 0xff191c17, 0xff272c24, 0xff2d3329, 0xff3b4336, 0xff58614d, 0xfff1ebd8, 0xffa9a58f, 0xffe2a93b, 0xff7f5b18, 0xffffb547,
          0xff47503f, 0xff161913, 0xff3a4133, 0xff20251c, 0xff080906, 0xf4232820 },
        // Tape (unused) -> digital
        { 0xff0d0809, 0xff1b1314, 0xff1f1617, 0xff2e2224, 0xff45302f, 0xfff1e5d4, 0xffa48f86, 0xffe23a4b, 0xff8e1c2a, 0xffff4a4a,
          0xff3a2e2d, 0xff171112, 0xff2a1e1f, 0xff1e1315, 0xff070404, 0xf41a1213 },
        // Digital: crimson
        { 0xff0d0809, 0xff1b1314, 0xff1f1617, 0xff2e2224, 0xff45302f, 0xfff1e5d4, 0xffa48f86, 0xffe23a4b, 0xff8e1c2a, 0xffff4a4a,
          0xff3a2e2d, 0xff171112, 0xff2a1e1f, 0xff1e1315, 0xff070404, 0xf41a1213 } };
    gTheme = s;
    const auto& p = pal[juce::jlimit (0, 4, (int) s)];
    using C = juce::Colour;
    Colours::background = C (p.bg);   Colours::bar = C (p.bar);      Colours::panel = C (p.panel);
    Colours::panelLight = C (p.panelL); Colours::outline = C (p.outl); Colours::text = C (p.text);
    Colours::textDim = C (p.dim);     Colours::accent = C (p.acc);   Colours::accentDark = C (p.accD);
    Colours::lamp = C (p.lamp);       Colours::metalLight = C (p.mL); Colours::metalDark = C (p.mD);
    Colours::metal = C (p.metal);     Colours::plotTop = C (p.pT);   Colours::plotBottom = C (p.pB);
    Colours::popup = C (p.pop);
}

void applyThemeFor (juce::Component& c)
{
    if (auto* l = dynamic_cast<StructQLookAndFeel*> (&c.getLookAndFeel()))
        applyTheme (l->getDeskStyle());
}

StructQLookAndFeel::StructQLookAndFeel()
{
    applyColours();
}

void StructQLookAndFeel::applyColours()
{
    using namespace juce;
    setColour (ResizableWindow::backgroundColourId, Colours::background);

    setColour (Slider::rotarySliderFillColourId, Colours::accent);
    setColour (Slider::rotarySliderOutlineColourId, Colours::panelLight);
    setColour (Slider::textBoxTextColourId, Colours::text);
    setColour (Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, Colours::accent.withAlpha (0.4f));

    setColour (Label::textColourId, Colours::textDim);
    setColour (Label::textWhenEditingColourId, Colours::text);
    setColour (Label::backgroundWhenEditingColourId, Colours::panelLight);
    setColour (Label::outlineWhenEditingColourId, Colours::accent);

    setColour (ComboBox::backgroundColourId, Colours::background.brighter (0.06f));
    setColour (ComboBox::outlineColourId, Colours::outline);
    setColour (ComboBox::textColourId, Colours::text);
    setColour (ComboBox::arrowColourId, Colours::accent);
    setColour (ComboBox::focusedOutlineColourId, Colours::accent.withAlpha (0.6f));

    setColour (PopupMenu::backgroundColourId, Colours::popup);
    setColour (PopupMenu::textColourId, Colours::text);
    setColour (PopupMenu::headerTextColourId, Colours::textDim);
    setColour (PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.35f));
    setColour (PopupMenu::highlightedTextColourId, juce::Colours::white);

    setColour (TextButton::buttonColourId, Colours::panel);
    setColour (TextButton::buttonOnColourId, Colours::lamp);
    setColour (TextButton::textColourOffId, Colours::textDim);
    setColour (TextButton::textColourOnId, Colours::text);

    setColour (TextEditor::backgroundColourId, Colours::panelLight);
    setColour (TextEditor::textColourId, Colours::text);
    setColour (TextEditor::highlightColourId, Colours::accent.withAlpha (0.4f));
    setColour (CaretComponent::caretColourId, Colours::accent);
    setColour (TooltipWindow::backgroundColourId, Colours::popup);
    setColour (TooltipWindow::textColourId, Colours::text);
    setColour (TooltipWindow::outlineColourId, Colours::outline);
}

// ------------------------------------------------------------------ knobs
void StructQLookAndFeel::drawScale (juce::Graphics& g, float cx, float cy, float r, float start, float end, int ticks, juce::Colour c)
{
    g.setColour (c);
    for (int i = 0; i < ticks; ++i)
    {
        const float a = start + (end - start) * (float) i / (float) (ticks - 1);
        const bool major = i == 0 || i == ticks - 1 || i == ticks / 2;
        const float r1 = r - (major ? 3.5f : 2.2f);
        g.drawLine (cx + std::sin (a) * r1, cy - std::cos (a) * r1, cx + std::sin (a) * r, cy - std::cos (a) * r, major ? 1.2f : 0.8f);
    }
}

void StructQLookAndFeel::knobSSL (juce::Graphics& g, float cx, float cy, float r, float angle, juce::Colour cap, bool)
{
    using namespace juce;
    // dark plastic body
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (cx - r, cy - r + 1.8f, r * 2.0f, r * 2.0f);
    g.setGradientFill (ColourGradient (Colour (0xff55555b), cx, cy - r, Colour (0xff1c1c20), cx, cy + r, false));
    g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawEllipse (cx - r + 0.5f, cy - r + 0.5f, r * 2.0f - 1.0f, r * 2.0f - 1.0f, 0.8f);

    // coloured cap
    const float cr = r * 0.62f;
    g.setGradientFill (ColourGradient (cap.brighter (0.45f), cx - cr * 0.4f, cy - cr, cap.darker (0.45f), cx + cr * 0.3f, cy + cr, false));
    g.fillEllipse (cx - cr, cy - cr, cr * 2.0f, cr * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.drawEllipse (cx - cr, cy - cr, cr * 2.0f, cr * 2.0f, 0.8f);

    // white pointer line
    g.setColour (Colour (0xfff7f2ea));
    g.drawLine (cx + std::sin (angle) * r * 0.2f, cy - std::cos (angle) * r * 0.2f,
                cx + std::sin (angle) * r * 0.95f, cy - std::cos (angle) * r * 0.95f, jmax (1.4f, r * 0.11f));
}

void StructQLookAndFeel::knobNeve (juce::Graphics& g, float cx, float cy, float r, float angle, juce::Colour cap, bool)
{
    using namespace juce;
    // knurled grey-blue skirt
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (cx - r, cy - r + 1.8f, r * 2.0f, r * 2.0f);
    g.setGradientFill (ColourGradient (Colour (0xff7d8590), cx, cy - r, Colour (0xff353a42), cx, cy + r, false));
    g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    const int knurls = 28;
    for (int i = 0; i < knurls; ++i)
    {
        const float a = MathConstants<float>::twoPi * (float) i / (float) knurls;
        g.drawLine (cx + std::sin (a) * r * 0.82f, cy - std::cos (a) * r * 0.82f, cx + std::sin (a) * r, cy - std::cos (a) * r, 0.8f);
    }

    // burgundy/red centre cap
    const float cr = r * 0.58f;
    const auto red = cap.interpolatedWith (Colour (0xffb3202c), 0.6f);
    g.setGradientFill (ColourGradient (red.brighter (0.4f), cx, cy - cr, red.darker (0.5f), cx, cy + cr, false));
    g.fillEllipse (cx - cr, cy - cr, cr * 2.0f, cr * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawEllipse (cx - cr, cy - cr, cr * 2.0f, cr * 2.0f, 0.8f);

    // pointer on skirt
    g.setColour (Colour (0xfff4efe6));
    g.drawLine (cx + std::sin (angle) * r * 0.58f, cy - std::cos (angle) * r * 0.58f,
                cx + std::sin (angle) * r * 0.98f, cy - std::cos (angle) * r * 0.98f, jmax (1.5f, r * 0.12f));
}

void StructQLookAndFeel::knobEMI (juce::Graphics& g, float cx, float cy, float r, float angle, juce::Colour, bool)
{
    using namespace juce;
    // grey machined dial plate behind the bakelite knob (keeps it readable on dark panels)
    g.setGradientFill (ColourGradient (Colour (0xff8a8784), cx, cy - r, Colour (0xff4a4746), cx, cy + r, false));
    g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 0.8f);

    // black bakelite chicken-head pointer knob
    const float br = r * 0.62f;
    Path head;
    head.addEllipse (-br, -br, br * 2.0f, br * 2.0f);
    Path pointer;
    pointer.startNewSubPath (-br * 0.55f, -br * 0.2f);
    pointer.quadraticTo (-br * 0.25f, -r * 0.98f, 0.0f, -r);
    pointer.quadraticTo (br * 0.25f, -r * 0.98f, br * 0.55f, -br * 0.2f);
    pointer.closeSubPath();
    pointer.addEllipse (-br * 0.5f, br * 0.25f, br, br * 0.7f); // tail
    head.addPath (pointer);

    const auto t = AffineTransform::rotation (angle).translated (cx, cy);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillPath (head, t.translated (0.0f, 2.0f));
    g.setGradientFill (ColourGradient (Colour (0xff3a3333), cx - r * 0.5f, cy - r, Colour (0xff050404), cx + r * 0.5f, cy + r, false));
    g.fillPath (head, t);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.strokePath (head, PathStrokeType (0.8f), t);

    // cream index line
    g.setColour (Colour (0xffeee2c6));
    g.drawLine (cx + std::sin (angle) * r * 0.15f, cy - std::cos (angle) * r * 0.15f,
                cx + std::sin (angle) * r * 0.9f, cy - std::cos (angle) * r * 0.9f, jmax (1.3f, r * 0.09f));
}

void StructQLookAndFeel::knobTape (juce::Graphics& g, float cx, float cy, float r, float angle, juce::Colour, bool)
{
    using namespace juce;
    // dark rim
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (cx - r, cy - r + 1.8f, r * 2.0f, r * 2.0f);
    g.setColour (Colour (0xff1b1a19));
    g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);

    // brushed aluminium face
    const float fr = r * 0.86f;
    g.setGradientFill (ColourGradient (Colour (0xffe6e2dc), cx - fr, cy - fr, Colour (0xff8b8680), cx + fr, cy + fr, false));
    g.fillEllipse (cx - fr, cy - fr, fr * 2.0f, fr * 2.0f);
    for (float rr = fr * 0.2f; rr < fr; rr += 1.1f)
    {
        g.setColour ((((int) (rr * 3.0f)) % 2 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha (0.05f));
        g.drawEllipse (cx - rr, cy - rr, rr * 2.0f, rr * 2.0f, 0.6f);
    }
    g.setColour (Colour (0xff2a2827));
    g.fillEllipse (cx - fr * 0.14f, cy - fr * 0.14f, fr * 0.28f, fr * 0.28f);

    // black index line
    g.setColour (Colour (0xff141212));
    g.drawLine (cx + std::sin (angle) * fr * 0.3f, cy - std::cos (angle) * fr * 0.3f,
                cx + std::sin (angle) * fr * 0.95f, cy - std::cos (angle) * fr * 0.95f, jmax (1.4f, r * 0.1f));
}

void StructQLookAndFeel::knobDigital (juce::Graphics& g, float cx, float cy, float radius, float angle,
                                      float startAngle, float endAngle, float fromAngle, juce::Colour cap, bool enabled)
{
    using namespace juce;
    const float ringR = radius - 1.5f;
    const float stroke = jlimit (1.5f, 3.0f, radius * 0.11f);

    Path track;
    track.addCentredArc (cx, cy, ringR, ringR, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.strokePath (track, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));

    Path val;
    val.addCentredArc (cx, cy, ringR, ringR, 0.0f, jmin (fromAngle, angle), jmax (fromAngle, angle), true);
    if (enabled)
    {
        g.setColour (cap.withAlpha (0.25f));
        g.strokePath (val, PathStrokeType (stroke * 2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour (enabled ? cap : Colours::textDim.withAlpha (0.35f));
    g.strokePath (val, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));

    const float bodyR = ringR - stroke * 2.2f;
    if (bodyR > 3.0f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (cx - bodyR, cy - bodyR + 1.5f, bodyR * 2.0f, bodyR * 2.0f);
        g.setGradientFill (ColourGradient (Colour (0xff3b2f30), cx, cy - bodyR, Colour (0xff1a1213), cx, cy + bodyR, false));
        g.fillEllipse (cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawEllipse (cx - bodyR + 0.5f, cy - bodyR + 0.5f, bodyR * 2.0f - 1.0f, bodyR * 2.0f - 1.0f, 1.0f);

        const float px = cx + std::sin (angle) * bodyR * 0.62f;
        const float py = cy - std::cos (angle) * bodyR * 0.62f;
        const float dot = jmax (1.6f, bodyR * 0.14f);
        g.setColour (enabled ? Colours::text : Colours::textDim);
        g.fillEllipse (px - dot, py - dot, dot * 2.0f, dot * 2.0f);
    }
}

void StructQLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float pos, float startAngle, float endAngle, juce::Slider& slider)
{
    applyTheme (style);
    using namespace juce;
    const auto bounds = Rectangle<int> (x, y, width, height).toFloat().reduced (1.5f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float cx = bounds.getCentreX(), cy = bounds.getCentreY();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const bool enabled = slider.isEnabled();
    const Colour cap = slider.findColour (Slider::rotarySliderFillColourId);

    float fromAngle = startAngle;
    if (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0)
        fromAngle = startAngle + (float) slider.valueToProportionOfLength (0.0) * (endAngle - startAngle);

    if (style == DeskStyle::Digital)
    {
        knobDigital (g, cx, cy, radius, angle, startAngle, endAngle, fromAngle, cap, enabled);
        return;
    }

    // analog desk: scale ticks + thin value arc around the knob
    drawScale (g, cx, cy, radius, startAngle, endAngle, 11, Colours::textDim.withAlpha (enabled ? 0.55f : 0.25f));
    if (enabled)
    {
        Path val;
        const float ar = radius - 4.6f;
        val.addCentredArc (cx, cy, ar, ar, 0.0f, jmin (fromAngle, angle), jmax (fromAngle, angle), true);
        g.setColour (cap.withAlpha (0.9f));
        g.strokePath (val, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const float kr = radius - 6.5f;
    if (kr > 3.0f)
    {
        switch (style)
        {
            case DeskStyle::SSL:  knobSSL  (g, cx, cy, kr, angle, cap, enabled); break;
            case DeskStyle::Neve: knobNeve (g, cx, cy, kr, angle, cap, enabled); break;
            case DeskStyle::EMI:  knobEMI  (g, cx, cy, kr, angle, cap, enabled); break;
            case DeskStyle::Tape: knobTape (g, cx, cy, kr, angle, cap, enabled); break;
            case DeskStyle::Digital: break;
        }
    }

    if (! enabled)
    {
        g.setColour (Colours::background.withAlpha (0.5f));
        g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    }
}

// ------------------------------------------------------------------ buttons (lamp style)
namespace
{
    bool hasLamp (juce::Button& b) { return b.getClickingTogglesState() || b.getToggleState(); }
}

void StructQLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                               bool highlighted, bool down)
{
    applyTheme (style);
    using namespace juce;
    auto r = button.getLocalBounds().toFloat().reduced (0.5f);

    if ((bool) button.getProperties().getWithDefault ("flat", false))
    {
        if (highlighted || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.12f : 0.07f));
            g.fillRoundedRectangle (r.reduced (0.0f, 2.0f), 3.0f);
        }
        return;
    }

    // engraved inset + raised cap
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (r, 4.0f);
    auto cap = r.reduced (1.2f).withTrimmedBottom (down ? 0.0f : 0.8f).translated (0.0f, down ? 0.8f : 0.0f);
    g.setGradientFill (ColourGradient (Colour (highlighted ? 0xff3b2c2d : 0xff322526), 0, cap.getY(),
                                       Colour (0xff1a1213), 0, cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 3.5f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine ((int) cap.getY() + 1, cap.getX() + 3.0f, cap.getRight() - 3.0f);

    if (hasLamp (button))
    {
        const auto lampC = button.findColour (TextButton::buttonOnColourId);
        const float lr = 3.2f;
        const Point<float> c (cap.getX() + 9.0f, cap.getCentreY());
        if (button.getToggleState())
        {
            g.setColour (lampC.withAlpha (0.35f));
            g.fillEllipse (c.x - lr * 2.2f, c.y - lr * 2.2f, lr * 4.4f, lr * 4.4f);
            g.setGradientFill (ColourGradient (lampC.brighter (0.6f), c.x, c.y - lr, lampC, c.x, c.y + lr, false));
        }
        else
        {
            g.setColour (lampC.darker (0.85f).withAlpha (0.9f));
        }
        g.fillEllipse (c.x - lr, c.y - lr, lr * 2.0f, lr * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (c.x - lr, c.y - lr, lr * 2.0f, lr * 2.0f, 0.7f);
    }
}

void StructQLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool highlighted, bool)
{
    applyTheme (style);
    using namespace juce;
    Colour c = button.getToggleState() ? Colours::text : (highlighted ? Colours::text.withAlpha (0.9f) : Colours::textDim);
    if (! button.isEnabled()) c = c.withMultipliedAlpha (0.4f);
    if ((bool) button.getProperties().getWithDefault ("flat", false))
    {
        g.setColour (button.getToggleState() ? Colours::accent.brighter (0.2f)
                                             : (highlighted ? Colours::text : Colours::text.withAlpha (0.8f)));
        g.setFont (uiFont (11.5f, button.getToggleState()));
        g.drawText (button.getButtonText(), button.getLocalBounds(), Justification::centred, false);
        return;
    }
    g.setColour (c);
    g.setFont (uiFont (11.0f, true));
    auto area = button.getLocalBounds();
    if (hasLamp (button)) area.removeFromLeft (14);
    g.drawText (button.getButtonText().toUpperCase(), area, Justification::centred, false);
}

void StructQLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                       int, int, int, int, juce::ComboBox& box)
{
    applyTheme (style);
    using namespace juce;
    auto r = Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
    if ((bool) box.getProperties().getWithDefault ("flat", false))
    {
        // borderless "text" combo (slope, stereo mode, processing mode): highlight on hover only
        if (box.isMouseOver (true))
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillRoundedRectangle (r, 3.5f);
        }
        return;
    }
    g.setColour (box.findColour (ComboBox::backgroundColourId).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.5f));
    g.fillRoundedRectangle (r, 3.5f);
    // inset shadow
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawHorizontalLine (1, r.getX() + 2.0f, r.getRight() - 2.0f);
    g.setColour (box.hasKeyboardFocus (true) ? Colours::accent : box.findColour (ComboBox::outlineColourId));
    g.drawRoundedRectangle (r, 3.5f, 1.0f);

    const float ax = (float) width - 11.0f, ay = (float) height * 0.5f;
    Path tri;
    tri.addTriangle (ax - 3.5f, ay - 1.8f, ax + 3.5f, ay - 1.8f, ax, ay + 2.6f);
    g.setColour (box.findColour (ComboBox::arrowColourId).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.4f));
    g.fillPath (tri);
}

void StructQLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    if ((bool) box.getProperties().getWithDefault ("flat", false))
    {
        label.setBounds (2, 0, box.getWidth() - 4, box.getHeight());
        label.setJustificationType (juce::Justification::centred);
        label.setFont (uiFont (11.5f));
        return;
    }
    label.setBounds (6, 1, box.getWidth() - 22, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void StructQLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    applyTheme (style);
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (Colours::outline);
    g.drawRect (0, 0, width, height, 1);
}

juce::Label* StructQLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (uiFont (11.5f, true));
    l->setColour (juce::Label::textColourId, Colours::text);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return l;
}
} // namespace sq
