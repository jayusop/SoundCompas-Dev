// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "Panel.h"

namespace ui
{
juce::Font panelFont (float height, bool bold)
{
    return juce::Font (juce::FontOptions().withHeight (height).withStyle (bold ? "Bold" : "Regular"));
}

void drawLed (juce::Graphics& g, juce::Point<float> c, float r, juce::Colour colour, bool on)
{
    // bezel
    g.setColour (juce::Colour (0xff050506));
    g.fillEllipse (c.x - r - 1.5f, c.y - r - 1.5f, (r + 1.5f) * 2, (r + 1.5f) * 2);
    if (on)
    {
        juce::ColourGradient glow (colour.withAlpha (0.55f), c.x, c.y, colour.withAlpha (0.0f), c.x + r * 4.0f, c.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (c.x - r * 4, c.y - r * 4, r * 8, r * 8);
        juce::ColourGradient body (colour.brighter (0.9f), c.x - r * 0.3f, c.y - r * 0.4f, colour, c.x + r, c.y + r, true);
        g.setGradientFill (body);
    }
    else
    {
        juce::ColourGradient body (colour.withMultipliedBrightness (0.32f).withMultipliedSaturation (0.7f), c.x - r * 0.3f, c.y - r * 0.4f,
                                   colour.withMultipliedBrightness (0.14f), c.x + r, c.y + r, true);
        g.setGradientFill (body);
    }
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.6f : 0.12f));
    g.fillEllipse (c.x - r * 0.55f, c.y - r * 0.65f, r * 0.6f, r * 0.45f);
}

void drawScrew (juce::Graphics& g, juce::Point<float> c, float r)
{
    juce::ColourGradient grad (juce::Colour (0xff4a4d53), c.x - r, c.y - r, juce::Colour (0xff141518), c.x + r, c.y + r, false);
    g.setGradientFill (grad);
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    g.setColour (juce::Colour (0xff070708));
    g.drawEllipse (c.x - r, c.y - r, r * 2, r * 2, 0.8f);
    g.setColour (juce::Colour (0xff0c0c0e));
    juce::Path cross;
    cross.addRectangle (-r * 0.62f, -r * 0.1f, r * 1.24f, r * 0.2f);
    cross.addRectangle (-r * 0.1f, -r * 0.62f, r * 0.2f, r * 1.24f);
    g.fillPath (cross, juce::AffineTransform::rotation (0.6f).translated (c.x, c.y));
}

void drawEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, float height, juce::Justification j,
                   juce::Colour c, float kerning)
{
    auto f = panelFont (height);
    f.setExtraKerningFactor (kerning);
    g.setFont (f);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawText (text, area.translated (0.0f, 1.0f), j, false);
    g.setColour (c);
    g.drawText (text, area, j, false);
}

