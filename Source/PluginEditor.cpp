// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "PluginEditor.h"
#include "Engine/InsertionFX.h"

#include <map>

using namespace ui;
using sc::kNumParts;
namespace msg = sc::msg;

// ===================================================================================================
class SoundCompasEditor::Content final : public juce::Component
{
public:
    explicit Content (SoundCompasProcessor& p) : proc (p)
    {
        state.part = proc.selectedPart;
        state.lcdColour = proc.lcdColour;
        state.power = proc.isPowered();

        addAndMakeVisible (lcd);

        auto mk = [this] (RubberButton::Kind k, const juce::String& t = {}) -> RubberButton&
        {
            buttons.push_back (std::make_unique<RubberButton> (k, t));
            addAndMakeVisible (*buttons.back());
            return *buttons.back();
        };

        power = &mk (RubberButton::Kind::Power);
        power->onClick = [this] { togglePower(); };
        bankBtn = &mk (RubberButton::Kind::Pill, "SF2");
        bankBtn->onClick = [this] { showBankMenu(); };
        smfBtn = &mk (RubberButton::Kind::Pill, "OPEN");
        smfBtn->onClick = [this] { openMidiFile(); };
        playBtn = &mk (RubberButton::Kind::Pill, "PLAY");
        playBtn->setLed (col::ledGreen);
        playBtn->onClick = [this] { if (proc.isMidiFilePlaying()) proc.stopMidiFile(); else proc.playMidiFile(); };

        preview = &mk (RubberButton::Kind::Pill, "PREVIEW");
        preview->onStateChange = [this] { previewState (preview->isDown()); };
        panic = &mk (RubberButton::Kind::Pill, "PANIC");
        panic->onClick = [this] { panicAll(); };

        partL = &mk (RubberButton::Kind::Left); partR = &mk (RubberButton::Kind::Right);
        instL = &mk (RubberButton::Kind::Left); instR = &mk (RubberButton::Kind::Right);
        for (auto* b : { partL, partR, instL, instR }) b->setRepeatSpeed (420, 70);
        partL->onClick = [this] { partOrCursor (-1); };
        partR->onClick = [this] { partOrCursor (1); };
        instL->onClick = [this] { instOrValue (-1); };
        instR->onClick = [this] { instOrValue (1); };

        for (int i = 0; i < 8; ++i)
        {
            auto& l = mk (RubberButton::Kind::Left);
            auto& r = mk (RubberButton::Kind::Right);
            l.setRepeatSpeed (420, 60); r.setRepeatSpeed (420, 60);
            l.onClick = [this, i] { paramButton (i, -1); };
            r.onClick = [this, i] { paramButton (i, 1); };
            paramL[i] = &l; paramR[i] = &r;
        }

        allBtn = &mk (RubberButton::Kind::Pill, "ALL");    allBtn->setLed (col::ledAmber);
        muteBtn = &mk (RubberButton::Kind::Pill, "MUTE");  muteBtn->setLed (col::ledRed);
        efxBtn = &mk (RubberButton::Kind::Pill, "EFX");    efxBtn->setLed (col::ledGreen);
        menuBtn = &mk (RubberButton::Kind::Pill, "MENU");  menuBtn->setLed (col::ledAmber);
        exitBtn = &mk (RubberButton::Kind::Pill, "EXIT");
        lightBtn = &mk (RubberButton::Kind::Pill, "LIGHT");
        allBtn->onClick = [this] { state.all = ! state.all; flashLeds(); };
        muteBtn->onClick = [this] { toggleMute(); };
        efxBtn->onClick = [this] { toggleEfx(); };
        menuBtn->onClick = [this] { nextPage(); };
        exitBtn->onClick = [this] { state.page = Page::Play; state.cursor = 0; refreshLcd(); };
        lightBtn->onClick = [this] { state.lcdColour = (state.lcdColour + 1) % LcdDisplay::numColours(); proc.lcdColour = state.lcdColour; refreshLcd(); };

        addAndMakeVisible (volume);
        volume.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        volume.setRotaryParameters (juce::MathConstants<float>::pi * 1.22f, juce::MathConstants<float>::pi * 2.78f, true);
        volume.setRange (0.0, 10.0, 0.01);
        volume.setDoubleClickReturnValue (true, 8.0);
        volumeAttach = std::make_unique<juce::SliderParameterAttachment> (*proc.volume, volume, nullptr);

        addAndMakeVisible (jog);
        jog.onStep = [this] (int n) { jogTurn (n); };

        buildTexture();
        setSize (kBaseW, kBaseH);
        if (state.power) state.bootStart = juce::Time::getMillisecondCounterHiRes();
        updateEnabled();
    }

