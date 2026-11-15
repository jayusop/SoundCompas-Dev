// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - GS system effects: reverb, chorus, delay, 2-band EQ and the master stage
#pragma once

#include "Dsp.h"
#include "Part.h"

namespace sc
{
const char* reverbTypeName (int macro);
const char* chorusTypeName (int macro);
const char* delayTypeName (int macro);

/** GS reverb macros 0-7: Room 1-3, Hall 1-2, Plate (modulated 8-line FDN with early reflections),
    Delay and Panning Delay. Mono input (as on the Sound Canvas), stereo output. */
class GSReverb
{
public:
    void prepare (float sampleRate);
    void setParams (const ReverbParams& p);
    static ReverbParams macro (int m);
    void clear();
    /** in: mono send; adds the wet signal to outL / outR */
    void process (const float* in, float* outL, float* outR, int n);

private:
    float sr = 48000.0f;
    ReverbParams params;
    int type = 4;

    static constexpr int kLines = 8;
    dsp::DelayLine line[kLines];
    float lineLen[kLines] {}, lineGain[kLines] {}, damp[kLines] {}, dampZ[kLines] {};
    float modDepth = 0, modPhase[kLines] {}, modRate[kLines] {};
    dsp::Allpass diff[4];
    dsp::DelayLine pre;
    float preDelaySamples = 1;
    dsp::OnePoleLP preLpf;
    bool preLpfOn = false;
    dsp::DelayLine er;
    float erTapL[6] {}, erTapR[6] {}, erGainL[6] {}, erGainR[6] {}, erLevel = 0.3f;
    dsp::OnePoleHP dcL, dcR;
    float outGain = 0.5f;
    // delay-type reverbs
    dsp::DelayLine dl, dr;
    float delaySamples = 1, feedback = 0, fbL = 0, fbR = 0;
    dsp::OnePoleLP fbLpL, fbLpR;

    void configure();
};

/** GS chorus macros 0-7: Chorus 1-4, Feedback Chorus, Flanger, Short Delay, Short Delay (FB). */
class GSChorus
{
public:
    void prepare (float sampleRate);
    void setParams (const ChorusParams& p);
    static ChorusParams macro (int m);
    void clear();
    /** in: mono send; adds wet output to outL/R and its sends to revIn / dlyL,R */
    void process (const float* in, float* outL, float* outR, float* revIn, float* dlyL, float* dlyR, int n);

private:
    float sr = 48000.0f;
    ChorusParams params;
    dsp::DelayLine d;
    dsp::OnePoleLP preLpf;
    bool preLpfOn = false;
    float phase = 0, rate = 0.3f, baseDelay = 10, depth = 2, fb = 0, fbState = 0, level = 0.5f, toRev = 0, toDly = 0;
    int taps = 3;
    bool modulated = true;
    dsp::Smoothed baseSm;
};

/** GS delay (SC-88 and later) macros 0-9. Stereo input, centre / left / right taps. */
class GSDelay
{
public:
    void prepare (float sampleRate);
    void setParams (const DelayParams& p);
    static DelayParams macro (int m);
    static float timeMs (int v); // Roland delay time table, 0.1 ms .. 1 s
    void clear();
    void process (const float* inL, const float* inR, float* outL, float* outR, float* revIn, int n);

private:
    float sr = 48000.0f;
    DelayParams params;
    dsp::DelayLine d;
    dsp::OnePoleLP preLpf, fbLp;
    bool preLpfOn = false;
    float tC = 1, tL = 1, tR = 1, gC = 1, gL = 0, gR = 0, level = 0.5f, fb = 0, toRev = 0;
    dsp::Smoothed tCs, tLs, tRs;
};

/** GS 2-band shelving EQ (200 / 400 Hz, 3 / 6 kHz, +-12 dB). */
class GSEq
{
public:
    void prepare (float sampleRate) { sr = sampleRate; setParams (params); }
    void setParams (const EqParams& p);
    void process (float* L, float* R, int n);
    void clear() { lo[0].reset(); lo[1].reset(); hi[0].reset(); hi[1].reset(); }
private:
    float sr = 48000.0f;
    EqParams params;
    dsp::Biquad lo[2], hi[2];
    bool active = false;
};

/** Piano sympathetic / damper resonance: 88 tuned string loops (A0..C8, harmonic comb resonators with
    frequency-dependent loss) excited by the piano parts. A string rings freely while the damper pedal is
    down or while its key is held; otherwise its damper stops it within about 0.1 s. Mono in, stereo out
    (low strings left, high strings right, player's perspective). Adds into outL / outR. */
class DamperResonance
{
public:
    static constexpr int kStrings = 88, kLowKey = 21;
    void prepare (float sampleRate);
    void reset();
    /** pedal 0..1 (CC64 of the piano parts), keyHeld[128] = keys held on them, level = output gain. */
    void process (const float* in, float* outL, float* outR, int n, float pedal, const bool* keyHeld, float level);
    bool isIdle() const { return idle; }
private:
    struct String { int base = 0; int delayI = 1; float frac = 0, lgFree = 0, lgDamp = 0, g = 0, lp = 0, gl = 0.7f, gr = 0.7f; };
    float sr = 48000.0f, damp = 0.55f;
    int mask = 0, w = 0, quietBlocks = 0;
    bool idle = true;
    std::vector<float> lines;
    String str[kStrings];
    dsp::OnePoleLP inLp;
    float hpX = 0, hpY = 0, hpA = 0.995f;
};

/** Transparent look-ahead peak limiter (protects the output when many parts play loudly). */
class MasterLimiter
{
public:
    void prepare (float sampleRate);
    void process (float* L, float* R, int n);
    float gainReductionDb() const { return grDb; }
private:
    static constexpr int kLook = 64;
    float bufL[kLook] {}, bufR[kLook] {};
    float peakWin[kLook] {};
    int w = 0;
    float gain = 1.0f, rel = 0.0f, att = 0.0f, threshold = 0.944f, grDb = 0.0f;
};
} // namespace sc
