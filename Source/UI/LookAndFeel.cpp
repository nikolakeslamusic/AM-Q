#include "LookAndFeel.h"

namespace sq
{
using juce::Colour;

juce::Colour bandColour (int band)
{
    static const juce::uint32 palette[] = {
        0xff78de51, 0xff4c8fdd, 0xffb43bdc, 0xffe1392e, 0xff5a35f0, 0xffccfd53, 0xff55b6f9, 0xff76fbb4,
        0xff7bb267, 0xff668db2, 0xff9c5eb2, 0xffb25955, 0xff6a53b9, 0xffacc25f, 0xff639fbf, 0xff6fc19d
    };
    const auto c = Colour (palette[band % 16]);
    return band >= 16 ? c.withRotatedHue (0.08f) : c;
}

juce::Font uiFont (float height, bool bold)
{
   #if JUCE_MAC
    static const juce::String face ("Avenir Next");
   #else
    static const juce::String face ("Arial");
   #endif
   #if JUCE_MAC
    const juce::String style (bold ? "Bold" : "Medium");
   #else
    const juce::String style (bold ? "Bold" : "Regular");
   #endif
    return juce::Font (juce::FontOptions (face, style, height).withPointHeight (height * 0.91f));
}

void crispText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification just)
{
    if (text.isEmpty()) return;
    const auto font = g.getCurrentFont();
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    juce::GlyphArrangement line;
    line.addLineOfText (font, text, 0.0f, 0.0f);
    const float w = line.getBoundingBox (0, -1, true).getWidth(), h = font.getHeight();
    const float x = just.testFlags (juce::Justification::right) ? area.getRight() - w
                  : just.testFlags (juce::Justification::left) ? area.getX() : area.getCentreX() - w * 0.5f;
    const float y = just.testFlags (juce::Justification::top) ? area.getY() : area.getCentreY() - h * 0.5f;
    line.draw (g, juce::AffineTransform::translation (std::round (x * scale) / scale, std::round ((y + font.getAscent()) * scale) / scale));
}

void drawKept (juce::Graphics& g, juce::Image& kept, juce::Rectangle<int> bounds, bool opaque, const std::function<void (juce::Graphics&)>& paint)
{
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int w = juce::roundToInt ((float) bounds.getWidth() * scale), h = juce::roundToInt ((float) bounds.getHeight() * scale);
    if (w < 1 || h < 1) return;
    if (kept.getWidth() != w || kept.getHeight() != h)
    {
        kept = juce::Image (opaque ? juce::Image::RGB : juce::Image::ARGB, w, h, true);
        juce::Graphics k (kept);
        k.addTransform (juce::AffineTransform::scale (scale));
        paint (k);
    }
    g.drawImage (kept, bounds.toFloat());
}

// ------------------------------------------------------------------ palettes
static DeskStyle gTheme = DeskStyle::Digital;
DeskStyle currentTheme() noexcept { return gTheme; }
bool isAnalogTheme() noexcept { return gTheme != DeskStyle::Digital; }

GraphColours graphColours (DeskStyle s)
{
    static const juce::uint32 line[] = { 0xfff1c455, 0xfff2b04a, 0xffff6a58, 0xff4ea6ff };     // amber, orange, red, saturation off: blue
    return { Colour (line[(int) s]), Colour (0xff18222b), Colour (0xff0f161e) };
}

// colours of the footer strip
struct ShelfColours { juce::uint32 top, bottom, edge, tab, tabEdge, ink, inkDim, inkOff, lampOn, lampOff; };
static const ShelfColours& shelfColours()
{
    static const ShelfColours c[] = {
        { 0xff6b675f, 0xff4b4843, 0xff908b80, 0xff33312d, 0xff24221f, 0xfff1eee6, 0xffbdb8ac, 0xff8d897e, 0xffffc850, 0xff35332f },
        { 0xffd6d6d3, 0xffb2b2af, 0xfff4f4f1, 0xff989895, 0xff7c7c79, 0xff1c1d1f, 0xff55565a, 0xff7a7b7d, 0xffb3262a, 0xff8f8f8c },
        { 0xff2b2a2d, 0xff141315, 0xff59575d, 0xff0a0a0b, 0xff3c3a40, 0xfff3f2ef, 0xffb0adb4, 0xff716e76, 0xffe23a2e, 0xff45434a },
        { 0xff2a2f36, 0xff1a1d21, 0xff454b54, 0xff101215, 0xff2c3138, 0xffc3c8cd, 0xff7d868d, 0xff565d63, 0xff4ea6ff, 0xff3a4047 } };
    return c[(int) gTheme];
}

void applyTheme (DeskStyle s)
{
    struct P { juce::uint32 bg, outl, text, dim, val, faceT, faceB, edge, keyT, keyB, onT, onB, ink, inkOn; };
    static const P pal[] = {
        // British E: warm grey paint, light keys
        { 0xff45433e, 0xff211f1c, 0xfff1eee6, 0xffbdb8ac, 0xfff1eee6, 0xff57544e, 0xff45433e, 0xff7a766d,
          0xffcfccc3, 0xffa6a399, 0xffffe39a, 0xffefb340, 0xff26241f, 0xff2a2008 },
        // Class A 73: dark blue paint, cream keys
        { 0xff29323c, 0xff171d23, 0xfff2f2ee, 0xffbcc4cb, 0xfff2f2ee, 0xff35404c, 0xff29323c, 0xff5b6875,
          0xfff3ecd8, 0xffcfc6ac, 0xffffd98a, 0xffeeb044, 0xff2a2620, 0xff2b2008 },
        // Abbey 12345: the old desk, worn grey metal, black keys
        { 0xff99959f, 0xff5f5c64, 0xff19181b, 0xff454249, 0xff19181b, 0xffaeaaa8, 0xff8f8b88, 0xffd6d1c8,
          0xff39383b, 0xff161517, 0xffe8483a, 0xffbe2a20, 0xfff3f2ef, 0xffffffff },
        // Digital (saturation off): flat and dark
        { 0xff15181b, 0xff2a2f34, 0xffc9ced2, 0xff7d868d, 0xffffffff, 0xff15181b, 0xff15181b, 0xff2a2f34,
          0xff262b30, 0xff262b30, 0xff4a5057, 0xff4a5057, 0xffaeb6bc, 0xffffffff } };
    gTheme = s;
    const auto& p = pal[(int) s];
    Colours::background = Colour (p.bg);    Colours::outline = Colour (p.outl);   Colours::text = Colour (p.text);
    Colours::textDim = Colour (p.dim);      Colours::value = Colour (p.val);
    Colours::faceTop = Colour (p.faceT);    Colours::faceBottom = Colour (p.faceB); Colours::edge = Colour (p.edge);
    Colours::keyTop = Colour (p.keyT);      Colours::keyBottom = Colour (p.keyB);
    Colours::keyOnTop = Colour (p.onT);     Colours::keyOnBottom = Colour (p.onB);
    Colours::keyInk = Colour (p.ink);       Colours::keyInkOn = Colour (p.inkOn);
}