    // ------------------------------------------------------------------------------------------------
    void resized() override
    {
        lcd.setBounds (332, 44, 528, 288);

        power->setBounds (46, 334, 60, 42);
        bankBtn->setBounds (128, 342, 52, 28);
        smfBtn->setBounds (188, 342, 52, 28);
        playBtn->setBounds (248, 342, 52, 28);
        volume.setBounds (128, 156, 136, 136);

        preview->setBounds (332, 364, 104, 30);
        panic->setBounds (446, 364, 78, 30);

        partL->setBounds (906, 52, 48, 38); partR->setBounds (958, 52, 48, 38);
        instL->setBounds (1034, 52, 48, 38); instR->setBounds (1086, 52, 48, 38);
        for (int i = 0; i < 8; ++i)
        {
            const int row = i / 4, k = i % 4;
            const int x = 906 + k * 88, y = row == 0 ? 132 : 202;
            paramL[i]->setBounds (x, y, 40, 32);
            paramR[i]->setBounds (x + 44, y, 40, 32);
        }
        int fx = 906;
        for (auto* b : { allBtn, muteBtn, efxBtn, menuBtn, exitBtn }) { b->setBounds (fx, 276, 52, 30); fx += 58; }
        jog.setBounds (1258, 96, 108, 108);
        lightBtn->setBounds (1262, 276, 100, 30);
    }

