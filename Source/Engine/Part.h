// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - GS part (Sound Canvas "part" = one multitimbral channel strip) and global state
#pragma once

#include "SoundBank.h"
#include <cstdint>

namespace sc
{
constexpr int kNumPorts = 4;
constexpr int kPartsPerPort = 16;
constexpr int kNumParts = kNumPorts * kPartsPerPort; // A01..D16, as on the SC-8850

enum class SystemMode { GM, GM2, GS };

/** GS controller sources (40 2x yy blocks) */
enum CtrlSrc { CS_MOD = 0, CS_BEND, CS_CAF, CS_PAF, CS_CC1, CS_CC2, kNumCtrlSrc };

/** One GS controller destination block: raw 7-bit values as received, plus decoded values. */
struct CtrlDest
{
    uint8_t raw[11] {};
    float pitchSemis = 0, tvfCents = 0, ampFrac = 0, lfoRateHz = 0, lfoPitchCents = 0, lfoTvfCents = 0, lfoAmpFrac = 0;

    void decode()
    {
        pitchSemis = (float) ((int) raw[0] - 64);
        tvfCents = ((float) raw[1] - 64.0f) * (9600.0f / 64.0f);
        ampFrac = ((float) raw[2] - 64.0f) / 64.0f;
        lfoRateHz = ((float) raw[3] - 64.0f) * (10.0f / 64.0f);
        lfoPitchCents = (float) raw[4] * (600.0f / 127.0f);
        lfoTvfCents = (float) raw[5] * (2400.0f / 127.0f);
        lfoAmpFrac = (float) raw[6] / 127.0f;
        // LFO2 (raw 7..10) shares the voice LFO: its depths add to LFO1
        lfoPitchCents += (float) raw[8] * (600.0f / 127.0f);
        lfoTvfCents += (float) raw[9] * (2400.0f / 127.0f);
        lfoAmpFrac += (float) raw[10] / 127.0f;
    }
};

/** Drum instrument edits (GS drum map / NRPN). -1 = use the drum kit's own value. */
struct DrumNote
{
    int8_t pitch = -1, level = -1, group = -1, pan = -1, reverb = -1, chorus = -1, delay = -1, rxNoteOff = -1, rxNoteOn = -1;
};

struct DrumMap
{
    DrumNote note[128];
    void reset() { for (auto& n : note) n = DrumNote(); }
};

/** Receive switches (40 1x 03..12) */
enum RxFlag
{
    RX_PitchBend = 0, RX_ChPressure, RX_ProgramChange, RX_ControlChange, RX_PolyPressure, RX_NoteMessage, RX_RPN,
    RX_NRPN, RX_Modulation, RX_Volume, RX_Panpot, RX_Expression, RX_Hold1, RX_Portamento, RX_Sostenuto, RX_Soft,
    kNumRx
};

struct Part
{
    int index = 0;                 // 0..63 (port = index / 16)
    int rxChannel = 0;             // 0..15, 16 = off
    bool mute = false;

    // tone
    int bankMSB = 0, bankLSB = 0, program = 0;
    int ccBankMSB = 0, ccBankLSB = 0;  // received CC#0/#32, applied at the next program change
    int drumMap = 0;               // 0 = normal part, 1 / 2 = rhythm part using drum map 1 / 2
    const SoundBank::Preset* preset = nullptr;
    char toneName[24] {};
    bool toneFallback = false;     // the requested variation was missing; a capital tone sounds instead

    uint8_t cc[128] {};
    int pitchBend = 0;             // -8192 .. 8191
    int bendRangeCents = 0;        // RPN #0 LSB part
    float fineTuneCents = 0;       // RPN #1
    int coarseTune = 0;            // RPN #2 (semitones)
    int keyShift = 0;              // 40 1x 16 (semitones)
    int velDepth = 64, velOffset = 64;
    int keyLo = 0, keyHi = 127;
    bool mono = false;
    int assignMode = 1;            // 0 single, 1 limited multi, 2 full multi
    float scaleTune[12] {};        // cents
    int cc1Number = 16, cc2Number = 17;
    uint8_t chanPressure = 0;
    uint8_t polyPressure[128] {};
    bool efx = false, eqOn = true;
    bool rx[kNumRx] {};
    CtrlDest ctrl[kNumCtrlSrc];

