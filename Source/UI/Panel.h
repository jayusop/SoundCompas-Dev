// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - front-panel hardware look: chassis, rubber buttons, knobs, LEDs, dot-matrix font
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace ui
{
namespace col
{
    const juce::Colour chassisTop { 0xff1c1d21 }, chassisBottom { 0xff0b0c0e }, edge { 0xff2c2e33 };
    const juce::Colour print { 0xffc4c8cf }, printDim { 0xff7d828b }, accent { 0xffffb547 };
    const juce::Colour rubberTop { 0xff34363c }, rubberBottom { 0xff1c1e22 }, rubberEdge { 0xff0a0a0c };
    const juce::Colour ledRed { 0xffff3b30 }, ledGreen { 0xff3dff7a }, ledAmber { 0xffffb020 }, ledBlue { 0xff4fb8ff };
}

juce::Font panelFont (float height, bool bold = true);
void drawLed (juce::Graphics& g, juce::Point<float> c, float r, juce::Colour colour, bool on);
void drawScrew (juce::Graphics& g, juce::Point<float> c, float r);
void drawEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, float height,
                   juce::Justification j = juce::Justification::centred, juce::Colour c = col::print, float kerning = 0.08f);

/** 5 x 8 dot-matrix glyphs (ASCII 32..126); bit 0 of each column byte is the top row. */
const uint8_t* dotGlyph (char c);

/** Draws text as LCD dots. pitch = distance between dot centres. Unlit dots of each character cell are drawn
    as a faint "ghost" so the text reads like a real dot-matrix LCD. Returns the advance width. */
float drawDotText (juce::Graphics& g, const juce::String& text, float x, float y, float pitch, juce::Colour lit,
                   juce::Colour ghost, int maxChars = 64);
float dotTextWidth (int chars, float pitch);

// ---------------------------------------------------------------------------------------------------
/** A rubber key: arrow (left / right), text pill, or the power switch; optional LED. */
class RubberButton : public juce::Button
{
public:
    enum class Kind { Left, Right, Pill, Power };
    RubberButton (Kind k, juce::String capText = {}) : juce::Button (capText), kind (k), cap (std::move (capText)) {}
    void setLed (juce::Colour c) { ledColour = c; hasLed = true; }
    void setLedOn (bool on) { if (on != ledOn) { ledOn = on; repaint(); } }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
private:
    Kind kind;
    juce::String cap;
    juce::Colour ledColour;
    bool hasLed = false, ledOn = false;
};

/** Endless "VALUE" jog dial: drag up/down or turn the mouse wheel. */
class JogDial : public juce::Component
{
public:
    std::function<void (int)> onStep;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    float angle = 0.0f, accum = 0.0f, wheelAccum = 0.0f;
    juce::Point<float> last;
    void step (int n);
};

class PanelLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PanelLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    juce::Font getPopupMenuFont() override { return panelFont (14.0f, false); }
};
} // namespace ui