void applyThemeFor (juce::Component& c)
{
    if (auto* l = dynamic_cast<StructQLookAndFeel*> (&c.getLookAndFeel()))
        applyTheme (l->getDeskStyle());
}

// ------------------------------------------------------------------ face plates and keys
// fine paint grain, tiled (made once)
static const juce::Image& grainTile()
{
    static const juce::Image img = []
    {
        juce::Image im (juce::Image::ARGB, 256, 256, true);
        juce::Random rng (77);
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x)
            {
                const bool dark = rng.nextFloat() < 0.65f;
                im.setPixelAt (x, y, (dark ? juce::Colours::black : juce::Colours::white)
                                         .withAlpha ((juce::uint8) rng.nextInt (dark ? 34 : 14)));
            }
        return im;
    }();
    return img;
}

// horizontal brush strokes, tiled (made once)
static const juce::Image& brushTile()
{
    static const juce::Image img = []
    {
        const int W = 512, H = 256;
        juce::Image im (juce::Image::ARGB, W, H, true);
        juce::Random rng (5);
        for (int y = 0; y < H; ++y)
        {
            const float base = rng.nextFloat() * 2.0f - 1.0f;
            const float p1 = rng.nextFloat() * 6.28f, p2 = rng.nextFloat() * 6.28f;
            for (int x = 0; x < W; ++x)
            {
                const float t = juce::MathConstants<float>::twoPi * (float) x / (float) W;
                const float v = base * 0.6f + 0.35f * std::sin (t + p1) + 0.25f * std::sin (3.0f * t + p2);
                im.setPixelAt (x, y, (v < 0.0f ? juce::Colours::black : juce::Colours::white)
                                         .withAlpha (juce::jmin (1.0f, std::abs (v)) * 0.085f));
            }
        }
        return im;
    }();
    return img;
}

// ------------------------------------------------------------------ old metal
namespace
{
    float lattice (int x, int y, int period, int seed)
    {
        x = ((x % period) + period) % period; y = ((y % period) + period) % period;
        auto h = (juce::uint32) (x * 374761393 + y * 668265263 + seed * 69069);
        h = (h ^ (h >> 13)) * 1274126177u;
        return (float) ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
    }
    float noise (float x, float y, int period, int seed)
    {
        const int xi = (int) std::floor (x), yi = (int) std::floor (y);
        float fx = x - (float) xi, fy = y - (float) yi;
        fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
        const float a = lattice (xi, yi, period, seed), b = lattice (xi + 1, yi, period, seed),
                    c = lattice (xi, yi + 1, period, seed), d = lattice (xi + 1, yi + 1, period, seed);
        return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
    }
    /** cloudy noise 0..1 that repeats after 'size' pixels */
    float cloud (float x, float y, float size, int cells, int octaves, int seed)
    {
        float v = 0.0f, amp = 0.5f, sum = 0.0f;
        for (int o = 0; o < octaves; ++o)
        {
            v += amp * noise (x / size * (float) cells, y / size * (float) cells, cells, seed + o);
            sum += amp; amp *= 0.55f; cells *= 2;
        }
        return v / sum;
    }

    /** stains, rubbed places and scratches, tiled (made once per console) */
    const juce::Image& wearTile (bool abbey)
    {
        auto make = [] (bool e)
        {
            constexpr int N = 1024;
            juce::Image im (juce::Image::ARGB, N, N, true);
            {
                juce::Image::BitmapData px (im, juce::Image::BitmapData::writeOnly);
                for (int y = 0; y < N; ++y)
                    for (int x = 0; x < N; ++x)
                    {
                        const float fx = (float) x, fy = (float) y;
                        const float stain = cloud (fx, fy, N, 5, 5, e ? 11 : 41);
                        const float brush = noise (fx * 0.012f, fy * 0.9f, 4096, 7) - 0.5f;         // long horizontal strokes
                        const float speck = noise (fx * 0.55f, fy * 0.55f, 4096, 23);
                        float dark = juce::jlimit (0.0f, 1.0f, (stain - 0.5f) * 3.2f) * (e ? 0.34f : 0.36f);
                        float light = juce::jlimit (0.0f, 1.0f, (0.47f - stain) * 3.2f) * (e ? 0.30f : 0.11f);
                        if (brush > 0) light += brush * (e ? 0.20f : 0.045f); else dark -= brush * (e ? 0.20f : 0.10f);
                        if (speck > 0.93f) dark += e ? 0.30f : 0.16f;
                        const bool d = dark > light;
                        const float a = std::abs (dark - light);
                        const auto col = d ? (e ? Colour (0xff3b2f22) : Colour (0xff06090c)) : (e ? Colour (0xfff6f3ec) : Colour (0xffaebccb));
                        px.setPixelColour (x, y, col.withAlpha (juce::jmin (0.8f, a)));
                    }
            }
            juce::Graphics g (im);
            juce::Random rng (e ? 19 : 57);
            for (int i = 0; i < (e ? 95 : 70); ++i)
            {
                const float x = rng.nextFloat() * N, y = rng.nextFloat() * N, len = 12.0f + std::pow (rng.nextFloat(), 3.0f) * 190.0f;
                const float a = (rng.nextFloat() - 0.5f) * (rng.nextFloat() < 0.75f ? 0.5f : 2.8f), k = 0.18f + 0.5f * rng.nextFloat();
                const float dx = std::cos (a) * len, dy = std::sin (a) * len, bow = (rng.nextFloat() - 0.5f) * 0.12f * len;
                for (int ox : { -N, 0, N })
                    for (int oy : { -N, 0, N })
                    {
                        juce::Path p;
                        p.startNewSubPath (x + (float) ox, y + (float) oy);
                        p.quadraticTo (x + (float) ox + dx * 0.5f, y + (float) oy + dy * 0.5f + bow, x + (float) ox + dx, y + (float) oy + dy);
                        g.setColour (juce::Colours::black.withAlpha (k * 0.5f));
                        g.strokePath (p, juce::PathStrokeType (1.3f), juce::AffineTransform::translation (0.7f, 1.0f));
                        g.setColour ((e ? Colour (0xfffbfaf5) : Colour (0xffb8c2ca)).withAlpha (k * (e ? 1.0f : 0.75f)));
                        g.strokePath (p, juce::PathStrokeType (1.0f));
                    }
            }
            return im;
        };
        static const juce::Image a = make (true), b = make (false);
        return abbey ? a : b;
    }