// ---------------------------------------------------------------------------------------------------
//  5x8 font (classic HD44780-style shapes), columns, LSB = top row
// ---------------------------------------------------------------------------------------------------
static const uint8_t kFont[95][5] = {
    { 0x00,0x00,0x00,0x00,0x00 }, { 0x00,0x00,0x5F,0x00,0x00 }, { 0x00,0x07,0x00,0x07,0x00 }, { 0x14,0x7F,0x14,0x7F,0x14 },
    { 0x24,0x2A,0x7F,0x2A,0x12 }, { 0x23,0x13,0x08,0x64,0x62 }, { 0x36,0x49,0x55,0x22,0x50 }, { 0x00,0x05,0x03,0x00,0x00 },
    { 0x00,0x1C,0x22,0x41,0x00 }, { 0x00,0x41,0x22,0x1C,0x00 }, { 0x14,0x08,0x3E,0x08,0x14 }, { 0x08,0x08,0x3E,0x08,0x08 },
    { 0x00,0x50,0x30,0x00,0x00 }, { 0x08,0x08,0x08,0x08,0x08 }, { 0x00,0x60,0x60,0x00,0x00 }, { 0x20,0x10,0x08,0x04,0x02 },
    { 0x3E,0x51,0x49,0x45,0x3E }, { 0x00,0x42,0x7F,0x40,0x00 }, { 0x42,0x61,0x51,0x49,0x46 }, { 0x21,0x41,0x45,0x4B,0x31 },
    { 0x18,0x14,0x12,0x7F,0x10 }, { 0x27,0x45,0x45,0x45,0x39 }, { 0x3C,0x4A,0x49,0x49,0x30 }, { 0x01,0x71,0x09,0x05,0x03 },
    { 0x36,0x49,0x49,0x49,0x36 }, { 0x06,0x49,0x49,0x29,0x1E }, { 0x00,0x36,0x36,0x00,0x00 }, { 0x00,0x56,0x36,0x00,0x00 },
    { 0x08,0x14,0x22,0x41,0x00 }, { 0x14,0x14,0x14,0x14,0x14 }, { 0x00,0x41,0x22,0x14,0x08 }, { 0x02,0x01,0x51,0x09,0x06 },
    { 0x32,0x49,0x79,0x41,0x3E }, { 0x7E,0x11,0x11,0x11,0x7E }, { 0x7F,0x49,0x49,0x49,0x36 }, { 0x3E,0x41,0x41,0x41,0x22 },
    { 0x7F,0x41,0x41,0x22,0x1C }, { 0x7F,0x49,0x49,0x49,0x41 }, { 0x7F,0x09,0x09,0x09,0x01 }, { 0x3E,0x41,0x49,0x49,0x7A },
    { 0x7F,0x08,0x08,0x08,0x7F }, { 0x00,0x41,0x7F,0x41,0x00 }, { 0x20,0x40,0x41,0x3F,0x01 }, { 0x7F,0x08,0x14,0x22,0x41 },
    { 0x7F,0x40,0x40,0x40,0x40 }, { 0x7F,0x02,0x0C,0x02,0x7F }, { 0x7F,0x04,0x08,0x10,0x7F }, { 0x3E,0x41,0x41,0x41,0x3E },
    { 0x7F,0x09,0x09,0x09,0x06 }, { 0x3E,0x41,0x51,0x21,0x5E }, { 0x7F,0x09,0x19,0x29,0x46 }, { 0x46,0x49,0x49,0x49,0x31 },
    { 0x01,0x01,0x7F,0x01,0x01 }, { 0x3F,0x40,0x40,0x40,0x3F }, { 0x1F,0x20,0x40,0x20,0x1F }, { 0x3F,0x40,0x38,0x40,0x3F },
    { 0x63,0x14,0x08,0x14,0x63 }, { 0x07,0x08,0x70,0x08,0x07 }, { 0x61,0x51,0x49,0x45,0x43 }, { 0x00,0x7F,0x41,0x41,0x00 },
    { 0x02,0x04,0x08,0x10,0x20 }, { 0x00,0x41,0x41,0x7F,0x00 }, { 0x04,0x02,0x01,0x02,0x04 }, { 0x40,0x40,0x40,0x40,0x40 },
    { 0x00,0x01,0x02,0x04,0x00 }, { 0x20,0x54,0x54,0x54,0x78 }, { 0x7F,0x48,0x44,0x44,0x38 }, { 0x38,0x44,0x44,0x44,0x20 },
    { 0x38,0x44,0x44,0x48,0x7F }, { 0x38,0x54,0x54,0x54,0x18 }, { 0x08,0x7E,0x09,0x01,0x02 }, { 0x18,0xA4,0xA4,0xA4,0x7C },
    { 0x7F,0x08,0x04,0x04,0x78 }, { 0x00,0x44,0x7D,0x40,0x00 }, { 0x40,0x80,0x84,0x7D,0x00 }, { 0x7F,0x10,0x28,0x44,0x00 },
    { 0x00,0x41,0x7F,0x40,0x00 }, { 0x7C,0x04,0x18,0x04,0x78 }, { 0x7C,0x08,0x04,0x04,0x78 }, { 0x38,0x44,0x44,0x44,0x38 },
    { 0xFC,0x24,0x24,0x24,0x18 }, { 0x18,0x24,0x24,0x18,0xFC }, { 0x7C,0x08,0x04,0x04,0x08 }, { 0x48,0x54,0x54,0x54,0x20 },
    { 0x04,0x3F,0x44,0x40,0x20 }, { 0x3C,0x40,0x40,0x20,0x7C }, { 0x1C,0x20,0x40,0x20,0x1C }, { 0x3C,0x40,0x30,0x40,0x3C },
    { 0x44,0x28,0x10,0x28,0x44 }, { 0x1C,0xA0,0xA0,0xA0,0x7C }, { 0x44,0x64,0x54,0x4C,0x44 }, { 0x00,0x08,0x36,0x41,0x00 },
    { 0x00,0x00,0x7F,0x00,0x00 }, { 0x00,0x41,0x36,0x08,0x00 }, { 0x08,0x04,0x08,0x10,0x08 } };