    // RPN / NRPN parser state
    int rpnMSB = 127, rpnLSB = 127, nrpnMSB = 127, nrpnLSB = 127;
    bool nrpnSelected = false;
    int dataMsb = 64;              // last data entry MSB (RPN fine tune)

    // performance state
    int lastNote = -1;             // for portamento
    uint8_t keyDown[128] {};
    bool sostenutoKeys[128] {};

    bool isDrum() const { return drumMap != 0; }
    int port() const { return index / kPartsPerPort; }

    float level() const { return cc[7]; }
    void reset (int idx, SystemMode mode)
    {
        const int ch = idx % kPartsPerPort;
        *this = Part();
        index = idx;
        rxChannel = ch;
        drumMap = (ch == 9) ? 1 : 0;
        bankMSB = bankLSB = program = 0;
        cc[7] = 100; cc[10] = 64; cc[11] = 127; cc[91] = 40; cc[93] = 0; cc[94] = 0;
        cc[71] = cc[72] = cc[73] = cc[74] = cc[75] = cc[76] = cc[77] = cc[78] = 64;
        for (auto& r : rx) r = true;
        for (int s = 0; s < kNumCtrlSrc; ++s)
        {
            auto& c = ctrl[s];
            for (auto& r : c.raw) r = 0;
            c.raw[0] = 0x40; c.raw[1] = 0x40; c.raw[2] = 0x40; c.raw[3] = 0x40; c.raw[7] = 0x40;
        }
        ctrl[CS_MOD].raw[4] = 0x0A;      // GS default: modulation wheel = 47 cents vibrato
        ctrl[CS_BEND].raw[0] = 0x42;     // pitch bend range +-2 semitones
        for (auto& c : ctrl) c.decode();
        if (mode == SystemMode::GM2)
            ctrl[CS_MOD].lfoPitchCents = 50.0f; // GM2 modulation depth range default
        cc1Number = 16; cc2Number = 17;
        velDepth = velOffset = 64;
    }
    int vibRate() const { return cc[76]; }
    int vibDepth() const { return cc[77]; }
    int vibDelay() const { return cc[78]; }
    int tvfCutoff() const { return cc[74]; }
    int tvfReso() const { return cc[71]; }
    int envAttack() const { return cc[73]; }
    int envDecay() const { return cc[75]; }
    int envRelease() const { return cc[72]; }
};

/** Real-time values of a part, recomputed once per control block and shared by all its voices. */
struct PartRT
{
    float pitchCents = 0;     // bend, tuning, key shift, controllers
    float tvfCents = 0;       // controllers + TVF cutoff offset
    float qCb = 0;            // resonance offset (centibels)
    float ampMul = 1;         // controller amplitude
    float gain = 1;           // volume x expression (linear)
    float pan = 0;            // -500 .. 500 (SF2 pan units)
    float lfoRateMul = 1, lfoRateAdd = 0, lfoPitchCents = 0, lfoTvfCents = 0, lfoAmpFrac = 0;
    float rev = 0, cho = 0, dly = 0;
    float vibDepthCents = 0;
    bool soft = false;
    float resSend = 0;        // realism: piano parts feed the damper resonance
};

/** GS effect parameter blocks (raw 7-bit values as on the Sound Canvas) */
struct ReverbParams { int macro = 4, character = 4, preLpf = 0, level = 64, time = 64, delayFeedback = 0, preDelay = 0; };
struct ChorusParams { int macro = 2, preLpf = 0, level = 64, feedback = 8, delay = 80, rate = 3, depth = 19, toReverb = 0, toDelay = 0; };
struct DelayParams
{
    int macro = 0, preLpf = 0, timeCenter = 97, ratioLeft = 1, ratioRight = 1, levelCenter = 127, levelLeft = 0,
        levelRight = 0, level = 64, feedback = 80, toReverb = 0;
};
struct EqParams { int lowFreq = 0, lowGain = 64, highFreq = 0, highGain = 64; };
struct EfxParams
{
    int type = 0x0000;                 // MSB << 8 | LSB, 0x0000 = thru
    uint8_t param[20] {};
    int toReverb = 40, toChorus = 0, toDelay = 0;
    int ctrlSrc1 = 0, ctrlDepth1 = 64, ctrlSrc2 = 0, ctrlDepth2 = 64;
    bool sendEq = true;
};
} // namespace sc
