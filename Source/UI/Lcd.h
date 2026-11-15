// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - the backlit dot-matrix LCD
#pragma once

#include "Panel.h"
#include "../PluginProcessor.h"

namespace ui
{
enum class Page { Play = 0, Reverb, Chorus, Delay, Eq, Efx, System, kCount };
enum ParamSel { P_Level = 0, P_Pan, P_Reverb, P_Chorus, P_Delay, P_KeyShift, P_MidiCh, P_Variation, P_Instrument, kNumParamSel };

struct UiState
{
    int part = 0;
    Page page = Page::Play;
    int cursor = 0;
    bool all = false;
    int param = P_Level;
    int lcdColour = 0;
    bool power = true;
    double bootStart = -1.0e9; // ms
    juce::String bankName, bankStatus, smfName, overlay;
    bool smfPlaying = false;
    double smfPos = 0, smfLen = 0;
    float meter[sc::kNumParts] {};
    float peak[sc::kNumParts] {};
    int peakHold[sc::kNumParts] {};
    juce::String flash;
    double flashUntil = 0;
};

struct PageField { juce::String label, value; };

/** Labels and formatted values of a menu page (shared by the LCD and the editor's value editing). */
std::vector<PageField> pageFields (Page page, const PanelSnapshot& s, const UiState& u);
const char* pageTitle (Page page);
juce::String partLabel (int part);
juce::String panText (int v);

class LcdDisplay : public juce::Component
{
public:
    void setData (const PanelSnapshot& s, const UiState& u) { snap = s; state = u; repaint(); }
    void paint (juce::Graphics&) override;

    static int numColours() { return 4; }
    static const char* colourName (int i);

private:
    PanelSnapshot snap {};
    UiState state;
    struct Palette { juce::Colour bg0, bg1, lit, ghost, label; };
    static Palette palette (int i);
    void paintPlay (juce::Graphics&, const Palette&);
    void paintPage (juce::Graphics&, const Palette&);
    void paintBoot (juce::Graphics&, const Palette&, double t);
    void label (juce::Graphics&, const Palette&, const juce::String&, float x, float y, float w = 80.0f,
                juce::Justification j = juce::Justification::left);
};
} // namespace ui