const uint8_t* dotGlyph (char c)
{
    const int i = (unsigned char) c;
    return kFont[(i >= 32 && i <= 126) ? i - 32 : 0];
}

float dotTextWidth (int chars, float pitch) { return (float) chars * 6.0f * pitch - pitch; }

float drawDotText (juce::Graphics& g, const juce::String& text, float x, float y, float pitch, juce::Colour lit, juce::Colour ghost, int maxChars)
{
    const float d = pitch * 0.82f; // dot size
    const int n = std::min (maxChars, text.length());
    juce::RectangleList<float> on, off;
    for (int ci = 0; ci < n; ++ci)
    {
        const auto ch = (char) juce::jlimit (32, 126, (int) text[ci]);
        const uint8_t* gl = dotGlyph (ch);
        const float cx = x + (float) ci * 6.0f * pitch;
        for (int col = 0; col < 5; ++col)
            for (int row = 0; row < 8; ++row)
            {
                const juce::Rectangle<float> r (cx + (float) col * pitch, y + (float) row * pitch, d, d);
                if ((gl[col] >> row) & 1) on.add (r);
                else if (! ghost.isTransparent()) off.add (r);
            }
    }
    if (! ghost.isTransparent()) { g.setColour (ghost); g.fillRectList (off); }
    g.setColour (lit);
    g.fillRectList (on);
    return dotTextWidth (n, pitch);
}

// ---------------------------------------------------------------------------------------------------
void RubberButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto b = getLocalBounds().toFloat().reduced (1.5f);
    if (kind == Kind::Power) b = b.withSizeKeepingCentre (b.getWidth(), b.getHeight());
    const float rad = kind == Kind::Pill ? b.getHeight() * 0.32f : 5.0f;

    // well / shadow
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.fillRoundedRectangle (b.translated (0.0f, 1.6f).expanded (0.8f), rad + 1.0f);

    auto capRect = down ? b.translated (0.0f, 1.0f).reduced (0.4f) : b;
    juce::ColourGradient grad (down ? col::rubberBottom : col::rubberTop, capRect.getX(), capRect.getY(),
                               down ? col::rubberTop.darker (0.3f) : col::rubberBottom, capRect.getX(), capRect.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (capRect, rad);
    if (highlighted && ! down)
    {
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        g.fillRoundedRectangle (capRect, rad);
    }
    g.setColour (juce::Colours::white.withAlpha (down ? 0.03f : 0.09f));
    g.drawRoundedRectangle (capRect.reduced (0.6f).withTrimmedBottom (capRect.getHeight() * 0.5f), rad, 0.8f);
    g.setColour (col::rubberEdge);
    g.drawRoundedRectangle (capRect, rad, 1.0f);

    const auto c = capRect.getCentre();
    const juce::Colour glyph = col::print.withAlpha (isEnabled() ? 0.92f : 0.4f);
    if (kind == Kind::Left || kind == Kind::Right)
    {
        const float s = std::min (capRect.getWidth(), capRect.getHeight()) * 0.2f;
        juce::Path tri;
        if (kind == Kind::Left) tri.addTriangle (c.x - s, c.y, c.x + s * 0.8f, c.y - s, c.x + s * 0.8f, c.y + s);
        else tri.addTriangle (c.x + s, c.y, c.x - s * 0.8f, c.y - s, c.x - s * 0.8f, c.y + s);
        g.setColour (glyph);
        g.fillPath (tri);
    }
    else if (kind == Kind::Power)
    {
        const float r = std::min (capRect.getWidth(), capRect.getHeight()) * 0.2f;
        juce::Path arc;
        arc.addCentredArc (c.x, c.y + 1.0f, r, r, 0.0f, 0.7f, juce::MathConstants<float>::twoPi - 0.7f, true);
        g.setColour (glyph);
        g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawLine (c.x, c.y - r - 1.5f, c.x, c.y + 1.0f, 1.8f);
    }
    else if (capRect.getHeight() > 10.0f && capRect.getWidth() > 10.0f && cap.isNotEmpty())
    {
        auto f = panelFont (std::min (11.0f, capRect.getHeight() * 0.42f));
        f.setExtraKerningFactor (0.06f);
        g.setFont (f);
        g.setColour (glyph);
        g.drawText (this->cap, capRect.reduced (3.0f, 0.0f), juce::Justification::centred, false);
    }

    if (hasLed)
    {
        const float r = 2.6f;
        drawLed (g, { capRect.getRight() - 7.0f, capRect.getY() + 6.5f }, r, ledColour, ledOn);
    }
}

