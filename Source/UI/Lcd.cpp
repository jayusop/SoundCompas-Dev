// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "Lcd.h"
#include "../Engine/Effects.h"
#include "../Engine/GMNames.h"
#include "../Engine/InsertionFX.h"

namespace ui
{
using sc::kNumParts;

const char* LcdDisplay::colourName (int i)
{
    static const char* n[] = { "AMBER", "ICE BLUE", "GREEN", "WHITE" };
    return n[juce::jlimit (0, 3, i)];
}

LcdDisplay::Palette LcdDisplay::palette (int i)
{
    switch (juce::jlimit (0, 3, i))
    {
        case 1: return { juce::Colour (0xff06131c), juce::Colour (0xff0b2230), juce::Colour (0xff9be8ff), juce::Colour (0x1a9be8ff), juce::Colour (0xaa7fd4f0) };
        case 2: return { juce::Colour (0xff0a1406), juce::Colour (0xff12240b), juce::Colour (0xffbaff73), juce::Colour (0x18baff73), juce::Colour (0xaa9fe060) };
        case 3: return { juce::Colour (0xff0d0f12), juce::Colour (0xff1a1e24), juce::Colour (0xffeef4ff), juce::Colour (0x16eef4ff), juce::Colour (0xaac9d3e0) };
        default: return { juce::Colour (0xff160b02), juce::Colour (0xff2a1704), juce::Colour (0xffffbb4d), juce::Colour (0x1cffbb4d), juce::Colour (0xaaf0a040) };
    }
}

juce::String partLabel (int part)
{
    return juce::String::charToString ((juce::juce_wchar) ('A' + part / 16)) + juce::String (part % 16 + 1).paddedLeft ('0', 2);
}

juce::String panText (int v)
{
    if (v == 64) return "  C";
    return (v < 64 ? "L" : "R") + juce::String (std::abs (v - 64)).paddedLeft (' ', 2);
}

static juce::String num3 (int v) { return juce::String (v).paddedLeft (' ', 3); }
static juce::String signedText (int v) { return (v > 0 ? "+" : (v < 0 ? "-" : " ")) + juce::String (std::abs (v)); }

const char* pageTitle (Page p)
{
    switch (p)
    {
        case Page::Reverb: return "REVERB";
        case Page::Chorus: return "CHORUS";
        case Page::Delay: return "DELAY";
        case Page::Eq: return "EQUALIZER";
        case Page::Efx: return "INSERTION EFX";
        case Page::System: return "SYSTEM";
        case Page::Play: case Page::kCount: default: return "PLAY";
    }
}

std::vector<PageField> pageFields (Page page, const PanelSnapshot& s, const UiState& u)
{
    std::vector<PageField> f;
    switch (page)
    {
        case Page::Reverb:
        {
            const auto& r = s.reverb;
            f = { { "TYPE", sc::reverbTypeName (r.macro) }, { "CHARACTER", juce::String (r.character) }, { "PRE-LPF", juce::String (r.preLpf) },
                  { "LEVEL", num3 (r.level) }, { "TIME", num3 (r.time) }, { "DELAY FB", num3 (r.delayFeedback) },
                  { "PRE-DELAY", juce::String (r.preDelay) + "ms" } };
            break;
        }
        case Page::Chorus:
        {
            const auto& c = s.chorus;
            f = { { "TYPE", sc::chorusTypeName (c.macro) }, { "PRE-LPF", juce::String (c.preLpf) }, { "LEVEL", num3 (c.level) },
                  { "FEEDBACK", num3 (c.feedback) }, { "DELAY", num3 (c.delay) }, { "RATE", num3 (c.rate) }, { "DEPTH", num3 (c.depth) },
                  { "SEND REV", num3 (c.toReverb) }, { "SEND DLY", num3 (c.toDelay) } };
            break;
        }
        case Page::Delay:
        {
            const auto& d = s.delay;
            f = { { "TYPE", sc::delayTypeName (d.macro) }, { "PRE-LPF", juce::String (d.preLpf) },
                  { "TIME C", juce::String (sc::GSDelay::timeMs (d.timeCenter), d.timeCenter < 35 ? 1 : 0) + "ms" },
                  { "RATIO L", juce::String (d.ratioLeft * 4) + "%" }, { "RATIO R", juce::String (d.ratioRight * 4) + "%" },
                  { "LEVEL C", num3 (d.levelCenter) }, { "LEVEL L", num3 (d.levelLeft) }, { "LEVEL R", num3 (d.levelRight) },
                  { "LEVEL", num3 (d.level) }, { "FEEDBACK", signedText ((d.feedback - 64) * 98 / 64) + "%" }, { "SEND REV", num3 (d.toReverb) } };
            break;
        }
        case Page::Eq:
        {
            const auto& q = s.eq;
            f = { { "LOW FREQ", q.lowFreq ? "400Hz" : "200Hz" }, { "LOW GAIN", signedText (q.lowGain - 64) + "dB" },
                  { "HIGH FREQ", q.highFreq ? "6kHz" : "3kHz" }, { "HIGH GAIN", signedText (q.highGain - 64) + "dB" } };
            break;
        }
        case Page::Efx:
        {
            const auto& e = s.efx;
            const auto& inf = sc::InsertionFX::info (e.type);
            f.push_back ({ "TYPE", inf.name });
            f.push_back ({ "PART " + partLabel (u.part), s.part[u.part].efx ? "ON" : "OFF" });
            for (int i = 0; i < 4; ++i)
                f.push_back ({ juce::String (*inf.paramNames[i] ? inf.paramNames[i] : "---").toUpperCase(), *inf.paramNames[i] ? num3 (e.param[i]) : juce::String ("---") });
            f.push_back ({ "SEND REV", num3 (e.toReverb) });
            f.push_back ({ "SEND CHO", num3 (e.toChorus) });
            f.push_back ({ "SEND DLY", num3 (e.toDelay) });
            f.push_back ({ "LEVEL", num3 (e.param[19]) });
            break;
        }
        case Page::System:
            f = { { "MODE", sc::Synth::modeName (s.mode) },
                  { "RX PORT", juce::String::charToString ((juce::juce_wchar) ('A' + s.inputPort)) },
                  { "POLYPHONY", juce::String (s.polyphony) },
                  { "LCD", LcdDisplay::colourName (u.lcdColour) },
                  { "MASTER VOL", num3 (s.masterVolume) },
                  { "MASTER KEY", signedText (s.masterKeyShift) },
                  { "MASTER TUNE", signedText ((int) std::lround (s.masterTune)) + "c" },
                  { "BANK", u.bankName.toUpperCase().substring (0, 16) },
                  { "REALISM", sc::Synth::realismName (s.realism) },
                  { "OVERLAY", u.overlay.toUpperCase().substring (0, 15) } };
            break;
        case Page::Play: case Page::kCount: default: break;
    }
    return f;
}

void LcdDisplay::label (juce::Graphics& g, const Palette& p, const juce::String& t, float x, float y, float w, juce::Justification j)
{
    auto f = panelFont (9.5f);
    f.setExtraKerningFactor (0.1f);
    g.setFont (f);
    g.setColour (p.label);
    g.drawText (t, juce::Rectangle<float> (x, y, w, 11.0f), j, false);
}

void LcdDisplay::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto p = palette (state.lcdColour);
    const double now = juce::Time::getMillisecondCounterHiRes();