    /** paint knocked off to the bare metal, mostly along the edges, and dirt in the corners: for one plate */
    juce::Image chippedPaint (int w, int h, float corner, bool abbey)
    {
        struct Entry { int w, h; bool abbey; juce::Image im; };
        static std::vector<Entry> made;
        for (auto& m : made) if (m.w == w && m.h == h && m.abbey == abbey) return m.im;
        juce::Image im (juce::Image::ARGB, w, h, true);
        {
            juce::Image::BitmapData px (im, juce::Image::BitmapData::writeOnly);
            const float c = corner * 2.0f, hw = (float) w * 0.5f, hh = (float) h * 0.5f;
            auto bare = [&] (float x, float y)
            {
                const float qx = std::abs (x - hw) - hw + c, qy = std::abs (y - hh) - hh + c;
                const float edge = c - std::hypot (juce::jmax (qx, 0.0f), juce::jmax (qy, 0.0f)) - juce::jmin (juce::jmax (qx, qy), 0.0f);
                const float n = cloud (x, y, 1024.0f, 34, 4, abbey ? 301 : 401), big = cloud (x, y, 1024.0f, 6, 2, abbey ? 351 : 451);
                const float need = (abbey ? 0.55f : 0.585f) + 0.30f * (1.0f - std::exp (-edge / 11.0f)) - 0.15f * (big - 0.5f);
                return std::pair<float, float> { (n - need) * 26.0f, edge };
            };
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const auto [v, edge] = bare ((float) x, (float) y);
                    if (edge > 90.0f) { px.setPixelColour (x, y, juce::Colours::transparentBlack); continue; }
                    const float grime = std::exp (-edge / 26.0f) * (abbey ? 0.42f : 0.40f) * (0.4f + cloud ((float) x, (float) y, 1024.0f, 9, 4, 77));
                    auto col = (abbey ? Colour (0xff2c2117) : Colour (0xff040608)).withAlpha (juce::jlimit (0.0f, 0.8f, grime));
                    if (v > 0.0f)
                    {
                        const float shine = 0.75f + 0.5f * noise ((float) x * 0.03f, (float) y * 0.8f, 4096, 5);
                        const auto metal = (abbey ? Colour (0xff6d665c) : Colour (0xff747a7e)).withMultipliedBrightness (shine);
                        const float lip = bare ((float) x - 1.6f, (float) y - 1.8f).first;       // the paint above throws a shadow
                        col = col.overlaidWith ((lip <= 0.0f ? metal.darker (1.1f) : metal).withAlpha (juce::jmin (0.92f, v)));
                    }
                    else if (bare ((float) x + 1.6f, (float) y + 1.8f).first > 0.0f)
                        col = col.overlaidWith (juce::Colours::white.withAlpha (abbey ? 0.35f : 0.12f));
                    px.setPixelColour (x, y, col);
                }
        }
        if (made.size() > 8) made.clear();
        made.push_back ({ w, h, abbey, im });
        return im;
    }

    void screw (juce::Graphics& g, juce::Point<float> c, float turn, bool abbey)
    {
        const float r = 4.3f;
        auto d = [&] (float k) { return juce::Rectangle<float> (c.x - k, c.y - k, 2 * k, 2 * k); };
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (d (r + 1.1f).translated (0.4f, 0.7f));
        g.setGradientFill (juce::ColourGradient (abbey ? Colour (0xffc9c2b4) : Colour (0xff5b5f63), c.x - r, c.y - r, abbey ? Colour (0xff5d564b) : Colour (0xff1c1e20), c.x + r, c.y + r, false));
        g.fillEllipse (d (r));
        const juce::Point<float> v (std::cos (turn) * r * 0.86f, std::sin (turn) * r * 0.86f);
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.drawLine ({ c - v + juce::Point<float> (0.4f, 0.8f), c + v + juce::Point<float> (0.4f, 0.8f) }, 1.2f);
        g.setColour (Colour (0xff0d0c0b));
        g.drawLine ({ c - v, c + v }, 1.3f);
    }
}