    void paint (juce::Graphics& g) override
    {
        const auto full = getLocalBounds().toFloat();
        g.fillAll (juce::Colour (0xff040405));
        const auto ch = full.reduced (6.0f);
        juce::Path chassis;
        chassis.addRoundedRectangle (ch, 14.0f);
        juce::ColourGradient grad (col::chassisTop, 0, ch.getY(), col::chassisBottom, 0, ch.getBottom(), false);
        g.setGradientFill (grad);
        g.fillPath (chassis);
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (chassis);
            g.drawImageAt (texture, 0, 0);
        }
        // bevels
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawLine (ch.getX() + 14, ch.getY() + 1.0f, ch.getRight() - 14, ch.getY() + 1.0f, 1.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (ch, 14.0f, 1.5f);
        // end caps
        for (float x : { ch.getX(), ch.getRight() - 24.0f })
        {
            juce::Rectangle<float> cap (x, ch.getY() + 10, 24.0f, ch.getHeight() - 20);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (cap, 6.0f);
            drawScrew (g, { cap.getCentreX(), cap.getY() + 18 }, 5.5f);
            drawScrew (g, { cap.getCentreX(), cap.getBottom() - 18 }, 5.5f);
        }

        // ---- brand ----
        {
            auto f = juce::Font (juce::FontOptions().withHeight (31.0f).withStyle ("Bold Italic"));
            f.setExtraKerningFactor (-0.01f);
            g.setFont (f);
            g.setColour (juce::Colours::white.withAlpha (0.94f));
            g.drawText ("SoundCompas", juce::Rectangle<float> (44, 22, 270, 38), juce::Justification::left, false);
            g.setColour (col::accent);
            g.fillRoundedRectangle (46, 64, 26, 3, 1.5f);
            drawEngraved (g, "64-PART GS / GM2 SOUND MODULE", { 78, 59, 230, 12 }, 9.5f, juce::Justification::left, col::printDim);
        }

        // ---- MIDI IN LEDs ----
        drawEngraved (g, "MIDI IN", { 46, 90, 80, 12 }, 9.5f, juce::Justification::left);
        for (int i = 0; i < 4; ++i)
        {
            const float x = 52.0f + (float) i * 30.0f;
            drawEngraved (g, juce::String::charToString ((juce::juce_wchar) ('A' + i)), { x - 6, 106, 12, 11 }, 9.0f, juce::Justification::centred, col::printDim);
            drawLed (g, { x, 126 }, 3.6f, col::ledGreen, state.power && portLed[i] > 0);
        }
        drawEngraved (g, "SYS", { 172, 106, 30, 11 }, 9.0f, juce::Justification::centred, col::printDim);
        drawLed (g, { 187, 126 }, 3.6f, col::ledAmber, state.power && sysLed > 0);

        // ---- phones jack + volume ----
        {
            const juce::Point<float> c (80, 224);
            g.setColour (juce::Colours::black); g.fillEllipse (c.x - 18, c.y - 18, 36, 36);
            juce::ColourGradient ring (juce::Colour (0xff8d929a), c.x - 12, c.y - 12, juce::Colour (0xff2a2c30), c.x + 12, c.y + 12, false);
            g.setGradientFill (ring); g.fillEllipse (c.x - 14, c.y - 14, 28, 28);
            g.setColour (juce::Colour (0xff050506)); g.fillEllipse (c.x - 7.5f, c.y - 7.5f, 15, 15);
            drawEngraved (g, "PHONES", { c.x - 40, c.y + 22, 80, 12 }, 9.0f);
        }
        drawEngraved (g, "VOLUME", { 146, 146, 100, 12 }, 9.5f);
        drawEngraved (g, "MIN", { 128, 280, 40, 11 }, 8.0f, juce::Justification::centred, col::printDim);
        drawEngraved (g, "MAX", { 224, 280, 40, 11 }, 8.0f, juce::Justification::centred, col::printDim);

        drawEngraved (g, "POWER", { 36, 380, 80, 12 }, 9.5f);
        drawLed (g, { 76, 322 }, 3.4f, col::ledRed, state.power);
        drawEngraved (g, "SOUNDFONT", { 120, 326, 68, 12 }, 8.5f);
        drawEngraved (g, "MIDI FILE", { 180, 326, 68, 12 }, 8.5f);
        drawEngraved (g, "PLAY/STOP", { 240, 326, 68, 12 }, 8.5f);

        // ---- LCD bezel ----
        {
            const juce::Rectangle<float> bz (318, 30, 556, 316);
            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.fillRoundedRectangle (bz.translated (0, 2), 10.0f);
            juce::ColourGradient bg (juce::Colour (0xff101113), bz.getX(), bz.getY(), juce::Colour (0xff050506), bz.getX(), bz.getBottom(), false);
            g.setGradientFill (bg);
            g.fillRoundedRectangle (bz, 10.0f);
            g.setColour (juce::Colour (0xff2a2c31));
            g.drawRoundedRectangle (bz.reduced (0.5f), 10.0f, 1.0f);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (bz.reduced (11.0f), 3.0f, 3.0f);
        }
        drawEngraved (g, "DROP A .SF2 SOUNDFONT OR A .MID FILE ONTO THE PANEL", { 536, 372, 330, 12 }, 8.5f, juce::Justification::left, col::printDim);

        // ---- right cluster legends ----
        drawEngraved (g, "PART", { 906, 34, 100, 12 }, 10.0f);
        drawEngraved (g, "INSTRUMENT", { 1034, 34, 100, 12 }, 10.0f);
        static const char* pn[8] = { "LEVEL", "PAN", "REVERB", "CHORUS", "DELAY", "KEY SHIFT", "MIDI CH", "VARIATION" };
        for (int i = 0; i < 8; ++i)
        {
            const int row = i / 4, k = i % 4;
            const float x = 906.0f + (float) k * 88.0f, y = row == 0 ? 114.0f : 184.0f;
            const bool sel = state.page == Page::Play && state.param == i;
            drawEngraved (g, pn[i], { x, y, 84, 12 }, 9.0f, juce::Justification::centred, sel ? col::accent : col::print);
        }
        drawEngraved (g, "VALUE", { 1262, 78, 100, 12 }, 10.0f);
        drawEngraved (g, "BACKLIGHT", { 1262, 258, 100, 12 }, 8.5f, juce::Justification::centred, col::printDim);
        juce::String fnames[5] = { "ALL", "MUTE", "EFX", "MENU", "EXIT" };
        for (int i = 0; i < 5; ++i) drawEngraved (g, i == 3 ? "PAGE" : "", { 906.0f + (float) i * 58.0f, 258, 52, 12 }, 8.5f, juce::Justification::centred, col::printDim);
        // group outline
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawRoundedRectangle (896, 26, 476, 290, 8.0f, 1.0f);
        g.drawRoundedRectangle (36, 84, 274, 52, 6.0f, 1.0f);

        const auto dotSep = juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        drawEngraved (g, "64 PARTS" + dotSep + "256 VOICES" + dotSep + "4 MIDI PORTS" + dotSep + "GS / GM / GM2", { 896, 330, 476, 12 }, 8.5f,
                      juce::Justification::centred, col::printDim);
        drawEngraved (g, "SC-8850 COMPATIBLE MIDI IMPLEMENTATION", { 896, 346, 476, 12 }, 8.0f, juce::Justification::centred, col::printDim);
        drawEngraved (g, "VST3" + dotSep + "AU" + dotSep + "STANDALONE   v" JucePlugin_VersionString, { 896, 364, 476, 12 }, 7.5f,
                      juce::Justification::centred, col::printDim.withAlpha (0.6f));
    }

