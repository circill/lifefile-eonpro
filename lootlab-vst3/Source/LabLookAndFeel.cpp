#include "LabLookAndFeel.h"
#include "BinaryData.h"

namespace lab::ui
{
namespace
{
    juce::Typeface::Ptr boldFace()
    {
        static auto tf = juce::Typeface::createSystemTypefaceFor (BinaryData::RajdhaniBold_ttf, BinaryData::RajdhaniBold_ttfSize);
        return tf;
    }
    juce::Typeface::Ptr semiFace()
    {
        static auto tf = juce::Typeface::createSystemTypefaceFor (BinaryData::RajdhaniSemiBold_ttf, BinaryData::RajdhaniSemiBold_ttfSize);
        return tf;
    }

    juce::Path silhouette (juce::Rectangle<float> r)
    {
        juce::Path p;
        const float cx = r.getCentreX();
        const float headR = r.getWidth() * 0.2f;
        p.addEllipse (cx - headR, r.getY() + r.getHeight() * 0.12f, headR * 2.0f, headR * 2.25f);
        const float sy = r.getY() + r.getHeight() * 0.58f;
        juce::Path body;
        body.startNewSubPath (r.getX() + r.getWidth() * 0.08f, r.getBottom());
        body.cubicTo (r.getX() + r.getWidth() * 0.08f, sy, cx - headR * 1.4f, sy - headR * 0.2f, cx, sy - headR * 0.25f);
        body.cubicTo (cx + headR * 1.4f, sy - headR * 0.2f, r.getRight() - r.getWidth() * 0.08f, sy, r.getRight() - r.getWidth() * 0.08f, r.getBottom());
        body.closeSubPath();
        p.addPath (body);
        return p;
    }

    void chevron (juce::Graphics& g, juce::Rectangle<float> r, bool pointLeft, juce::Colour c, float thickness)
    {
        juce::Path p;
        const float tipX = pointLeft ? r.getX() : r.getRight();
        const float backX = pointLeft ? r.getRight() : r.getX();
        p.startNewSubPath (backX, r.getY());
        p.lineTo (tipX, r.getCentreY());
        p.lineTo (backX, r.getBottom());
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
    }
}

juce::Font headerFont (float height)
{
    return juce::Font (juce::FontOptions (boldFace()).withHeight (height).withKerningFactor (0.04f));
}

juce::Font bodyFont (float height)
{
    return juce::Font (juce::FontOptions (semiFace()).withHeight (height));
}

//==============================================================================
void drawKeycard (juce::Graphics& g, juce::Rectangle<float> r, const KeycardStyle& s, float glow, bool showText,
                  int highlightSide, bool bigChevrons)
{
    glow = juce::jlimit (0.0f, 1.0f, glow);
    const float corner = r.getHeight() * 0.08f;

    if (glow > 0.01f)
    {
        for (int i = 4; i >= 1; --i)
        {
            const float grow = (float) i * r.getHeight() * 0.045f;
            g.setColour (s.accent.withAlpha (0.07f * glow * (5 - i)));
            g.fillRoundedRectangle (r.expanded (grow), corner + grow);
        }
    }

    // card body
    const auto base = s.base.brighter (0.25f * glow);
    g.setGradientFill (juce::ColourGradient (base.brighter (0.35f), r.getX(), r.getY(),
                                             base.darker (0.45f), r.getRight(), r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);

    // horizontal scan stripes
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        const float step = std::max (2.0f, r.getHeight() / 22.0f);
        for (float y = r.getY() + step * 0.5f; y < r.getBottom(); y += step)
            g.fillRect (r.getX(), y, r.getWidth(), step * 0.45f);
        g.setColour (s.accent.withAlpha (0.10f + 0.15f * glow));
        g.fillRect (r.getX(), r.getY() + r.getHeight() * 0.12f, r.getWidth(), std::max (1.0f, r.getHeight() * 0.025f));
        g.fillRect (r.getX(), r.getBottom() - r.getHeight() * 0.15f, r.getWidth(), std::max (1.0f, r.getHeight() * 0.025f));
    }

    g.setColour (s.accent.withAlpha (0.55f + 0.45f * glow));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, std::max (1.0f, r.getHeight() * 0.025f));

    // chevrons (the mode arrows)
    const float chH = r.getHeight() * (bigChevrons ? 0.46f : 0.36f), chW = chH * 0.42f;
    const float th = std::max (1.2f, r.getHeight() * (bigChevrons ? 0.05f : 0.035f));
    const auto chevCol = s.accent.withAlpha (0.65f + 0.35f * glow);
    for (int side = -1; side <= 1; side += 2)
    {
        const bool hot = highlightSide == side;
        if (hot)
        {
            auto zone = side < 0 ? r.withWidth (r.getWidth() * 0.3f) : r.withTrimmedLeft (r.getWidth() * 0.7f);
            g.setColour (s.accent.withAlpha (0.18f));
            g.fillRoundedRectangle (zone.reduced (2.0f), corner);
        }
        for (int i = 0; i < 2; ++i)
        {
            const float off = r.getWidth() * (0.07f + 0.075f * (float) i);
            const auto c = (hot ? juce::Colours::white : chevCol).withMultipliedAlpha (i == 0 ? 1.0f : 0.6f);
            if (side < 0) chevron (g, { r.getX() + off, r.getCentreY() - chH * 0.5f, chW, chH }, true, c, th * (hot ? 1.3f : 1.0f));
            else          chevron (g, { r.getRight() - off - chW, r.getCentreY() - chH * 0.5f, chW, chH }, false, c, th * (hot ? 1.3f : 1.0f));
        }
    }