void drawFace (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    if (isAnalogTheme())
    {
        const bool abbey = gTheme == DeskStyle::Abbey;
        g.setGradientFill (juce::ColourGradient (Colours::faceTop, 0, r.getY(), Colours::faceBottom, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);
        g.setFillType (juce::FillType (wearTile (abbey), juce::AffineTransform::scale (0.5f).translated (r.getX(), r.getY())));
        g.fillRoundedRectangle (r, corner);
        g.setFillType (juce::FillType (grainTile(), juce::AffineTransform::scale (0.5f)));
        g.fillRoundedRectangle (r, corner);
        if (corner > 0.0f)
        {
            g.setFillType (juce::FillType (chippedPaint (juce::roundToInt (r.getWidth() * 2.0f), juce::roundToInt (r.getHeight() * 2.0f), corner, abbey),
                                           juce::AffineTransform::scale (0.5f).translated (r.getX(), r.getY())));
            g.fillRoundedRectangle (r, corner);
            const float y = r.getBottom() - 9.5f;
            screw (g, { r.getX() + 9.5f, y }, 0.7f, abbey);
            screw (g, { r.getRight() - 9.5f, y }, 2.3f, abbey);
        }
        return;
    }
    g.setGradientFill (juce::ColourGradient (Colours::faceTop, 0, r.getY(), Colours::faceBottom, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);
    if (! isAnalogTheme()) return;
    g.setFillType (juce::FillType (grainTile(), juce::AffineTransform::scale (0.5f)));
    g.fillRoundedRectangle (r, corner);
}

void drawKey (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, bool on, bool enabled,
              bool highlighted, bool down, bool arrow)
{
    const float a = enabled ? 1.0f : 0.45f;
    r = r.reduced (1.0f, 1.0f).withTrimmedBottom (0.5f);
    g.setColour (juce::Colours::black.withAlpha (0.5f * a));
    g.fillRoundedRectangle (r.expanded (1.0f).withBottom (r.getBottom() + 1.5f), 3.5f);

    auto top = on ? Colours::keyOnTop : Colours::keyTop, bottom = on ? Colours::keyOnBottom : Colours::keyBottom;
    if (highlighted && enabled) { top = top.brighter (0.08f); bottom = bottom.brighter (0.08f); }
    if (down) { top = top.darker (0.12f); bottom = bottom.darker (0.12f); }
    g.setGradientFill (juce::ColourGradient (top.withMultipliedAlpha (a), 0, r.getY(), bottom.withMultipliedAlpha (a), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 2.5f);
    g.setColour (juce::Colours::white.withAlpha ((on ? 0.6f : 0.2f) * a));
    g.fillRect (r.getX() + 1.0f, r.getY() + 0.7f, r.getWidth() - 2.0f, 1.0f);

    const auto ink = (on ? Colours::keyInkOn : Colours::keyInk).withMultipliedAlpha (a);
    g.setColour (ink);
    if (arrow)
    {
        const float ax = r.getRight() - 9.0f, ay = r.getCentreY();
        juce::Path tri;
        tri.addTriangle (ax - 3.0f, ay - 1.6f, ax + 3.0f, ay - 1.6f, ax, ay + 2.2f);
        g.fillPath (tri);
        r.removeFromRight (12.0f);
    }
    if (text.isNotEmpty())
    {
        g.setFont (uiFont (12.2f).withExtraKerningFactor (0.03f));
        crispText (g, text, r, juce::Justification::centred);
    }
}

// ------------------------------------------------------------------ Digital: footer strip and sign
void drawShelf (juce::Graphics& g, juce::Rectangle<float> r, float tabLeft, float tabRight)
{
    const auto& c = shelfColours();
    const float top = r.getY() + 1.5f, bottom = r.getBottom(), right = r.getRight();
    juce::Path edge;
    edge.startNewSubPath (r.getX(), top);
    edge.lineTo (right - 36.0f, top);
    edge.cubicTo (right - 20.0f, top, right - 20.0f, bottom - 1.0f, right, bottom - 1.0f);
    juce::Path body (edge);
    body.lineTo (right, bottom);
    body.lineTo (r.getX(), bottom);
    body.closeSubPath();
    g.setGradientFill (juce::ColourGradient (Colour (c.top), 0, top, Colour (c.bottom), 0, bottom, false));
    g.fillPath (body);
    if (isAnalogTheme())
    {
        g.setFillType (juce::FillType (gTheme == DeskStyle::ClassA ? brushTile() : grainTile(), juce::AffineTransform::scale (0.5f)));
        g.fillPath (body);
    }
    g.setColour (Colour (c.edge));
    g.strokePath (edge, juce::PathStrokeType (1.0f));

    const float t = top + 3.0f;
    juce::Path tab;
    tab.startNewSubPath (tabLeft, bottom);
    tab.cubicTo (tabLeft + 11.0f, bottom, tabLeft + 8.0f, t, tabLeft + 20.0f, t);
    tab.lineTo (tabRight - 20.0f, t);
    tab.cubicTo (tabRight - 8.0f, t, tabRight - 11.0f, bottom, tabRight, bottom);
    g.setColour (Colour (c.tab));
    g.fillPath (tab);
    g.setColour (Colour (c.tabEdge));
    g.strokePath (tab, juce::PathStrokeType (1.0f));
}

juce::Colour shelfInk() { return Colour (shelfColours().ink); }

void drawLogo (juce::Graphics& g, float x, float y)
{
    using namespace juce;
    const auto at = AffineTransform::scale (0.92f).translated (x, y);
    const bool analog = isAnalogTheme();
    const auto ink = analog ? Colours::text : Colour (0xfff2f3f4);
    const auto line = gTheme == DeskStyle::Abbey ? Colour (0xffc22c22) : graphColours (gTheme).line;
    const auto round = [] (float w) { return PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded); };

    Path ring, tail, curve, dot;
    ring.addEllipse (2.8f, 3.3f, 20.4f, 20.4f);
    tail.startNewSubPath (15.6f, 20.6f);
    tail.cubicTo (18.6f, 20.8f, 20.0f, 24.6f, 24.0f, 24.2f);
    curve.startNewSubPath (-1.0f, 17.5f);
    curve.lineTo (5.5f, 17.5f);
    curve.cubicTo (9.6f, 17.5f, 9.8f, 8.0f, 13.0f, 8.0f);
    curve.cubicTo (16.2f, 8.0f, 16.4f, 17.5f, 20.5f, 17.5f);
    curve.lineTo (27.0f, 17.5f);
    dot.addEllipse (10.5f, 5.5f, 5.0f, 5.0f);

    g.setColour (ink);
    g.strokePath (ring, PathStrokeType (2.6f), at);
    g.strokePath (tail, round (2.7f), at);
    g.setColour (Colours::faceTop);
    g.strokePath (curve, PathStrokeType (5.4f), at);
    g.setColour (line);
    g.strokePath (curve, round (2.3f), at);
    g.setColour (ink);
    g.fillPath (dot, at);
}

/** Footer button: plain printing on the strip, a lamp above it. */
static void drawShelfButton (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, bool lamp, bool on,
                             bool enabled, bool highlighted, bool arrow)
{
    const auto& c = shelfColours();
    const auto bright = isAnalogTheme() ? Colour (c.ink) : Colour (0xffe4e7e9);
    if (lamp)
    {
        g.setColour (Colour (on ? c.lampOn : c.lampOff));
        g.fillRoundedRectangle (r.getCentreX() - 12.0f, r.getY() + 1.0f, 24.0f, 2.4f, 1.0f);
    }
    if (highlighted && enabled)
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRoundedRectangle (r.reduced (1.0f, 6.0f), 4.0f);
    }
    if (arrow)
    {
        const float ax = r.getRight() - 8.0f, ay = r.getCentreY() + 0.5f;
        juce::Path v;
        v.startNewSubPath (ax - 3.5f, ay - 1.7f);
        v.lineTo (ax, ay + 1.8f);
        v.lineTo (ax + 3.5f, ay - 1.7f);
        g.setColour (Colour (c.inkDim).withMultipliedAlpha (enabled ? 1.0f : 0.5f));
        g.strokePath (v, juce::PathStrokeType (1.4f));
        r.removeFromRight (12.0f);
    }
    if (text.isEmpty()) return;

    const auto font = uiFont (12.2f).withExtraKerningFactor (0.03f);
    const auto ink = ! enabled ? Colour (c.inkOff) : on && ! isAnalogTheme() ? juce::Colours::white : highlighted ? bright : Colour (c.ink);
    g.setFont (font);
    const int split = text.indexOf (": ") + 1;      // "Analyzer:" is printed darker than its value
    if (split > 0)
    {
        const auto name = text.substring (0, split + 1);
        const float all = juce::GlyphArrangement::getStringWidth (font, text), first = juce::GlyphArrangement::getStringWidth (font, name);
        const auto t = r.withSizeKeepingCentre (all, r.getHeight());
        g.setColour (Colour (c.inkDim));
        crispText (g, name, t, juce::Justification::centredLeft);
        g.setColour (bright);
        crispText (g, text.substring (split + 1), t.withTrimmedLeft (first), juce::Justification::centredLeft);
        return;
    }
    g.setColour (ink);
    crispText (g, text, r, juce::Justification::centred);
}

// ------------------------------------------------------------------ look and feel
StructQLookAndFeel::StructQLookAndFeel()
{
    setDeskStyle (DeskStyle::Digital);
}

void StructQLookAndFeel::applyColours()
{
    using namespace juce;
    setColour (ResizableWindow::backgroundColourId, Colours::background);

    setColour (Slider::textBoxTextColourId, Colours::value);
    setColour (Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, Colours::accent.withAlpha (0.4f));

    setColour (Label::textColourId, Colours::textDim);
    setColour (Label::textWhenEditingColourId, Colours::popupText);
    setColour (Label::backgroundWhenEditingColourId, Colours::plotTop);
    setColour (Label::outlineWhenEditingColourId, Colours::accent);

    setColour (ComboBox::textColourId, Colours::keyInk);

    setColour (PopupMenu::backgroundColourId, Colours::popup);
    setColour (PopupMenu::textColourId, Colours::popupText);
    setColour (PopupMenu::headerTextColourId, Colour (0xff8d969d));
    setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff3a4148));
    setColour (PopupMenu::highlightedTextColourId, juce::Colours::white);

    setColour (TextEditor::backgroundColourId, Colours::plotTop);
    setColour (TextEditor::textColourId, Colours::popupText);
    setColour (TextEditor::highlightColourId, Colours::accent.withAlpha (0.4f));
    setColour (TextEditor::outlineColourId, Colours::accent);
    setColour (TextEditor::focusedOutlineColourId, Colours::accent);
    setColour (CaretComponent::caretColourId, Colours::accent);
    setColour (TooltipWindow::backgroundColourId, Colours::popup);
    setColour (TooltipWindow::textColourId, Colours::popupText);
    setColour (TooltipWindow::outlineColourId, Colour (0xff3a4148));
}