    // ------------------------------------------------------------------------------------------------
    void tick()
    {
        PanelSnapshot s;
        if (proc.fetchSnapshot (s)) snap = s;
        float m[kNumParts];
        proc.fetchMeters (m);
        for (int i = 0; i < kNumParts; ++i)
        {
            state.meter[i] = std::max (state.meter[i] * 0.84f, m[i]);
            if (state.meter[i] < 0.004f) state.meter[i] = 0.0f;
            if (state.meter[i] >= state.peak[i]) { state.peak[i] = state.meter[i]; state.peakHold[i] = 28; }
            else if (state.peakHold[i] > 0) --state.peakHold[i];
            else state.peak[i] = std::max (0.0f, state.peak[i] - 0.025f);
        }
        bool ledChanged = false;
        for (int i = 0; i < sc::kNumPorts; ++i)
        {
            if (snap.portActivity[i] != lastActivity[i]) { lastActivity[i] = snap.portActivity[i]; if (portLed[i] == 0) ledChanged = true; portLed[i] = 3; }
            else if (portLed[i] > 0 && --portLed[i] == 0) ledChanged = true;
        }
        const bool ev = snap.showEvent || snap.showText;
        if (ev != (sysLed > 0)) ledChanged = true;
        sysLed = ev ? 1 : 0;
        if (ledChanged) repaint (36, 84, 274, 56);

        state.power = proc.isPowered();
        state.bankName = proc.getBankName();
        state.overlay = proc.getOverlayName();
        state.bankStatus = proc.getBankStatus();
        state.smfName = proc.getMidiFileName();
        state.smfPlaying = proc.isMidiFilePlaying();
        state.smfPos = proc.getMidiFilePosition();
        state.smfLen = proc.getMidiFileLength();
        playBtn->setLedOn (state.power && state.smfPlaying);
        allBtn->setLedOn (state.power && state.all);
        muteBtn->setLedOn (state.power && snap.part[state.part].mute);
        efxBtn->setLedOn (state.power && snap.part[state.part].efx);
        menuBtn->setLedOn (state.power && state.page != Page::Play);
        refreshLcd();
    }

    void refreshLcd() { lcd.setData (snap, state); proc.selectedPart = state.part; }

    void dropFiles (const juce::StringArray& files)
    {
        for (const auto& path : files)
        {
            const juce::File f (path);
            if (f.hasFileExtension ("sf2")) { proc.loadBank (f); flash ("LOADING SF2"); }
            else if (f.hasFileExtension ("mid;midi;smf")) loadAndPlay (f);
        }
    }

private:
    SoundCompasProcessor& proc;
    LcdDisplay lcd;
    std::vector<std::unique_ptr<RubberButton>> buttons;
    RubberButton *power {}, *bankBtn {}, *smfBtn {}, *playBtn {}, *preview {}, *panic {}, *partL {}, *partR {}, *instL {}, *instR {};
    RubberButton *paramL[8] {}, *paramR[8] {};
    RubberButton *allBtn {}, *muteBtn {}, *efxBtn {}, *menuBtn {}, *exitBtn {}, *lightBtn {};
    juce::Slider volume;
    std::unique_ptr<juce::SliderParameterAttachment> volumeAttach;
    JogDial jog;
    juce::Image texture;
    std::unique_ptr<juce::FileChooser> chooser;

    PanelSnapshot snap {};
    UiState state;
    uint32_t lastActivity[sc::kNumPorts] {};
    int portLed[sc::kNumPorts] {}, sysLed = 0;
    std::vector<int> previewNotes;
    int previewPort = 0, previewChannel = 0;

    // optimistic values: a value edited moments ago is used instead of a snapshot that may still lag
    struct Pending { int value; double t; };
    std::map<int, Pending> pending;