    if (! state.power)
    {
        g.setColour (juce::Colour (0xff060708));
        g.fillRect (b);
    }
    else
    {
        // backlight: brighter in the centre
        juce::ColourGradient bl (p.bg1, b.getCentreX(), b.getCentreY(), p.bg0, b.getX(), b.getY(), true);
        g.setGradientFill (bl);
        g.fillRect (b);
        const double t = now - state.bootStart;
        if (t >= 0.0 && t < 1900.0) paintBoot (g, p, t);
        else if (state.page == Page::Play) paintPlay (g, p);
        else paintPage (g, p);
    }

    // glass
    juce::ColourGradient glass (juce::Colours::white.withAlpha (0.07f), b.getX(), b.getY(), juce::Colours::white.withAlpha (0.0f),
                                b.getX() + b.getWidth() * 0.45f, b.getBottom(), false);
    g.setGradientFill (glass);
    juce::Path refl;
    refl.startNewSubPath (b.getX(), b.getY());
    refl.lineTo (b.getX() + b.getWidth() * 0.62f, b.getY());
    refl.lineTo (b.getX() + b.getWidth() * 0.28f, b.getBottom());
    refl.lineTo (b.getX(), b.getBottom());
    refl.closeSubPath();
    g.fillPath (refl);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawRect (b, 1.5f);
}