// ------------------------------------------------------------------ knobs
namespace
{
    constexpr float tickLength = 1.34f;   // outer end of the scale, relative to the knob radius

    juce::Point<float> polar (juce::Point<float> c, float r, float a)
    {
        return { c.x + r * std::sin (a), c.y - r * std::cos (a) };
    }

    juce::Rectangle<float> disc (juce::Point<float> c, float r) { return { c.x - r, c.y - r, r * 2.0f, r * 2.0f }; }

    /** Round body lit from the top left. */
    juce::ColourGradient lit (juce::Point<float> c, float r, Colour a, float mid, Colour b, Colour d)
    {
        const auto o = c.translated (-0.24f * r, -0.4f * r);
        juce::ColourGradient g (a, o.x, o.y, d, o.x + 1.5f * r, o.y, true);
        g.addColour (mid, b);
        return g;
    }

    juce::Path fluted (juce::Point<float> c, float r, float angle, float lobes, float depth)
    {
        juce::Path p;
        for (int i = 0; i < 360; i += 2)
        {
            const float t = juce::degreesToRadians ((float) i);
            const auto q = polar (c, r * (1.0f - depth * (0.5f + 0.5f * std::cos (t * lobes))), t + angle);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        p.closeSubPath();
        return p;
    }

    void pointer (juce::Graphics& g, juce::Point<float> c, float r, float from, float to, float angle, Colour col, float width)
    {
        juce::Path p;
        p.startNewSubPath (polar (c, r * from, angle));
        p.lineTo (polar (c, r * to, angle));
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void StructQLookAndFeel::drawKnob (juce::Graphics& g, juce::Point<float> c, float r, float angle, Colour cap)
{
    using namespace juce;
    if (style == DeskStyle::ClassA || style == DeskStyle::British)
    {
        Path sh;
        const float w = r * 0.98f;
        const Point<float> to = c.translated (r * 0.30f, r * 0.34f);
        sh.addLineSegment ({ c, to }, w * 2.0f);
        sh.addEllipse (disc (to, w));
        sh.setUsingNonZeroWinding (true);
        g.setColour (juce::Colours::black.withAlpha (0.34f));
        g.fillPath (sh);
    }
    // soft shadow
    if (style == DeskStyle::Abbey)
    {
        const auto o = c.translated (r * 0.12f, r * 0.28f);
        ColourGradient sh (juce::Colours::black.withAlpha (0.5f), o.x, o.y, juce::Colours::transparentBlack, o.x + r * 1.3f, o.y, true);
        sh.addColour (0.68, juce::Colours::black.withAlpha (0.42f));
        g.setGradientFill (sh);
        g.fillEllipse (disc (o, r * 1.3f));
    }
    const float pw = jmax (1.6f, r * 0.075f);

    if (style == DeskStyle::British)
    {
        // grey body with broad notches, bright bevel, flat coloured cap; the line starts at the centre and ends black
        const auto id = cap.getARGB();
        const auto col = id == 0xff35608a ? Colour (0xff1d5790) : id == 0xff3f7a54 || id == 0xff7a5a3a ? Colour (0xff8c2521) : Colour (0xff1f6a33);
        const auto rot = AffineTransform::rotation (angle).translated (c);
        Path body;
        for (int i = 0; i < 360; i += 2)
        {
            const float t = degreesToRadians ((float) i), k = std::cos (t * 6.0f);
            const float rr = r * (0.965f + 0.035f * jlimit (-1.0f, 1.0f, k * 7.0f));
            const Point<float> q (rr * std::sin (t), -rr * std::cos (t));
            if (i == 0) body.startNewSubPath (q); else body.lineTo (q);
        }
        body.closeSubPath();
        body.applyTransform (rot);
        g.setGradientFill (ColourGradient (Colour (0xff9fa0a1), c.x - r * 0.7f, c.y - r * 0.7f, Colour (0xff4b4c4e), c.x + r * 0.7f, c.y + r * 0.7f, false));
        g.fillPath (body);
        g.setColour (Colour (0xff1a1a1b)); g.strokePath (body, PathStrokeType (0.7f));
        g.setGradientFill (ColourGradient (Colour (0xffe9eaeb), c.x - r * 0.55f, c.y - r * 0.55f, Colour (0xff8e9092), c.x + r * 0.55f, c.y + r * 0.55f, false));
        g.fillEllipse (disc (c, r * 0.81f));
        g.setGradientFill (ColourGradient (col.brighter (0.07f), c.x - r * 0.4f, c.y - r * 0.5f, col.darker (0.10f), c.x + r * 0.4f, c.y + r * 0.5f, false));
        g.fillEllipse (disc (c, r * 0.745f));
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawEllipse (disc (c, r * 0.745f), jmax (0.5f, r * 0.02f));
        Path mark, tip;
        mark.startNewSubPath (0.0f, 0.0f); mark.lineTo (0.0f, -r * 0.72f);
        tip.startNewSubPath (0.0f, -r * 0.74f); tip.lineTo (0.0f, -r * 0.97f);
        g.setColour (juce::Colours::white); g.strokePath (mark, PathStrokeType (jmax (1.5f, r * 0.085f)), rot);
        g.setColour (Colour (0xff080808)); g.strokePath (tip, PathStrokeType (jmax (1.5f, r * 0.13f)), rot);
    }
    else
    {
        const auto id = cap.getARGB();                              // which control this is
        const bool hot = id == 0xff3f7a54 || id == 0xff7a5a3a;       // gain, drive, threshold
        const bool cool = id == 0xff35608a;                         // frequency, mix
        // a winged grip across a round base; the white line sits on its front half
        auto winged = [&] (float baseR, Colour base, float halfWidth, float reach, Colour col)
        {
            g.setGradientFill (lit (c, baseR, base.brighter (0.35f), 0.6f, base, base.darker (0.7f)));
            g.fillEllipse (disc (c, baseR));
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawEllipse (disc (c, baseR), 0.9f);
            const float w = r * halfWidth, l = r * reach, hub = r * 0.56f;
            Path bar;
            bar.addRoundedRectangle (-w, -l, 2.0f * w, 2.0f * l, w * 0.45f);
            const auto rot = AffineTransform::rotation (angle).translated (c);
            const auto sh = rot.translated (r * 0.07f, r * 0.12f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillPath (bar, sh);
            g.fillEllipse (disc (c.translated (r * 0.07f, r * 0.12f), hub));
            const auto p1 = polar (c, w * 1.6f, angle - MathConstants<float>::halfPi), p2 = polar (c, w * 1.6f, angle + MathConstants<float>::halfPi);
            const bool leftLit = p1.x + p1.y < p2.x + p2.y;
            g.setGradientFill (ColourGradient (col.brighter (0.3f), leftLit ? p1 : p2, col.darker (0.45f), leftLit ? p2 : p1, false));
            g.fillPath (bar, rot);
            g.setGradientFill (lit (c, hub, col.brighter (0.35f), 0.55f, col, col.darker (0.35f)));
            g.fillEllipse (disc (c, hub));
            g.setColour (col.darker (0.8f).withAlpha (0.7f));
            g.drawEllipse (disc (c, hub), 0.7f);
            pointer (g, c, r, 0.58f, reach * 0.95f, angle, juce::Colours::white, pw);
        };
        if (style == DeskStyle::ClassA)
        {
            auto clipDisc = [&] (float k) { Path p; p.addEllipse (disc (c, k)); return p; };
            if (hot || cool)
            {   // Marconi knob: clear grey skirt, coloured cap with two wings
                const auto rim = hot ? Colour (0xff701814) : Colour (0xff20316a), top = hot ? Colour (0xff500f0d) : Colour (0xff17224e);
                const auto rot = AffineTransform::rotation (angle).translated (c);
                g.setColour (Colour (0xff474d53));
                g.fillEllipse (disc (c, r));
                {   // light lies across the skirt in two wedges
                    Graphics::ScopedSaveState state (g);
                    g.reduceClipRegion (clipDisc (r));
                    auto wedge = [&] (float from, float to, Colour k)
                    {
                        Path p; p.startNewSubPath (c); p.lineTo (polar (c, r * 1.6f, from)); p.lineTo (polar (c, r * 1.6f, to)); p.closeSubPath();
                        g.setColour (k); g.fillPath (p);
                    };
                    g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.13f), c.x, c.y - r, juce::Colours::black.withAlpha (0.20f), c.x + r * 0.5f, c.y + r, false));
                    g.fillEllipse (disc (c, r));
                    wedge (3.45f, 3.85f, juce::Colours::white.withAlpha (0.16f));
                    wedge (0.95f, 2.3f, juce::Colours::black.withAlpha (0.20f));
                }
                g.setColour (juce::Colours::white.withAlpha (0.28f)); g.drawEllipse (disc (c, r * 0.985f), jmax (0.6f, r * 0.02f));
                g.setColour (Colour (0xff15181b)); g.drawEllipse (disc (c, r), 0.8f);

                Path wings;
                wings.addRoundedRectangle (-r * 0.19f, -r * 0.985f, r * 0.38f, r * 1.97f, r * 0.05f);
                Path cap2 (wings); cap2.applyTransform (rot); cap2.addEllipse (disc (c, r * 0.68f)); cap2.setUsingNonZeroWinding (true);
                g.setColour (juce::Colours::black.withAlpha (0.40f));
                g.fillPath (cap2, AffineTransform::translation (r * 0.05f, r * 0.08f));
                g.setGradientFill (ColourGradient (rim.brighter (0.22f), c.x - r * 0.5f, c.y - r * 0.6f, rim.darker (0.35f), c.x + r * 0.6f, c.y + r * 0.7f, false));
                g.fillPath (cap2);
                // the flat top sits in a dark groove, its lower edge catches the light
                g.setGradientFill (ColourGradient (top.brighter (0.06f), c.x - r * 0.3f, c.y - r * 0.5f, top.darker (0.12f), c.x + r * 0.3f, c.y + r * 0.5f, false));
                g.fillEllipse (disc (c, r * 0.57f));
                Path groove, gleam;
                groove.addCentredArc (c.x, c.y, r * 0.57f, r * 0.57f, 0.0f, -2.5f, 1.0f, true);
                gleam.addCentredArc (c.x, c.y, r * 0.56f, r * 0.56f, 0.0f, 1.5f, 3.1f, true);
                g.setColour (juce::Colours::black.withAlpha (0.85f)); g.strokePath (groove, PathStrokeType (jmax (0.8f, r * 0.035f)));
                g.setColour (juce::Colours::white.withAlpha (0.30f)); g.strokePath (gleam, PathStrokeType (jmax (0.5f, r * 0.018f)));
                Path back; back.startNewSubPath (0.0f, r * 0.60f); back.lineTo (0.0f, r * 0.95f);
                g.setColour (juce::Colours::black.withAlpha (0.75f)); g.strokePath (back, PathStrokeType (jmax (0.8f, r * 0.04f)), rot);
                Path mark; mark.startNewSubPath (0.0f, -r * 0.60f); mark.lineTo (0.0f, -r * 0.96f);
                g.setColour (Colour (0xfff7f4ec)); g.strokePath (mark, PathStrokeType (jmax (1.5f, r * 0.065f)), rot);
            }
            else
            {   // knurled aluminium ring, grey scalloped cap in a black gap
                const auto ring = fluted (c, r, angle, 72.0f, 0.028f);
                g.setGradientFill (ColourGradient (Colour (0xffeeebe1), c.x - r * 0.75f, c.y - r * 0.55f, Colour (0xff8a877e), c.x + r * 0.75f, c.y + r * 0.7f, false));
                g.fillPath (ring);
                g.setColour (Colour (0xff1d2125)); g.strokePath (ring, PathStrokeType (0.7f));
                {
                    Graphics::ScopedSaveState state (g);
                    g.reduceClipRegion (ring);
                    auto wedge = [&] (float from, float to, Colour k)
                    {
                        Path p; p.startNewSubPath (c); p.lineTo (polar (c, r * 1.6f, from)); p.lineTo (polar (c, r * 1.6f, to)); p.closeSubPath();
                        g.setColour (k); g.fillPath (p);
                    };
                    wedge (0.75f, 1.35f, Colour (0xffd9cda6).withAlpha (0.45f));     // warm reflection
                    wedge (1.6f, 2.75f, juce::Colours::black.withAlpha (0.28f));
                    wedge (3.35f, 3.75f, juce::Colours::white.withAlpha (0.28f));
                }
                g.setColour (Colour (0xfff8f6ef)); g.drawEllipse (disc (c, r * 0.765f), jmax (0.7f, r * 0.04f));
                g.setColour (Colour (0xff0b0c0d)); g.fillEllipse (disc (c, r * 0.735f));
                const auto body = fluted (c, r * 0.72f, angle, 18.0f, 0.075f);
                g.setGradientFill (ColourGradient (Colour (0xff9da0a5), c.x - r * 0.5f, c.y - r * 0.5f, Colour (0xff73767b), c.x + r * 0.5f, c.y + r * 0.5f, false));
                g.fillPath (body);
                g.setColour (Colour (0xff8b8e94)); g.fillEllipse (disc (c, r * 0.5f));
                Path groove, gleam;
                groove.addCentredArc (c.x, c.y, r * 0.5f, r * 0.5f, 0.0f, -2.5f, 0.9f, true);
                gleam.addCentredArc (c.x, c.y, r * 0.5f, r * 0.5f, 0.0f, 1.2f, 3.0f, true);
                g.setColour (Colour (0xff1d1e20)); g.strokePath (groove, PathStrokeType (jmax (0.7f, r * 0.03f)));
                g.setColour (juce::Colours::white.withAlpha (0.6f)); g.strokePath (gleam, PathStrokeType (jmax (0.6f, r * 0.025f)));
                const auto rot = AffineTransform::rotation (angle).translated (c);
                Path mark, line;
                mark.startNewSubPath (0.0f, -r * 0.48f); mark.lineTo (0.0f, -r * 0.70f);
                line.startNewSubPath (0.0f, -r * 0.76f); line.lineTo (0.0f, -r * 0.97f);
                g.setColour (juce::Colours::white); g.strokePath (mark, PathStrokeType (jmax (1.4f, r * 0.065f)), rot);
                g.setColour (Colour (0xff0d0e0f)); g.strokePath (line, PathStrokeType (jmax (1.3f, r * 0.06f)), rot);
            }
        }
        else
        {
            const auto col = hot ? Colour (0xffd5342a) : cool ? Colour (0xff232225) : Colour (0xff76737d);
            winged (r * 0.86f, col.darker (0.25f), 0.3f, 1.0f, col);
        }
    }
}

void StructQLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float pos, float startAngle, float endAngle, juce::Slider& slider)
{
    applyTheme (style);
    using namespace juce;
    auto bounds = Rectangle<int> (x, y, width, height).toFloat();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const bool digital = style == DeskStyle::Digital;
    const auto cap = Colour ((uint32) (int64) slider.getProperties().getWithDefault (capColour, (int64) 0xff77746c));

    // footer knob: name and value printed next to it
    const auto name = slider.getProperties()[inlineName].toString();
    if (name.isNotEmpty())
    {
        const auto k = bounds.removeFromLeft (bounds.getHeight());
        if (digital)
        {
            g.setColour (Colour (0xff23282d));
            g.fillEllipse (disc (k.getCentre(), 9.0f));
            g.setColour (Colour (0xff30363b));
            g.drawEllipse (disc (k.getCentre(), 9.0f), 1.0f);
        }
        else
            drawKnob (g, k.getCentre(), 11.0f, angle, cap);
        g.setColour (digital ? Colour (0xff565d63) : shelfInk());
        g.setFont (uiFont (12.5f));
        crispText (g, digital ? name : name + " " + slider.getTextFromValue (slider.getValue()),
                    bounds.withTrimmedLeft (4.0f), Justification::centredLeft);
        return;
    }

    const auto c = bounds.getCentre();
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    g.beginTransparencyLayer (slider.isEnabled() ? 1.0f : 0.35f);
    if (digital)
    {
        const float r = radius - 3.0f, w = jlimit (2.2f, 3.5f, r * 0.11f);
        g.setGradientFill (ColourGradient (Colour (0xff3b4249), c.x, c.y - r * 0.5f, Colour (0xff23282d), c.x, c.y + r, false));
        g.fillEllipse (disc (c, r * 0.8f));
        auto arc = [&] (float a, float b, Colour col)
        {
            Path p;
            p.addCentredArc (c.x, c.y, r, r, 0.0f, a, b, true);
            g.setColour (col);
            g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
        };
        arc (startAngle, endAngle, Colour (0xff0d0f11));
        const float zero = slider.getProperties().contains (bipolar) ? (startAngle + endAngle) * 0.5f : startAngle;
        if (std::abs (angle - zero) > 0.01f)
            arc (jmin (zero, angle), jmax (zero, angle), slider.findColour (Slider::rotarySliderFillColourId));
        pointer (g, c, r, 0.4f, 0.68f, angle, juce::Colours::white, jmax (1.6f, r * 0.08f));
    }
    else
    {
        const float r = (radius - 1.0f) / tickLength;
        g.setColour (Colours::text.withAlpha (0.85f));
        if (style == DeskStyle::ClassA)
            for (int i = 0; i <= 18; ++i)
                g.fillEllipse (disc (polar (c, r * 1.2f, startAngle + (endAngle - startAngle) * (float) i / 18.0f), jmax (1.0f, r * 0.065f)));
        for (int i = 0; i <= 10 && style != DeskStyle::ClassA; ++i)
        {
            const float a = startAngle + (endAngle - startAngle) * (float) i / 10.0f;
            const bool major = i % 5 == 0;
            if (style == DeskStyle::British) { g.fillEllipse (disc (polar (c, r * 1.25f, a), jmax (1.1f, r * 0.085f))); continue; }
            g.drawLine (Line<float> (polar (c, r * 1.17f, a), polar (c, r * (major ? tickLength : 1.27f), a)), major ? 1.5f : 1.0f);
        }
        drawKnob (g, c, r, angle, cap);
    }
    g.endTransparencyLayer();
}