// ---------------------------------------------------------------------------------------------------
void JogDial::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (3.0f);
    const float d = std::min (b.getWidth(), b.getHeight());
    b = b.withSizeKeepingCentre (d, d);
    const auto c = b.getCentre();
    const float r = d * 0.5f;

    // recess
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillEllipse (b.expanded (2.5f).translated (0.0f, 1.5f));
    // rubber grip ring with notches
    juce::ColourGradient ring (juce::Colour (0xff2a2c31), c.x, b.getY(), juce::Colour (0xff0d0e10), c.x, b.getBottom(), false);
    g.setGradientFill (ring);
    g.fillEllipse (b);
    g.setColour (juce::Colour (0xff060607));
    for (int i = 0; i < 48; ++i)
    {
        const float a = angle + (float) i * juce::MathConstants<float>::twoPi / 48.0f;
        const juce::Point<float> p0 (c.x + std::sin (a) * r * 0.86f, c.y - std::cos (a) * r * 0.86f);
        const juce::Point<float> p1 (c.x + std::sin (a) * r * 0.99f, c.y - std::cos (a) * r * 0.99f);
        g.drawLine ({ p0, p1 }, 1.4f);
    }
    // cap
    auto capR = r * 0.8f;
    juce::ColourGradient cap (juce::Colour (0xff3c3f45), c.x - capR * 0.5f, c.y - capR * 0.7f, juce::Colour (0xff141518), c.x + capR * 0.6f, c.y + capR, true);
    g.setGradientFill (cap);
    g.fillEllipse (c.x - capR, c.y - capR, capR * 2, capR * 2);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawEllipse (c.x - capR + 1, c.y - capR + 1, capR * 2 - 2, capR * 2 - 2, 1.0f);
    // concentric machining
    for (int i = 1; i < 7; ++i)
    {
        g.setColour (juce::Colours::white.withAlpha (0.012f + 0.004f * (float) (i & 1)));
        const float rr = capR * (float) i / 7.0f;
        g.drawEllipse (c.x - rr, c.y - rr, rr * 2, rr * 2, 0.7f);
    }
    // finger dimple
    const float dr = capR * 0.17f, dd = capR * 0.58f;
    const juce::Point<float> dc (c.x + std::sin (angle) * dd, c.y - std::cos (angle) * dd);
    juce::ColourGradient dim (juce::Colour (0xff08090a), dc.x - dr * 0.4f, dc.y - dr * 0.4f, juce::Colour (0xff2c2e33), dc.x + dr, dc.y + dr, true);
    g.setGradientFill (dim);
    g.fillEllipse (dc.x - dr, dc.y - dr, dr * 2, dr * 2);
}

void JogDial::step (int n)
{
    if (n == 0) return;
    angle += (float) n * 0.13f;
    repaint();
    if (onStep) onStep (n);
}