    // centre access panel
    auto panel = r.withSizeKeepingCentre (r.getWidth() * 0.36f, r.getHeight() * 0.84f);
    g.setGradientFill (juce::ColourGradient (s.base.brighter (0.55f + 0.3f * glow), panel.getX(), panel.getY(),
                                             s.base.brighter (0.15f), panel.getX(), panel.getBottom(), false));
    g.fillRoundedRectangle (panel, corner * 0.7f);
    g.setColour (s.accent.withAlpha (0.85f));
    g.drawRoundedRectangle (panel, corner * 0.7f, std::max (1.0f, r.getHeight() * 0.02f));

    auto inner = panel.reduced (panel.getWidth() * 0.12f, panel.getHeight() * 0.06f);
    if (showText && r.getHeight() > 34.0f)
    {
        auto textArea = inner.removeFromTop (inner.getHeight() * 0.2f);
        g.setColour (juce::Colours::white.withAlpha (0.92f));
        g.setFont (headerFont (textArea.getHeight() * 0.95f));
        g.drawFittedText ("LAB ACCESS", textArea.toNearestInt(), juce::Justification::centred, 1, 0.5f);
    }
    auto sil = inner.withSizeKeepingCentre (inner.getWidth() * 0.9f, inner.getHeight() * 0.86f);
    g.setColour (s.base.darker (0.55f).withAlpha (0.92f));
    g.fillPath (silhouette (sil));
    g.setColour (juce::Colours::white.withAlpha (0.08f + 0.12f * glow));
    g.fillRect (panel.reduced (2.0f).removeFromTop (panel.getHeight() * 0.07f));
}

void drawInventoryArea (juce::Graphics& g, juce::Rectangle<float> r, float cellSize, bool drawGrid)
{
    g.setColour (col::panel);
    g.fillRect (r);
    if (! drawGrid) return;
    g.setColour (col::cellLine);
    for (float x = r.getX() + cellSize; x < r.getRight(); x += cellSize)
        g.fillRect (x, r.getY(), 1.0f, r.getHeight());
    for (float y = r.getY() + cellSize; y < r.getBottom(); y += cellSize)
        g.fillRect (r.getX(), y, r.getWidth(), 1.0f);
}

void drawItemCell (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour rarity, float strip01, bool highlighted)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x46a7afb5), r.getX(), r.getY(),
                                             juce::Colour (0x2a6c7378), r.getX(), r.getBottom(), false));
    g.fillRect (r);
    g.setColour (juce::Colour (0x22ffffff));
    g.drawRect (r, 1.0f);

    if (strip01 > 0.0f)
    {
        auto strip = r.reduced (1.0f).removeFromBottom (std::max (3.0f, r.getHeight() * 0.07f));
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (strip);
        g.setColour (rarity);
        g.fillRect (strip.withWidth (strip.getWidth() * juce::jlimit (0.0f, 1.0f, strip01)));
    }

    if (highlighted)
    {
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.drawRect (r, 1.6f);
    }
}

void drawSlotBadge (juce::Graphics& g, juce::Rectangle<float> slot, int number)
{
    auto b = juce::Rectangle<float> (slot.getRight() - 17.0f, slot.getY() - 4.0f, 19.0f, 19.0f);
    g.setColour (juce::Colours::black);
    g.fillRect (b);
    g.setColour (juce::Colours::white);
    g.drawRect (b, 1.5f);
    g.setFont (headerFont (16.0f));
    g.drawText (juce::String (number), b, juce::Justification::centred);
}

//==============================================================================
LabLookAndFeel::LabLookAndFeel()
{
    setDefaultSansSerifTypeface (semiFace());
    setColour (juce::BubbleComponent::backgroundColourId, col::header);
    setColour (juce::BubbleComponent::outlineColourId, col::cyan);
    setColour (juce::TooltipWindow::textColourId, col::text);
}

void LabLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                       float startAngle, float endAngle, juce::Slider& s)
{
    const auto accent = juce::Colour ((juce::uint32) (juce::int64) s.getProperties().getWithDefault ("accent", (juce::int64) col::cyan.getARGB()));
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const bool hot = s.isMouseOverOrDragging();
    const bool enabled = s.isEnabled();

    const float size = (float) std::min (w, h);
    auto slot = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).withSizeKeepingCentre (size, size);

    const float strip = bipolar ? std::abs (pos - 0.5f) * 2.0f : pos;
    drawItemCell (g, slot, accent.withMultipliedSaturation (enabled ? 1.0f : 0.2f), std::max (strip, 0.001f), hot);

    // faint 2x2 item grid inside the slot
    g.setColour (juce::Colour (0x10ffffff));
    g.fillRect (slot.getCentreX(), slot.getY() + 2, 1.0f, slot.getHeight() - 4);
    g.fillRect (slot.getX() + 2, slot.getCentreY(), slot.getWidth() - 4, 1.0f);

    auto ring = slot.reduced (size * 0.17f).translated (0.0f, -size * 0.04f);
    const float radius = ring.getWidth() * 0.5f;
    const float thick = std::max (3.0f, size * 0.055f);
    const auto c = ring.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);

    juce::Path track;
    track.addCentredArc (c.x, c.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

    const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    if (std::abs (angle - from) > 0.001f)
    {
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, radius, radius, 0.0f, std::min (from, angle), std::max (from, angle), true);
        const auto a = enabled ? accent : col::grey.withAlpha (0.5f);
        g.setColour (a.withAlpha (0.25f));
        g.strokePath (arc, juce::PathStrokeType (thick * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        g.setColour (a);
        g.strokePath (arc, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    }

    // cap
    const float capR = radius * 0.62f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a4045), c.x, c.y - capR,
                                             juce::Colour (0xff121517), c.x, c.y + capR, false));
    g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
    g.setColour (juce::Colour (0x40ffffff));
    g.drawEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f, 1.0f);

    juce::Path tick;
    tick.addRoundedRectangle (-1.5f, -capR + 2.0f, 3.0f, capR * 0.55f, 1.5f);
    g.setColour (enabled ? juce::Colours::white : col::grey);
    g.fillPath (tick, juce::AffineTransform::rotation (angle).translated (c.x, c.y));

    // stack-count style value readout
    g.setFont (headerFont (std::max (11.0f, size * 0.15f)));
    g.setColour (juce::Colours::white.withAlpha (enabled ? 0.95f : 0.5f));
    auto txt = slot.reduced (size * 0.05f, 0).withTrimmedBottom (size * 0.08f).removeFromBottom (size * 0.2f);
    g.drawText (s.getTextFromValue (s.getValue()), txt, juce::Justification::centredRight);
}

void LabLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    const auto style = b.getProperties().getWithDefault ("style", "power").toString();
    const auto accent = juce::Colour ((juce::uint32) (juce::int64) b.getProperties().getWithDefault ("accent", (juce::int64) col::cyan.getARGB()));
    const bool on = b.getToggleState();
    auto r = b.getLocalBounds().toFloat();

    if (style == "power")
    {
        auto box = r.withSizeKeepingCentre (std::min (r.getWidth(), r.getHeight()), std::min (r.getWidth(), r.getHeight())).reduced (3.0f);
        g.setColour (highlighted ? juce::Colour (0x30ffffff) : juce::Colour (0x00000000));
        g.fillRect (box);
        if (on)
        {
            // lit power glyph
            const auto cc = box.getCentre();
            const float rad = box.getWidth() * 0.34f;
            juce::Path p;
            p.addCentredArc (cc.x, cc.y + 1.0f, rad, rad, 0.0f, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
            g.setColour (accent.withAlpha (0.35f));
            g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (accent);
            g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawLine (cc.x, cc.y - rad - 1.5f, cc.x, cc.y - 1.0f, 2.2f);
        }
        else
        {
            // the inventory "X"
            auto x = box.reduced (box.getWidth() * 0.22f);
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawLine ({ x.getTopLeft(), x.getBottomRight() }, 2.6f);
            g.drawLine ({ x.getTopRight(), x.getBottomLeft() }, 2.6f);
        }
        return;
    }

    // hotbar toggle: an item slot with a label that lights up
    drawItemCell (g, r.reduced (1.0f), accent, on ? 1.0f : 0.0001f, highlighted);
    if (on)
    {
        g.setColour (accent.withAlpha (0.22f));
        g.fillRect (r.reduced (3.0f));
    }
    g.setColour (on ? juce::Colours::white : col::textDim);
    g.setFont (headerFont (r.getHeight() * 0.27f));
    g.drawFittedText (b.getButtonText(), r.reduced (4.0f).toNearestInt(), juce::Justification::centred, 2);
}

void LabLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    drawItemCell (g, r, col::cyan, down ? 1.0f : 0.0001f, highlighted);
    if (down) { g.setColour (col::cyan.withAlpha (0.25f)); g.fillRect (r.reduced (2.0f)); }
}

void LabLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool)
{
    g.setColour (highlighted ? juce::Colours::white : col::textDim);
    g.setFont (headerFont ((float) b.getHeight() * 0.27f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4), juce::Justification::centred, 2);
}

void LabLookAndFeel::drawBubble (juce::Graphics& g, juce::BubbleComponent&, const juce::Point<float>&, const juce::Rectangle<float>& body)
{
    g.setColour (col::header);
    g.fillRect (body);
    g.setColour (col::cyan);
    g.fillRect (body.withHeight (2.0f).withY (body.getBottom() - 2.0f));
}
} // namespace lab::ui