// ------------------------------------------------------------------ buttons
void StructQLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    applyTheme (style);
    const bool lights = ! b.getProperties().contains ("noLight");
    if (b.getProperties().contains (onShelf))
    {
        drawShelfButton (g, b.getLocalBounds().toFloat(), b.getButtonText(), (int) b.getProperties()[onShelf] == 2,
                         lights && b.getToggleState(), b.isEnabled(), highlighted, b.getProperties().contains ("arrow"));
        return;
    }
    drawKey (g, b.getLocalBounds().toFloat(), b.getButtonText(), lights && b.getToggleState(), b.isEnabled(), highlighted, down,
             b.getProperties().contains ("arrow"));
}

void StructQLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool down,
                                       int, int, int, int, juce::ComboBox& box)
{
    applyTheme (style);
    if (box.getProperties().contains (onShelf))
    {
        drawShelfButton (g, juce::Rectangle<int> (width, height).toFloat(), {}, false, false, box.isEnabled(), box.isMouseOver (true), true);
        return;
    }
    drawKey (g, juce::Rectangle<int> (width, height).toFloat(), {}, (bool) box.getProperties().getWithDefault ("lit", false), box.isEnabled(), box.isMouseOver (true), down, true);
}

void StructQLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (1, 0, box.getWidth() - 14, box.getHeight());
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setJustificationType (juce::Justification::centred);
    label.setMinimumHorizontalScale (0.8f);
    label.setFont (uiFont (12.2f).withExtraKerningFactor (0.03f));
}

void StructQLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (Colour (0xff3a4148));
    g.drawRect (0, 0, width, height, 1);
}

juce::Label* StructQLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (uiFont (13.5f));
    l->setBorderSize (juce::BorderSize<int> (0));
    l->setColour (juce::Label::textColourId, findColour (juce::Slider::textBoxTextColourId));
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return l;
}
} // namespace sq