void JogDial::mouseDown (const juce::MouseEvent& e) { last = e.position; accum = 0.0f; }

void JogDial::mouseDrag (const juce::MouseEvent& e)
{
    // circular drag around the centre turns the dial; plain vertical drag also works
    const auto c = getLocalBounds().toFloat().getCentre();
    const auto a0 = std::atan2 (last.x - c.x, c.y - last.y), a1 = std::atan2 (e.position.x - c.x, c.y - e.position.y);
    float da = a1 - a0;
    if (da > juce::MathConstants<float>::pi) da -= juce::MathConstants<float>::twoPi;
    if (da < -juce::MathConstants<float>::pi) da += juce::MathConstants<float>::twoPi;
    const float dist = e.position.getDistanceFrom (c);
    float amount = dist > (float) getWidth() * 0.18f ? da * 9.0f : 0.0f;
    amount += (last.y - e.position.y) * 0.12f;
    last = e.position;
    accum += amount;
    const int n = (int) accum;
    accum -= (float) n;
    step (n);
}

void JogDial::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    wheelAccum += (w.isReversed ? -w.deltaY : w.deltaY) * 12.0f;
    const int n = (int) wheelAccum;
    wheelAccum -= (float) n;
    step (n);
}

// ---------------------------------------------------------------------------------------------------
PanelLookAndFeel::PanelLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff17181b));
    setColour (juce::PopupMenu::textColourId, col::print);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent.withAlpha (0.85f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void PanelLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&)
{
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float d = std::min (b.getWidth(), b.getHeight());
    b = b.withSizeKeepingCentre (d, d);
    const auto c = b.getCentre();
    const float r = d * 0.5f;
    const float ang = start + pos * (end - start);

    // scale ticks (0..10) printed on the panel
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (float) i / 10.0f * (end - start);
        const float r0 = r * 1.0f, r1 = r * (i % 5 == 0 ? 1.16f : 1.1f);
        g.setColour (col::printDim.withAlpha (i % 5 == 0 ? 0.95f : 0.6f));
        g.drawLine (c.x + std::sin (a) * r0, c.y - std::cos (a) * r0, c.x + std::sin (a) * r1, c.y - std::cos (a) * r1, i % 5 == 0 ? 1.6f : 1.0f);
    }
    // shadow + knurled skirt
    const float kr = r * 0.9f;
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillEllipse (c.x - kr - 2, c.y - kr, kr * 2 + 4, kr * 2 + 5);
    juce::ColourGradient skirt (juce::Colour (0xff2e3035), c.x, c.y - kr, juce::Colour (0xff0b0c0d), c.x, c.y + kr, false);
    g.setGradientFill (skirt);
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
    g.setColour (juce::Colour (0xff050506));
    for (int i = 0; i < 40; ++i)
    {
        const float a = ang + (float) i * juce::MathConstants<float>::twoPi / 40.0f;
        g.drawLine (c.x + std::sin (a) * kr * 0.84f, c.y - std::cos (a) * kr * 0.84f, c.x + std::sin (a) * kr, c.y - std::cos (a) * kr, 1.2f);
    }
    // metal cap
    const float cr = kr * 0.74f;
    juce::ColourGradient cap (juce::Colour (0xff5a5e66), c.x - cr * 0.6f, c.y - cr * 0.8f, juce::Colour (0xff15161a), c.x + cr * 0.7f, c.y + cr, true);
    g.setGradientFill (cap);
    g.fillEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2);
    for (int i = 1; i < 9; ++i)
    {
        g.setColour (juce::Colours::white.withAlpha (0.018f));
        const float rr = cr * (float) i / 9.0f;
        g.drawEllipse (c.x - rr, c.y - rr, rr * 2, rr * 2, 0.6f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2, 1.0f);
    // pointer
    g.setColour (juce::Colours::white.withAlpha (0.92f));
    g.drawLine (c.x + std::sin (ang) * cr * 0.25f, c.y - std::cos (ang) * cr * 0.25f, c.x + std::sin (ang) * kr * 0.95f,
                c.y - std::cos (ang) * kr * 0.95f, 2.4f);
}
} // namespace ui