    // ------------------------------------------------------------------------------------------------
    void buildTexture()
    {
        texture = juce::Image (juce::Image::ARGB, kBaseW, kBaseH, true);
        juce::Graphics g (texture);
        juce::Random rnd (8850);
        for (int y = 0; y < kBaseH; ++y)
        {
            g.setColour (juce::Colours::white.withAlpha (0.006f + rnd.nextFloat() * 0.018f));
            g.fillRect (0, y, kBaseW, 1);
        }
        for (int i = 0; i < 2600; ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.06f + rnd.nextFloat() * 0.08f));
            const int x = rnd.nextInt (kBaseW), y = rnd.nextInt (kBaseH);
            g.fillRect (x, y, 2 + rnd.nextInt (30), 1);
        }
    }

    void updateEnabled()
    {
        for (auto& b : buttons) if (b.get() != power) b->setEnabled (state.power);
        volume.setEnabled (state.power);
        jog.setEnabled (state.power);
    }

    void flash (const juce::String& t)
    {
        state.flash = t;
        state.flashUntil = juce::Time::getMillisecondCounterHiRes() + 1400.0;
        refreshLcd();
    }

    void flashLeds() { refreshLcd(); }

    int recall (int key, int snapValue) const
    {
        auto it = pending.find (key);
        if (it != pending.end() && juce::Time::getMillisecondCounterHiRes() - it->second.t < 450.0) return it->second.value;
        return snapValue;
    }
    void remember (int key, int v) { pending[key] = { v, juce::Time::getMillisecondCounterHiRes() }; }

    void send (const std::vector<uint8_t>& m, int port = 0) { proc.sendMidi (m, port); }

    // ------------------------------------------------------------------------------------------------
    void togglePower()
    {
        proc.setPower (! proc.isPowered());
        state.power = proc.isPowered();
        if (state.power)
        {
            state.bootStart = juce::Time::getMillisecondCounterHiRes();
            state.page = Page::Play;
            state.all = false;
        }
        updateEnabled();
        repaint();
    }

    void partOrCursor (int d)
    {
        if (state.page == Page::Play)
        {
            state.part = (state.part + d + kNumParts) % kNumParts;
        }
        else
        {
            const int n = (int) pageFields (state.page, snap, state).size();
            if (n > 0) state.cursor = (state.cursor + d + n) % n;
        }
        refreshLcd();
    }

    void instOrValue (int d)
    {
        if (state.page == Page::Play) { state.param = P_Instrument; stepInstrument (d); repaint (896, 100, 380, 120); }
        else changeField (d);
    }

    void jogTurn (int n)
    {
        if (! state.power) return;
        if (state.page != Page::Play) { changeField (n); return; }
        if (state.param == P_Instrument) { stepInstrument (n); return; }
        if (state.param == P_Variation) { stepVariation (n); return; }
        adjust (state.param, n);
    }

    void paramButton (int i, int d)
    {
        if (state.page != Page::Play) { state.page = Page::Play; state.cursor = 0; }
        const bool changed = state.param != i;
        state.param = i;
        if (changed) repaint (896, 100, 380, 120);
        if (i == P_Variation) stepVariation (d);
        else adjust (i, d);
    }

    void adjust (int param, int d)
    {
        const int part = state.part;
        const auto& pi = snap.part[part];
        const int key = (state.all ? 1000 : part) * 16 + param;
        auto clampSend = [&] (int cur, int lo, int hi) { const int v = juce::jlimit (lo, hi, cur + d); remember (key, v); return v; };
        if (state.all)
        {
            switch (param)
            {
                case P_Level: { const int v = clampSend (recall (key, snap.masterVolume), 0, 127); send (msg::gs (0x10, 0x400004, { (uint8_t) v })); break; }
                case P_Pan: { const int v = clampSend (recall (key, snap.masterPan), 1, 127); send (msg::gs (0x10, 0x400006, { (uint8_t) v })); break; }
                case P_Reverb: { const int v = clampSend (recall (key, snap.reverb.level), 0, 127); send (msg::gs (0x10, 0x400133, { (uint8_t) v })); break; }
                case P_Chorus: { const int v = clampSend (recall (key, snap.chorus.level), 0, 127); send (msg::gs (0x10, 0x40013A, { (uint8_t) v })); break; }
                case P_Delay: { const int v = clampSend (recall (key, snap.delay.level), 0, 127); send (msg::gs (0x10, 0x400158, { (uint8_t) v })); break; }
                case P_KeyShift: { const int v = clampSend (recall (key, snap.masterKeyShift), -24, 24); send (msg::gs (0x10, 0x400005, { (uint8_t) (64 + v) })); break; }
                default: break;
            }
            return;
        }
        switch (param)
        {
            case P_Level: { const int v = clampSend (recall (key, pi.level), 0, 127); send (msg::gsPart (part, 0x19, { (uint8_t) v })); break; }
            case P_Pan: { const int v = clampSend (recall (key, pi.pan), 0, 127); send (msg::gsPart (part, 0x1C, { (uint8_t) v })); break; }
            case P_Reverb: { const int v = clampSend (recall (key, pi.reverb), 0, 127); send (msg::gsPart (part, 0x22, { (uint8_t) v })); break; }
            case P_Chorus: { const int v = clampSend (recall (key, pi.chorus), 0, 127); send (msg::gsPart (part, 0x21, { (uint8_t) v })); break; }
            case P_Delay: { const int v = clampSend (recall (key, pi.delay), 0, 127); send (msg::gsPart (part, 0x2C, { (uint8_t) v })); break; }
            case P_KeyShift: { const int v = clampSend (recall (key, pi.keyShift), -24, 24); send (msg::gsPart (part, 0x16, { (uint8_t) (64 + v) })); break; }
            case P_MidiCh: { const int v = clampSend (recall (key, pi.rxChannel), 0, 16); send (msg::gsPart (part, 0x02, { (uint8_t) v })); break; }
            default: break;
        }
    }

    void stepInstrument (int n)
    {
        auto bank = proc.getBank();
        if (! bank || n == 0) return;
        const int part = state.part;
        const auto& pi = snap.part[part];
        const int key = 5000 + part;
        int cur = recall (key, pi.msb * 128 + pi.program);
        int msb = cur / 128, prog = cur % 128;
        const int dir = n > 0 ? 1 : -1;
        for (int s = 0; s < std::abs (n); ++s)
        {
            for (int tries = 0; tries < 128; ++tries)
            {
                prog = (prog + dir + 128) % 128;
                if (pi.drum ? bank->find (128, prog) != nullptr : programExists (*bank, prog)) break;
            }
        }
        if (! pi.drum && ! bank->find (msb, prog)) msb = 0;
        if (pi.drum) msb = 0;
        remember (key, msb * 128 + prog);
        send (msg::internalTone (part, msb, pi.lsb, prog));
    }

    static bool programExists (const sc::SoundBank& b, int prog)
    {
        for (int bk = 0; bk < 128; ++bk) if (b.find (bk, prog)) return true;
        return false;
    }

    void stepVariation (int n)
    {
        auto bank = proc.getBank();
        const int part = state.part;
        const auto& pi = snap.part[part];
        if (! bank || pi.drum || n == 0) return;
        const int key = 5000 + part;
        int cur = recall (key, pi.msb * 128 + pi.program);
        int msb = cur / 128;
        const int prog = cur % 128;
        std::vector<int> vars;
        for (int bk = 0; bk < 128; ++bk) if (bank->find (bk, prog)) vars.push_back (bk);
        if (vars.empty()) return;
        auto it = std::lower_bound (vars.begin(), vars.end(), msb);
        int idx = (int) (it - vars.begin());
        if (it == vars.end() || *it != msb) idx = n > 0 ? idx - 1 : idx;
        idx = juce::jlimit (0, (int) vars.size() - 1, idx + n);
        msb = vars[(size_t) idx];
        remember (key, msb * 128 + prog);
        send (msg::internalTone (part, msb, pi.lsb, prog));
    }

    void toggleMute()
    {
        if (state.all)
        {
            bool anyOn = false;
            for (int i = 0; i < kNumParts; ++i) anyOn |= ! snap.part[i].mute;
            for (int i = 0; i < kNumParts; ++i) send (msg::internal (msg::IC_Mute, i, anyOn ? 1 : 0));
            flash (anyOn ? "ALL PARTS MUTED" : "ALL PARTS ON");
        }
        else send (msg::internal (msg::IC_Mute, state.part, snap.part[state.part].mute ? 0 : 1));
    }

    void toggleEfx()
    {
        const bool on = ! snap.part[state.part].efx;
        send (msg::gsPart4x (state.part, 0x22, on ? 1 : 0));
        if (on && snap.efx.type == 0x0000) send (msg::gs (0x10, 0x400300, { 0x01, 0x42 })); // give it an effect: Stereo Chorus
        flash (on ? "EFX ON  " + partLabel (state.part) : "EFX OFF " + partLabel (state.part));
    }

    void nextPage()
    {
        int p = (int) state.page + 1;
        if (p >= (int) Page::kCount) p = 0;
        state.page = (Page) p;
        state.cursor = 0;
        refreshLcd();
        repaint (896, 100, 380, 120);
    }

    // ---- menu value editing ----
    int rawValue (Page pg, int f) const
    {
        const auto& r = snap.reverb; const auto& c = snap.chorus; const auto& d = snap.delay; const auto& q = snap.eq; const auto& e = snap.efx;
        switch (pg)
        {
            case Page::Reverb: { const int v[] = { r.macro, r.character, r.preLpf, r.level, r.time, r.delayFeedback, r.preDelay }; return v[f]; }
            case Page::Chorus: { const int v[] = { c.macro, c.preLpf, c.level, c.feedback, c.delay, c.rate, c.depth, c.toReverb, c.toDelay }; return v[f]; }
            case Page::Delay: { const int v[] = { d.macro, d.preLpf, d.timeCenter, d.ratioLeft, d.ratioRight, d.levelCenter, d.levelLeft, d.levelRight, d.level, d.feedback, d.toReverb }; return v[f]; }
            case Page::Eq: { const int v[] = { q.lowFreq, q.lowGain, q.highFreq, q.highGain }; return v[f]; }
            case Page::Efx:
            {
                if (f == 0) return std::max (0, sc::InsertionFX::indexOf (e.type));
                if (f == 1) return snap.part[state.part].efx ? 1 : 0;
                if (f <= 5) return e.param[f - 2];
                if (f == 6) return e.toReverb;
                if (f == 7) return e.toChorus;
                if (f == 8) return e.toDelay;
                return e.param[19];
            }
            case Page::System:
            {
                switch (f)
                {
                    case 0: return snap.mode == sc::SystemMode::GS ? 0 : (snap.mode == sc::SystemMode::GM ? 1 : 2);
                    case 1: return snap.inputPort;
                    case 2: return snap.polyphony;
                    case 3: return state.lcdColour;
                    case 4: return snap.masterVolume;
                    case 5: return snap.masterKeyShift;
                    case 6: return (int) std::lround (snap.masterTune);
                    case 8: return snap.realism;
                    case 9: return proc.overlaysEnabled() ? 1 : 0;
                    default: return 0;
                }
            }
            case Page::Play: case Page::kCount: default: return 0;
        }
    }

    void changeField (int d)
    {
        const Page pg = state.page;
        const int f = state.cursor;
        const int key = 20000 + (int) pg * 100 + f;
        const int cur = recall (key, rawValue (pg, f));
        auto put = [&] (int lo, int hi) { const int v = juce::jlimit (lo, hi, cur + d); remember (key, v); return v; };
        auto gs1 = [&] (uint32_t addr, int v) { send (msg::gs (0x10, addr, { (uint8_t) v })); };
        switch (pg)
        {
            case Page::Reverb:
            {
                static const uint32_t a[] = { 0x400130, 0x400131, 0x400132, 0x400133, 0x400134, 0x400135, 0x400137 };
                static const int hi[] = { 7, 7, 7, 127, 127, 127, 127 };
                gs1 (a[f], put (0, hi[f]));
                break;
            }
            case Page::Chorus:
            {
                static const uint32_t a[] = { 0x400138, 0x400139, 0x40013A, 0x40013B, 0x40013C, 0x40013D, 0x40013E, 0x40013F, 0x400140 };
                gs1 (a[f], put (0, f <= 1 ? 7 : 127));
                break;
            }
            case Page::Delay:
            {
                static const uint32_t a[] = { 0x400150, 0x400151, 0x400152, 0x400153, 0x400154, 0x400155, 0x400156, 0x400157, 0x400158, 0x400159, 0x40015A };
                static const int lo[] = { 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0 }, hi[] = { 9, 7, 115, 120, 120, 127, 127, 127, 127, 127, 127 };
                gs1 (a[f], put (lo[f], hi[f]));
                break;
            }
            case Page::Eq:
            {
                static const uint32_t a[] = { 0x400200, 0x400201, 0x400202, 0x400203 };
                gs1 (a[f], (f & 1) ? put (0x34, 0x4C) : put (0, 1));
                break;
            }
            case Page::Efx:
            {
                if (f == 0)
                {
                    const int idx = put (0, sc::InsertionFX::numTypes() - 1);
                    const int code = sc::InsertionFX::typeAt (idx).code;
                    send (msg::gs (0x10, 0x400300, { (uint8_t) (code >> 8), (uint8_t) (code & 0xFF) }));
                }
                else if (f == 1) send (msg::gsPart4x (state.part, 0x22, put (0, 1)));
                else if (f <= 5) gs1 (0x400303 + (uint32_t) (f - 2), put (0, 127));
                else if (f <= 8) gs1 (0x400317 + (uint32_t) (f - 6), put (0, 127));
                else gs1 (0x400316, put (0, 127));
                break;
            }
            case Page::System:
            {
                switch (f)
                {
                    case 0:
                    {
                        const int v = (cur + (d > 0 ? 1 : 2)) % 3;
                        remember (key, v);
                        send (v == 0 ? msg::gsReset() : (v == 1 ? msg::gmOn() : msg::gm2On()));
                        break;
                    }
                    case 1: send (msg::internal (msg::IC_InputPort, put (0, 3), 0)); break;
                    case 2:
                    {
                        const int v = juce::jlimit (32, 256, (cur / 32 + d) * 32);
                        remember (key, v);
                        send (msg::internal (msg::IC_Polyphony, v >> 7, v & 127));
                        break;
                    }
                    case 3:
                        state.lcdColour = (state.lcdColour + d + LcdDisplay::numColours() * 8) % LcdDisplay::numColours();
                        proc.lcdColour = state.lcdColour;
                        break;
                    case 4: gs1 (0x400004, put (0, 127)); break;
                    case 5: gs1 (0x400005, 64 + put (-24, 24)); break;
                    case 6:
                    {
                        const int cents = put (-100, 100);
                        const int v = 0x400 + cents * 10;
                        send (msg::gs (0x10, 0x400000, { (uint8_t) ((v >> 12) & 15), (uint8_t) ((v >> 8) & 15), (uint8_t) ((v >> 4) & 15), (uint8_t) (v & 15) }));
                        break;
                    }
                    case 7: showBankMenu(); break;
                    case 8: send (msg::internal (msg::IC_Realism, put (0, 3), 0)); break;
                    case 9:
                        proc.setOverlays (put (0, 1) != 0);
                        flash (proc.overlaysEnabled() ? "OVERLAY ON" : "OVERLAY OFF");
                        break;
                    default: break;
                }
                break;
            }
            case Page::Play: case Page::kCount: default: break;
        }
        refreshLcd();
    }

    // ---- preview / panic ----
    void previewState (bool down)
    {
        if (down && previewNotes.empty())
        {
            const auto& pi = snap.part[state.part];
            if (pi.rxChannel >= 16) { flash ("MIDI CH OFF"); return; }
            previewPort = state.part / 16;
            previewChannel = pi.rxChannel;
            previewNotes = pi.drum ? std::vector<int> { 36, 42, 49 } : std::vector<int> { 60, 64, 67, 72 };
            for (int k : previewNotes) send ({ (uint8_t) (0x90 | previewChannel), (uint8_t) k, 100 }, previewPort);
        }
        else if (! down && ! previewNotes.empty())
        {
            for (int k : previewNotes) send ({ (uint8_t) (0x80 | previewChannel), (uint8_t) k, 0 }, previewPort);
            previewNotes.clear();
        }
    }

    void panicAll()
    {
        proc.stopMidiFile();
        send (msg::internal (msg::IC_AllSoundOff, 0, 0));
        for (int port = 0; port < sc::kNumPorts; ++port)
            for (int ch = 0; ch < 16; ++ch)
            {
                send ({ (uint8_t) (0xB0 | ch), 64, 0 }, port);
                send ({ (uint8_t) (0xB0 | ch), 121, 0 }, port);
            }
        flash ("ALL SOUND OFF");
    }

    // ---- files ----
    void showBankMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Sound bank: " + proc.getBankName());
        m.addItem (1, "Load SoundFont (.sf2)...");
        m.addItem (2, "Use the built-in GM bank");
        m.addSeparator();
        m.addItem (3, "Show the SoundFont folder");
        m.addItem (4, "Show the overlay folder (piano etc.)");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (bankBtn), [this] (int r)
        {
            if (r == 1)
            {
                chooser = std::make_unique<juce::FileChooser> ("Load a SoundFont 2 bank", SoundCompasProcessor::userSoundFontFolder(), "*.sf2");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (f.existsAsFile()) { proc.loadBank (f); flash ("LOADING SF2"); }
                });
            }
            else if (r == 2) { proc.loadBank ({}); flash ("BUILT-IN BANK"); }
            else if (r == 3)
            {
                auto dir = SoundCompasProcessor::userSoundFontFolder();
                dir.createDirectory();
                dir.startAsProcess();
            }
            else if (r == 4)
            {
                auto dir = SoundCompasProcessor::overlayFolder();
                dir.createDirectory();
                dir.startAsProcess();
            }
        });
    }

    void openMidiFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a Standard MIDI File", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.mid;*.midi");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile()) loadAndPlay (f);
        });
    }

    void loadAndPlay (const juce::File& f)
    {
        juce::String err;
        if (proc.loadMidiFile (f, err)) { proc.playMidiFile(); flash ("PLAY " + f.getFileNameWithoutExtension().toUpperCase()); }
        else flash ("MIDI FILE ERROR");
    }
};

// ===================================================================================================
SoundCompasEditor::SoundCompasEditor (SoundCompasProcessor& p) : AudioProcessorEditor (p)
{
    setLookAndFeel (&lnf);
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);
    setResizable (true, true);
    setResizeLimits (kBaseW / 2, kBaseH / 2, kBaseW * 3 / 2, kBaseH * 3 / 2);
    getConstrainer()->setFixedAspectRatio ((double) kBaseW / (double) kBaseH);
    setSize (kBaseW * 85 / 100, kBaseH * 85 / 100);
    startTimerHz (30);
}

SoundCompasEditor::~SoundCompasEditor()
{
    stopTimer();
    content.reset();
    setLookAndFeel (nullptr);
}

void SoundCompasEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff040405)); }

void SoundCompasEditor::resized()
{
    const float s = (float) getWidth() / (float) kBaseW;
    content->setTransform (juce::AffineTransform::scale (s));
    content->setBounds (0, 0, kBaseW, kBaseH);
}

bool SoundCompasEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".sf2") || f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi")) return true;
    return false;
}

void SoundCompasEditor::filesDropped (const juce::StringArray& files, int, int) { content->dropFiles (files); }

void SoundCompasEditor::timerCallback() { content->tick(); }