void LcdDisplay::paintBoot (juce::Graphics& g, const Palette& p, double t)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    const float a = (float) juce::jlimit (0.0, 1.0, t / 300.0);
    const juce::String title = "SoundCompas";
    const float pitch = 3.3f;
    drawDotText (g, title, (w - dotTextWidth (title.length(), pitch)) * 0.5f, h * 0.30f, pitch, p.lit.withMultipliedAlpha (a), p.ghost);
    const juce::String sub = "64-PART GS/GM2 SOUND MODULE";
    drawDotText (g, sub, (w - dotTextWidth (sub.length(), 1.45f)) * 0.5f, h * 0.30f + 38.0f, 1.45f, p.lit.withMultipliedAlpha (a * 0.85f), p.ghost);
    const int dots = juce::jlimit (0, 24, (int) (t / 1500.0 * 24.0));
    for (int i = 0; i < 24; ++i)
    {
        g.setColour (i < dots ? p.lit : p.ghost);
        g.fillRect (w * 0.5f - 24 * 5.0f + (float) i * 10.0f, h * 0.72f, 7.0f, 4.0f);
    }
}

void LcdDisplay::paintPlay (juce::Graphics& g, const Palette& p)
{
    const float W = (float) getWidth();
    const int part = juce::jlimit (0, kNumParts - 1, state.part);
    const auto& pi = snap.part[part];
    const double now = juce::Time::getMillisecondCounterHiRes();

    // ---- header: part / instrument / status ----
    label (g, p, "PART", 10, 6);
    drawDotText (g, partLabel (part), 10, 21, 4.0f, p.lit, p.ghost);

    label (g, p, pi.drum ? "DRUM SET" : "INSTRUMENT", 104, 6, 120);
    juce::String line, sub;
    if (snap.showEvent) { line = juce::String (snap.event); }
    if (! state.flash.isEmpty() && now < state.flashUntil) line = state.flash;
    const bool sysText = snap.showText && line.isEmpty();
    if (line.isEmpty() && ! sysText)
    {
        line = juce::String (pi.program + 1).paddedLeft ('0', 3) + " " + juce::String (pi.name).substring (0, 15);
    }
    if (sysText)
    {
        const juce::String t (snap.displayText);
        drawDotText (g, t.substring (0, 16), 104, 21, 2.2f, p.lit, p.ghost, 16);
        drawDotText (g, t.substring (16, 32), 104, 43, 2.2f, p.lit, p.ghost, 16);
    }
    else
    {
        drawDotText (g, line, 104, 21, 2.5f, p.lit, p.ghost, 19);
        if (pi.drum)
        {
            const char* setName = sc::gsDrumSetName (pi.program);
            sub = "SET " + juce::String (pi.program + 1).paddedLeft ('0', 3) + (setName ? juce::String ("  ") + setName : juce::String());
        }
        else sub = "VAR " + juce::String (pi.msb).paddedLeft ('0', 3) + "  MAP " + sc::toneMapName (pi.lsb);
        if (pi.fallback) sub += "  *CAPITAL";
        drawDotText (g, sub, 104, 48, 1.3f, p.lit.withMultipliedAlpha (0.85f), juce::Colours::transparentBlack, 40);
    }

    // status flags
    auto flag = [&] (const juce::String& t, float x, float y, bool on)
    {
        juce::Rectangle<float> r (x, y, 40.0f, 15.0f);
        if (on) { g.setColour (p.lit); g.fillRoundedRectangle (r, 2.0f); }
        else { g.setColour (p.ghost.withMultipliedAlpha (2.0f)); g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f); }
        const float pitch = 1.3f;
        drawDotText (g, t, x + (40.0f - dotTextWidth (t.length(), pitch)) * 0.5f, y + 2.5f, pitch, on ? p.bg0 : p.ghost.withMultipliedAlpha (2.5f),
                     juce::Colours::transparentBlack);
    };
    const float fx = W - 96.0f;
    flag (sc::Synth::modeName (snap.mode), fx, 8, true);
    flag ("EFX", fx + 46, 8, pi.efx);
    flag ("ALL", fx, 27, state.all);
    flag ("MUTE", fx + 46, 27, pi.mute);

    g.setColour (p.ghost.withMultipliedAlpha (2.0f));
    g.fillRect (8.0f, 62.0f, W - 16.0f, 1.0f);

    // ---- parameter row ----
    static const char* names[7] = { "LEVEL", "PAN", "REVERB", "CHORUS", "DELAY", "K.SHIFT", "MIDI CH" };
    juce::String vals[7];
    if (state.all)
    {
        vals[0] = num3 (snap.masterVolume); vals[1] = panText (snap.masterPan); vals[2] = num3 (snap.reverb.level);
        vals[3] = num3 (snap.chorus.level); vals[4] = num3 (snap.delay.level); vals[5] = signedText (snap.masterKeyShift); vals[6] = "ALL";
    }
    else
    {
        vals[0] = num3 (pi.level); vals[1] = panText (pi.pan); vals[2] = num3 (pi.reverb); vals[3] = num3 (pi.chorus); vals[4] = num3 (pi.delay);
        vals[5] = signedText (pi.keyShift);
        vals[6] = pi.rxChannel >= 16 ? juce::String ("OFF") : juce::String::charToString ((juce::juce_wchar) ('A' + part / 16)) + juce::String (pi.rxChannel + 1).paddedLeft ('0', 2);
    }
    const float cellW = (W - 16.0f) / 7.0f;
    for (int i = 0; i < 7; ++i)
    {
        const float x = 8.0f + (float) i * cellW;
        const bool sel = state.param == i;
        if (sel) { g.setColour (p.ghost.withMultipliedAlpha (2.2f)); g.fillRoundedRectangle (x + 2, 66, cellW - 4, 42, 3.0f); }
        label (g, p, names[i], x, 69, cellW, juce::Justification::centred);
        const float pitch = 2.3f;
        drawDotText (g, vals[i], x + (cellW - dotTextWidth (3, pitch)) * 0.5f, 85, pitch, p.lit, p.ghost, 3);
    }
    g.setColour (p.ghost.withMultipliedAlpha (2.0f));
    g.fillRect (8.0f, 113.0f, W - 16.0f, 1.0f);

    // ---- 16-part bar graph of the selected part's port ----
    const int port = part / 16;
    label (g, p, "PORT", 8, 120, 40);
    drawDotText (g, juce::String::charToString ((juce::juce_wchar) ('A' + port)), 14, 140, 4.4f, p.lit, p.ghost);
    const float gx = 56.0f, gw = W - 56.0f - 112.0f, gy = 122.0f, gh = 106.0f;
    const int segs = 15;
    const float bw = gw / 16.0f, sh = gh / (float) segs;
    for (int i = 0; i < 16; ++i)
    {
        const int pi2 = port * 16 + i;
        const float v = state.meter[pi2];
        const int lit = (int) std::ceil (v * (float) segs - 0.01f);
        const int pk = (int) std::ceil (state.peak[pi2] * (float) segs - 0.01f);
        const bool muted = snap.part[pi2].mute;
        for (int sgi = 0; sgi < segs; ++sgi)
        {
            const juce::Rectangle<float> r (gx + (float) i * bw + 2.0f, gy + gh - (float) (sgi + 1) * sh + 1.0f, bw - 4.0f, sh - 2.0f);
            const bool on = ! muted && (sgi < lit || (sgi == pk - 1 && pk > 0));
            g.setColour (on ? p.lit : p.ghost);
            g.fillRect (r);
        }
        if (muted)
        {
            g.setColour (p.lit.withMultipliedAlpha (0.7f));
            g.drawLine (gx + (float) i * bw + 3.0f, gy + gh - 4.0f, gx + (float) (i + 1) * bw - 3.0f, gy + gh - 4.0f, 1.0f);
        }
        const juce::String n (i + 1);
        const float npitch = 1.25f;
        const float nx = gx + (float) i * bw + (bw - dotTextWidth (n.length(), npitch)) * 0.5f;
        if (pi2 == part)
        {
            g.setColour (p.lit);
            g.fillRoundedRectangle (gx + (float) i * bw + 1.0f, gy + gh + 3.0f, bw - 2.0f, 13.0f, 2.0f);
            drawDotText (g, n, nx, gy + gh + 5.5f, npitch, p.bg0, juce::Colours::transparentBlack);
        }
        else drawDotText (g, n, nx, gy + gh + 5.5f, npitch, p.lit.withMultipliedAlpha (snap.part[pi2].rxChannel >= 16 ? 0.35f : 0.9f), juce::Colours::transparentBlack);
    }

    // ---- right box: SysEx dot image, or voices / CPU ----
    const float rx = W - 100.0f, ry = 122.0f;
    if (snap.showDot)
    {
        const float dp = 5.4f;
        for (int r = 0; r < 16; ++r)
            for (int c = 0; c < 16; ++c)
            {
                g.setColour (snap.dot[r][c] ? p.lit : p.ghost);
                g.fillRect (rx + (float) c * dp, ry + (float) r * dp, dp * 0.84f, dp * 0.84f);
            }
    }
    else
    {
        label (g, p, "VOICES", rx, ry, 90);
        drawDotText (g, num3 (snap.voices), rx, ry + 14, 2.3f, p.lit, p.ghost, 3);
        label (g, p, "CPU", rx, ry + 44, 90);
        drawDotText (g, num3 (juce::jlimit (0, 999, (int) std::lround (snap.cpu * 100.0f))) + "%", rx, ry + 58, 1.7f, p.lit, p.ghost, 4);
        label (g, p, "RX PORT", rx, ry + 80, 90);
        drawDotText (g, juce::String::charToString ((juce::juce_wchar) ('A' + snap.inputPort)), rx + 64, ry + 82, 1.6f, p.lit, p.ghost, 1);
    }

    // ---- footer: bank / SMF ----
    g.setColour (p.ghost.withMultipliedAlpha (2.0f));
    g.fillRect (8.0f, (float) getHeight() - 22.0f, W - 16.0f, 1.0f);
    juce::String bank = state.bankStatus.isNotEmpty() ? state.bankStatus : "BANK " + state.bankName.toUpperCase();
    drawDotText (g, bank.substring (0, 34), 10, (float) getHeight() - 16.0f, 1.3f, p.lit.withMultipliedAlpha (0.85f), juce::Colours::transparentBlack, 34);
    if (state.smfName.isNotEmpty())
    {
        auto mmss = [] (double t) { const int s = (int) t; return juce::String (s / 60).paddedLeft ('0', 2) + ":" + juce::String (s % 60).paddedLeft ('0', 2); };
        const juce::String smf = (state.smfPlaying ? "> " : "  ") + state.smfName.toUpperCase().substring (0, 12) + " " + mmss (state.smfPos) + "/" + mmss (state.smfLen);
        drawDotText (g, smf, W - 10.0f - dotTextWidth (smf.length(), 1.3f), (float) getHeight() - 16.0f, 1.3f, p.lit.withMultipliedAlpha (0.85f),
                     juce::Colours::transparentBlack, 32);
    }
}

