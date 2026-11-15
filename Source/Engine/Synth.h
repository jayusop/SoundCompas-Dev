// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - the sound module: 64 GS parts, voice allocation, system effects, MIDI / SysEx handling
#pragma once

#include "Effects.h"
#include "InsertionFX.h"
#include "Part.h"
#include "Voice.h"
#include <vector>

namespace sc
{
class Synth
{
public:
    static constexpr int kMaxPolyphony = 256;
    static constexpr int kExtraVoices = 64; // voices fading out after being stolen

    Synth();

    void prepare (double sampleRate, int maxBlock);
    /** Audio thread. Stops every voice; pass nullptr to unload. The bank must outlive its use. */
    void setBank (const SoundBank* bank);
    const SoundBank* bank() const { return sf; }

    /** Any complete MIDI message (channel, system exclusive). port: 0..3 = A..D. */
    void midi (const uint8_t* data, int size, int port);
    /** Renders n samples (overwrites L / R). */
    void render (float* L, float* R, int n);

    void systemReset (SystemMode mode);
    void allSoundOff();

    void setPolyphony (int numVoices) { polyphony = std::clamp (numVoices, 16, kMaxPolyphony); }
    int getPolyphony() const { return polyphony; }

    /** Realism 0..3 (OFF / LIGHT / NORMAL / RICH): per-note humanizing, velocity brightness, intonation drift
        and piano damper resonance on top of the SF2 / GS model. OFF renders exactly like a plain Sound Canvas
        style engine. A device setting: GS / GM resets leave it alone. */
    void setRealism (int level) { realism = std::clamp (level, 0, 3); }
    int getRealism() const { return realism; }
    static const char* realismName (int level);

    // ---- state (read by the processor for the display snapshot / state save) ----
    Part parts[kNumParts];
    DrumMap drumMaps[2];
    SystemMode mode = SystemMode::GS;
    int masterVolume = 127;      // 0..127 (GS 40 00 04; universal master volume is mapped to it)
    float masterTuneCents = 0;
    int masterKeyShift = 0;
    int masterPan = 64;
    ReverbParams reverbP;
    ChorusParams chorusP;
    DelayParams delayP;
    EqParams eqP;
    InsertionFX efx;
    int inputPort = 0;           // the port the host / device MIDI input feeds

    // display messages (SysEx) and activity
    char displayText[33] {};
    uint64_t displayTextStamp = 0;   // sample counter when received (0 = none)
    uint8_t dotBitmap[16][16] {};
    uint64_t dotStamp = 0;
    char eventText[24] {};
    uint64_t eventStamp = 0;
    float partMeter[kNumParts] {};   // note-on level peak, collected (and cleared) by the processor
    uint32_t portActivity[kNumPorts] {};
    uint64_t sampleClock = 0;
    double sampleRate = 48000.0;

    int activeVoices() const;
    void setPartMute (int part, bool m);
    void setPartTone (int part, int msb, int lsb, int program);
    /** Re-resolves every part's preset (after a bank change). */
    void refreshTones();

    static const char* modeName (SystemMode m);

    /** After writing parts[] / effect parameters directly (state restore): */
    void rebuildRouting();
    void applyEffectParams();

private:
    const SoundBank* sf = nullptr;
    std::vector<Voice> voices;
    int polyphony = 256;
    int realism = 2;
    uint64_t ageCounter = 0;
    uint64_t routing[kNumPorts][16] {};
    dsp::Rng rng;

    GSReverb reverb;
    GSChorus chorus;
    GSDelay delay;
    GSEq eq;
    MasterLimiter limiter;
    DamperResonance resonance;
    float bRes[kBlock];
    bool resKeys[128] {};
    dsp::Smoothed masterGain;
    int maxBlock = 512;

    // per-block buses
    float bDryL[kBlock], bDryR[kBlock], bRevL[kBlock], bRevR[kBlock], bChoL[kBlock], bChoR[kBlock],
          bDlyL[kBlock], bDlyR[kBlock], bEfxL[kBlock], bEfxR[kBlock], bMono[kBlock], bMono2[kBlock];
    PartRT rt[kNumParts];
    bool partActive[kNumParts] {};

    void channelMessage (Part& p, uint8_t status, uint8_t d1, uint8_t d2);
    void noteOn (Part& p, int key, int vel);
    void noteOff (Part& p, int key);
    void controlChange (Part& p, int cc, int v);
    void programChange (Part& p, int program);
    void dataEntry (Part& p, int value, bool msb);
    void resetControllers (Part& p);
    void computeRT (const Part& p, PartRT& r) const;
    Voice* allocateVoice();
    void releasePart (Part& p, bool kill);
    const SoundBank::Preset* resolveTone (int msb, int program, bool drum, bool& fallback) const;
    void applyTone (Part& p);
    void setEvent (const char* text);

    // system exclusive (SysEx.cpp)
    void sysEx (const uint8_t* d, int n, int port);
    void gsWrite (int portPair, uint32_t addr, const uint8_t* data, int len);
    void gsPartWrite (Part& p, int block, int offset, const uint8_t* data, int len);
    void scDisplayWrite (uint32_t addr, const uint8_t* data, int len);
    void internalCommand (const uint8_t* d, int n);

    friend struct SynthAccess;
};

/** Helpers that build messages for the synth (used by the editor and tests). */
namespace msg
{
    std::vector<uint8_t> gsReset();
    std::vector<uint8_t> gmOn();
    std::vector<uint8_t> gm2On();
    /** GS DT1 with the Roland checksum. dev 0x10 addresses ports A/B, 0x11 ports C/D. */
    std::vector<uint8_t> gs (int dev, uint32_t addr, std::initializer_list<uint8_t> data);
    /** Part parameter (40 1x yy) for any of the 64 parts. */
    std::vector<uint8_t> gsPart (int part, int offset, std::initializer_list<uint8_t> data);
    /** Part controller block (40 2x yy) */
    std::vector<uint8_t> gsPartCtrl (int part, int offset, int value);
    /** Part 40 4x yy block */
    std::vector<uint8_t> gsPart4x (int part, int offset, int value);
    /** SoundCompas internal command (manufacturer 0x7D): mute etc. */
    std::vector<uint8_t> internal (int cmd, int a, int b);
    std::vector<uint8_t> internalTone (int part, int msb, int lsb, int program);
    enum InternalCmd { IC_Mute = 1, IC_Tone = 2, IC_Polyphony = 3, IC_InputPort = 4, IC_AllSoundOff = 5, IC_Realism = 6 };
}
} // namespace sc