void LcdDisplay::paintPage (juce::Graphics& g, const Palette& p)
{
    const float W = (float) getWidth(), H = (float) getHeight();
    const juce::String title = pageTitle (state.page);
    drawDotText (g, title, 12, 10, 2.5f, p.lit, p.ghost);
    if (state.page == Page::Efx || state.page == Page::System)
        label (g, p, state.page == Page::Efx ? "PART " + partLabel (state.part) : "", W - 120, 14, 110, juce::Justification::right);
    g.setColour (p.ghost.withMultipliedAlpha (2.0f));
    g.fillRect (8.0f, 36.0f, W - 16.0f, 1.0f);

    const auto fields = pageFields (state.page, snap, state);
    const int n = (int) fields.size();
    const int rows = (n + 1) / 2;
    const float colW = (W - 24.0f) / 2.0f, rowH = std::min (34.0f, (H - 80.0f) / (float) std::max (1, rows));
    for (int i = 0; i < n; ++i)
    {
        const int c = i / rows, r = i % rows;
        const float x = 12.0f + (float) c * colW, y = 44.0f + (float) r * rowH;
        const bool sel = i == state.cursor;
        label (g, p, fields[(size_t) i].label, x, y + 5.0f, 96);
        const float vx = x + 98.0f;
        const float pitch = 1.9f;
        const auto& v = fields[(size_t) i].value;
        if (sel)
        {
            g.setColour (p.lit);
            g.fillRoundedRectangle (vx - 4.0f, y, colW - 108.0f, 20.0f, 3.0f);
            drawDotText (g, v, vx, y + 3.0f, pitch, p.bg0, juce::Colours::transparentBlack, 15);
        }
        else drawDotText (g, v, vx, y + 3.0f, pitch, p.lit, p.ghost, 15);
    }
    g.setColour (p.ghost.withMultipliedAlpha (2.0f));
    g.fillRect (8.0f, H - 22.0f, W - 16.0f, 1.0f);
    const juce::String hint = "PART </> SELECT   VALUE CHANGE   EXIT";
    drawDotText (g, hint, 10, H - 16.0f, 1.3f, p.lit.withMultipliedAlpha (0.75f), juce::Colours::transparentBlack, 48);
}
} // namespace ui
