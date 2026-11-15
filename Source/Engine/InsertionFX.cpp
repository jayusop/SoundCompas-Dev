// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "InsertionFX.h"

#include <juce_dsp/juce_dsp.h>

namespace sc
{
using namespace dsp;

namespace
{
enum Algo
{
    A_Thru = 0, A_StereoEQ, A_Spectrum, A_Enhancer, A_Humanizer, A_Overdrive, A_Distortion, A_Phaser, A_AutoWah,
    A_Rotary, A_StFlanger, A_StepFlanger, A_Tremolo, A_AutoPan, A_Compressor, A_Limiter, A_HexaChorus,
    A_TremChorus, A_StChorus, A_SpaceD, A_Chorus3D, A_StDelay, A_ModDelay, A_Tap3Delay, A_Tap4Delay,
    A_TmCtrlDelay, A_Reverb, A_GateReverb, A_Delay3D, A_PitchShift2, A_FbPitchShift, A_Auto3D, A_Manual3D,
    A_LoFi1, A_LoFi2,
    A_OdCho = 40, A_OdFlg, A_OdDly, A_DsCho, A_DsFlg, A_DsDly, A_EhCho, A_EhFlg, A_EhDly, A_ChoDly, A_FlgDly,
    A_ChoFlg, A_RotaryMulti
};

// Default parameter sets. Index 15 = balance (wet), 16/17 = low/high gain (64 = 0 dB), 18 = pan, 19 = level.
#define P20(a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,bal,lo,hi,pan,lev) { a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,bal,lo,hi,pan,lev }

const EfxTypeInfo kTypes[] = {
    { 0x0000, "Thru",             A_Thru,        P20(0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,64,64,64,127),   { "", "", "", "" } },
    { 0x0100, "Stereo-EQ",        A_StereoEQ,    P20(1,68,0,66,60,1,64,90,1,64,0,0,0,0,0,127,64,64,64,127), { "LowFreq", "LowGain", "HiFreq", "HiGain" } },
    { 0x0101, "Spectrum",         A_Spectrum,    P20(64,64,68,66,64,68,70,66,1,0,0,0,0,0,0,127,64,64,64,127), { "250Hz", "500Hz", "1kHz", "1.25kHz" } },
    { 0x0102, "Enhancer",         A_Enhancer,    P20(64,64,0,0,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,127), { "Sens", "Mix", "", "" } },
    { 0x0103, "Humanizer",        A_Humanizer,   P20(0,3,30,90,40,0,0,0,0,0,0,0,0,0,0,127,64,64,64,127), { "Vowel1", "Vowel2", "Rate", "Depth" } },
    { 0x0110, "Overdrive",        A_Overdrive,   P20(48,1,1,0,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,96),  { "Drive", "AmpType", "AmpSw", "" } },
    { 0x0111, "Distortion",       A_Distortion,  P20(76,3,1,0,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,84),  { "Drive", "AmpType", "AmpSw", "" } },
    { 0x0120, "Phaser",           A_Phaser,      P20(36,16,64,80,127,0,0,0,0,0,0,0,0,0,0,127,64,64,64,127), { "Manual", "Rate", "Depth", "Reso" } },
    { 0x0121, "Auto Wah",         A_AutoWah,     P20(1,40,40,80,20,60,1,0,0,0,0,0,0,0,0,127,64,64,64,110), { "Filter", "Sens", "Manual", "Peak" } },
    { 0x0122, "Rotary",           A_Rotary,      P20(10,100,40,127,12,110,50,127,96,0,0,0,0,0,0,127,64,64,64,127), { "LoSlow", "LoFast", "LoAccel", "LoLevel" } },
    { 0x0123, "Stereo Flanger",   A_StFlanger,   P20(12,18,40,90,64,0,0,0,0,0,0,0,0,0,0,80,64,64,64,127), { "PreDly", "Rate", "Depth", "Fb" } },
    { 0x0124, "Step Flanger",     A_StepFlanger, P20(12,18,50,90,64,70,0,0,0,0,0,0,0,0,0,80,64,64,64,127), { "PreDly", "Rate", "Depth", "Fb" } },
    { 0x0125, "Tremolo",          A_Tremolo,     P20(1,60,96,0,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,127), { "Wave", "Rate", "Depth", "" } },
    { 0x0126, "Auto Pan",         A_AutoPan,     P20(1,40,96,0,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,127), { "Wave", "Rate", "Depth", "" } },
    { 0x0130, "Compressor",       A_Compressor,  P20(30,90,80,0,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,110), { "Attack", "Sustain", "Post", "" } },
    { 0x0131, "Limiter",          A_Limiter,     P20(70,40,3,80,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,110), { "Thresh", "Release", "Ratio", "Post" } },
    { 0x0140, "Hexa Chorus",      A_HexaChorus,  P20(20,18,60,0,80,0,0,0,0,0,0,0,0,0,0,64,64,64,64,127), { "PreDly", "Rate", "Depth", "Fb" } },
    { 0x0141, "Tremolo Chorus",   A_TremChorus,  P20(20,18,60,0,64,60,90,0,0,0,0,0,0,0,0,64,64,64,64,127), { "PreDly", "Rate", "Depth", "Fb" } },
    { 0x0142, "Stereo Chorus",    A_StChorus,    P20(24,14,64,0,64,0,0,0,0,0,0,0,0,0,0,64,64,64,64,127), { "PreDly", "Rate", "Depth", "Fb" } },
    { 0x0143, "Space D",          A_SpaceD,      P20(16,10,50,0,96,0,0,0,0,0,0,0,0,0,0,64,64,64,64,127), { "PreDly", "Rate", "Depth", "Fb" } },
    { 0x0144, "3D Chorus",        A_Chorus3D,    P20(20,16,64,0,127,0,0,0,0,0,0,0,0,0,0,64,64,64,64,127), { "PreDly", "Rate", "Depth", "Fb" } },
    { 0x0150, "Stereo Delay",     A_StDelay,     P20(90,96,80,60,0,0,0,0,0,0,0,0,0,0,0,40,64,64,64,127), { "TimeL", "TimeR", "Fb", "HfDamp" } },
    { 0x0151, "Mod Delay",        A_ModDelay,    P20(88,92,80,60,20,40,0,0,0,0,0,0,0,0,0,40,64,64,64,127), { "TimeL", "TimeR", "Fb", "HfDamp" } },
    { 0x0152, "3 Tap Delay",      A_Tap3Delay,   P20(97,90,94,80,60,0,0,0,0,0,0,0,0,0,0,40,64,64,64,127), { "TimeC", "TimeL", "TimeR", "Fb" } },
    { 0x0153, "4 Tap Delay",      A_Tap4Delay,   P20(97,85,91,94,80,60,0,0,0,0,0,0,0,0,0,40,64,64,64,127), { "Time1", "Time2", "Time3", "Time4" } },
    { 0x0154, "Tm Ctrl Delay",    A_TmCtrlDelay, P20(96,40,80,60,0,0,0,0,0,0,0,0,0,0,0,40,64,64,64,127), { "Time", "Accel", "Fb", "HfDamp" } },
    { 0x0155, "Reverb",           A_Reverb,      P20(3,10,60,80,0,0,0,0,0,0,0,0,0,0,0,50,64,64,64,127), { "Type", "PreDly", "Time", "HfDamp" } },
    { 0x0156, "Gate Reverb",      A_GateReverb,  P20(0,6,60,0,0,0,0,0,0,0,0,0,0,0,0,60,64,64,64,127), { "Type", "PreDly", "Gate", "" } },
    { 0x0157, "3D Delay",         A_Delay3D,     P20(90,96,100,70,60,0,0,0,0,0,0,0,0,0,0,40,64,64,64,127), { "TimeC", "TimeL", "TimeR", "Fb" } },
    { 0x0160, "2 Pitch Shifter",  A_PitchShift2, P20(71,64,57,64,20,64,0,0,0,0,0,0,0,0,0,64,64,64,64,127), { "PitchA", "FineA", "PitchB", "FineB" } },
    { 0x0161, "Fb P.Shifter",     A_FbPitchShift,P20(76,64,60,10,0,0,0,0,0,0,0,0,0,0,0,64,64,64,64,127), { "Pitch", "Fine", "Fb", "PreDly" } },
    { 0x0170, "3D Auto",          A_Auto3D,      P20(0,30,100,0,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,127), { "Azimuth", "Rate", "Depth", "" } },
    { 0x0171, "3D Manual",        A_Manual3D,    P20(20,0,0,0,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,127), { "Azimuth", "", "", "" } },
    { 0x0172, "Lo-Fi 1",          A_LoFi1,       P20(2,3,90,0,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,127), { "PreFilt", "LoFiType", "PostFlt", "" } },
    { 0x0173, "Lo-Fi 2",          A_LoFi2,       P20(4,6,64,20,0,0,0,0,0,0,0,0,0,0,0,127,64,64,64,127), { "Rate", "Bits", "Filter", "Noise" } },
    { 0x0200, "OD -> Chorus",     A_OdCho,       P20(48,1,1,0,0,24,14,64,0,64,0,0,0,0,0,64,64,64,64,96), { "Drive", "AmpType", "AmpSw", "" } },
    { 0x0201, "OD -> Flanger",    A_OdFlg,       P20(48,1,1,0,0,12,18,40,90,64,0,0,0,0,0,80,64,64,64,96), { "Drive", "AmpType", "AmpSw", "" } },
    { 0x0202, "OD -> Delay",      A_OdDly,       P20(48,1,1,0,0,90,96,80,60,0,0,0,0,0,0,40,64,64,64,96), { "Drive", "AmpType", "AmpSw", "" } },
    { 0x0203, "DS -> Chorus",     A_DsCho,       P20(76,3,1,0,0,24,14,64,0,64,0,0,0,0,0,64,64,64,64,84), { "Drive", "AmpType", "AmpSw", "" } },
    { 0x0204, "DS -> Flanger",    A_DsFlg,       P20(76,3,1,0,0,12,18,40,90,64,0,0,0,0,0,80,64,64,64,84), { "Drive", "AmpType", "AmpSw", "" } },
    { 0x0205, "DS -> Delay",      A_DsDly,       P20(76,3,1,0,0,90,96,80,60,0,0,0,0,0,0,40,64,64,64,84), { "Drive", "AmpType", "AmpSw", "" } },
    { 0x0206, "EH -> Chorus",     A_EhCho,       P20(64,64,0,0,0,24,14,64,0,64,0,0,0,0,0,64,64,64,64,127), { "Sens", "Mix", "", "" } },
    { 0x0207, "EH -> Flanger",    A_EhFlg,       P20(64,64,0,0,0,12,18,40,90,64,0,0,0,0,0,80,64,64,64,127), { "Sens", "Mix", "", "" } },
    { 0x0208, "EH -> Delay",      A_EhDly,       P20(64,64,0,0,0,90,96,80,60,0,0,0,0,0,0,40,64,64,64,127), { "Sens", "Mix", "", "" } },
    { 0x0209, "Cho -> Delay",     A_ChoDly,      P20(24,14,64,0,64,90,96,80,60,0,0,0,0,0,0,50,64,64,64,127), { "PreDly", "Rate", "Depth", "Fb" } },
    { 0x020A, "FL -> Delay",      A_FlgDly,      P20(12,18,40,90,64,90,96,80,60,0,0,0,0,0,0,50,64,64,64,127), { "PreDly", "Rate", "Depth", "Fb" } },
    { 0x020B, "Cho -> Flanger",   A_ChoFlg,      P20(24,14,64,0,64,12,18,40,90,64,0,0,0,0,0,70,64,64,64,127), { "PreDly", "Rate", "Depth", "Fb" } },
    { 0x0300, "Rotary Multi",     A_RotaryMulti, P20(30,1,1,0,0,10,100,40,127,12,110,50,127,96,0,127,64,64,64,110), { "Drive", "AmpType", "AmpSw", "" } },
};
#undef P20

/** second stage of a series combination: 0 chorus, 1 flanger, 2 delay, 3 rotary */
int secondBlock (int algo)
{
    if (algo == A_RotaryMulti) return 3;
    if (algo == A_ChoFlg) return 1;
    if (algo == A_ChoDly || algo == A_FlgDly) return 2;
    return (algo - A_OdCho) % 3;
}

float rateHz (int v) { return 0.05f + (float) v * 0.078f; }
float frac (int v) { return (float) v / 127.0f; }

// ---------------------------------------------------------------------------------------------------
struct DriveBlock
{
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    float sr = 48000, drive = 4, outGain = 1, asym = 0.0f;
    bool hard = false, amp = true;
    Biquad pre[2], cab[2], cab2[2], dcb[2];
    OnePoleLP tone[2];

    void prepare (float s, int maxBlock)
    {
        sr = s;
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
        os->initProcessing ((size_t) maxBlock);
    }
    void reset() { if (os) os->reset(); for (int c = 0; c < 2; ++c) { pre[c].reset(); cab[c].reset(); cab2[c].reset(); dcb[c].reset(); tone[c].reset(); } }
    void set (const uint8_t* p, bool distortion)
    {
        hard = distortion;
        drive = distortion ? 2.0f + frac (p[0]) * 120.0f : 1.0f + frac (p[0]) * 24.0f;
        asym = distortion ? 0.05f : 0.18f;
        const int ampType = std::clamp ((int) p[1], 0, 3);
        amp = p[2] != 0;
        outGain = 1.0f / std::sqrt (drive) * (distortion ? 1.6f : 1.25f);
        const float osr = sr * 4.0f;
        for (int c = 0; c < 2; ++c)
        {
            pre[c].highPass (distortion ? 140.0f : 90.0f, 0.7f, osr);
            dcb[c].highPass (25.0f, 0.7f, sr);
            static const float cabLp[4] = { 3200.0f, 4300.0f, 5200.0f, 6000.0f };
            static const float cabPk[4] = { 1400.0f, 1800.0f, 900.0f, 700.0f };
            cab[c].lowPass (amp ? cabLp[ampType] : 9500.0f, 0.8f, sr);
            cab2[c].peak (cabPk[ampType], amp ? 3.5f : 0.0f, 1.1f, sr);
            tone[c].setHz (amp ? 7000.0f : 12000.0f, osr);
        }
    }
    void process (float* L, float* R, int n)
    {
        float* ch[2] = { L, R };
        juce::dsp::AudioBlock<float> blk (ch, 2, (size_t) n);
        auto up = os->processSamplesUp (blk);
        for (size_t c = 0; c < 2; ++c)
        {
            float* x = up.getChannelPointer (c);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
            {
                float v = pre[c].process (x[i]) * drive + asym;
                v = hard ? std::clamp (v * 1.4f, -1.0f, 1.0f) * 0.6f + 0.4f * fastTanh (v) : fastTanh (v);
                x[i] = tone[c].process (v - fastTanh (asym));
            }
        }
        os->processSamplesDown (blk);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) ch[c][i] = dcb[c].process (cab2[c].process (cab[c].process (ch[c][i]))) * outGain;
    }
};

struct PhaserBlock
{
    float sr = 48000, manual = 600, rate = 0.5f, depth = 0.5f, reso = 0.5f, mix = 1.0f, phase = 0;
    float ap[2][8] {}, fbs[2] {};
    void set (const uint8_t* p, float s)
    {
        sr = s;
        manual = 100.0f * std::exp2 (frac (p[0]) * 6.0f);
        rate = rateHz (p[1]); depth = frac (p[2]); reso = frac (p[3]) * 0.92f; mix = frac (p[4]);
    }
    void reset() { std::memset (ap, 0, sizeof (ap)); fbs[0] = fbs[1] = 0; }
    void process (float* L, float* R, int n)
    {
        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            phase += rate / sr; if (phase >= 1.0f) phase -= 1.0f;
            for (int c = 0; c < 2; ++c)
            {
                const float lfo = 0.5f + 0.5f * std::sin (kTwoPi * (phase + (float) c * 0.25f));
                const float f = std::min (sr * 0.45f, manual * std::exp2 (depth * 4.0f * lfo));
                const float t = std::tan (kPi * f / sr);
                const float a = (t - 1.0f) / (t + 1.0f);
                float x = ch[c][i] + fbs[c] * reso;
                for (int s = 0; s < 8; ++s) { const float y = a * x + ap[c][s]; ap[c][s] = x - a * y; x = y; }
                fbs[c] = flushDenormal (x);
                ch[c][i] = ch[c][i] + x * mix;
                ch[c][i] *= 0.7f;
            }
        }
    }
};

struct WahBlock
{
    float sr = 48000, sens = 0.5f, manual = 500, peak = 4, rate = 0.5f, depth = 0.5f, phase = 0;
    bool bp = true, up = true;
    TptSvf f[2];
    EnvFollower env;
    void set (const uint8_t* p, float s)
    {
        sr = s;
        bp = p[0] != 0; sens = frac (p[1]); manual = 200.0f * std::exp2 (frac (p[2]) * 4.5f);
        peak = 0.7f + frac (p[3]) * 12.0f; rate = rateHz (p[4]); depth = frac (p[5]); up = p[6] != 0;
        env.set (3.0f, 90.0f, sr);
    }
    void reset() { f[0].reset(); f[1].reset(); }
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float e = std::min (1.0f, env.process (0.5f * (L[i] + R[i])) * 6.0f * sens);
            phase += rate / sr; if (phase >= 1.0f) phase -= 1.0f;
            const float lfo = 0.5f + 0.5f * std::sin (kTwoPi * phase);
            const float oct = (up ? e : -e) * 3.0f + depth * 2.0f * (lfo - 0.5f);
            const float fc = std::clamp (manual * std::exp2 (oct), 60.0f, sr * 0.42f);
            f[0].set (fc, peak, sr); f[1].set (fc, peak, sr);
            float lo, hi;
            const float bl = f[0].process (L[i], lo, hi); const float yl = bp ? bl : lo;
            const float br = f[1].process (R[i], lo, hi); const float yr = bp ? br : lo;
            L[i] = yl * 1.2f; R[i] = yr * 1.2f;
        }
    }
};

struct RotaryBlock
{
    float sr = 48000;
    float loSlow = 0.7f, loFast = 5.8f, loAcc = 1, loLvl = 1, hiSlow = 0.8f, hiFast = 6.7f, hiAcc = 1, hiLvl = 1, sep = 1;
    bool fast = false;
    float hRate = 0.8f, dRate = 0.7f, hPh = 0, dPh = 0;
    Biquad xlp[2], xhp[2];
    DelayLine hd[2], ddl[2];
    void prepare (float s) { sr = s; for (int c = 0; c < 2; ++c) { hd[c].allocate ((int) (0.01f * sr)); ddl[c].allocate ((int) (0.01f * sr)); } }
    void set (const uint8_t* p, float s)
    {
        sr = s;
        loSlow = 0.1f + frac (p[0]) * 4.0f; loFast = 1.0f + frac (p[1]) * 9.0f; loAcc = 0.3f + frac (p[2]) * 3.0f; loLvl = frac (p[3]);
        hiSlow = 0.1f + frac (p[4]) * 4.0f; hiFast = 1.0f + frac (p[5]) * 9.0f; hiAcc = 0.3f + frac (p[6]) * 3.0f; hiLvl = frac (p[7]);
        sep = frac (p[8]); fast = p[9] != 0;
        for (int c = 0; c < 2; ++c) { xlp[c].lowPass (800.0f, 0.7071f, sr); xhp[c].highPass (800.0f, 0.7071f, sr); }
    }
    void reset() { for (int c = 0; c < 2; ++c) { hd[c].clear(); ddl[c].clear(); xlp[c].reset(); xhp[c].reset(); } }
    void process (float* L, float* R, int n)
    {
        const float hT = fast ? hiFast : hiSlow, dT = fast ? loFast : loSlow;
        const float dt = (float) n / sr;
        hRate += (hT - hRate) * std::min (1.0f, dt * hiAcc * 2.0f);
        dRate += (dT - dRate) * std::min (1.0f, dt * loAcc * 0.9f);
        const float ms = sr * 0.001f;
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (L[i] + R[i]);
            const float lo = xlp[0].process (x), hi = xhp[0].process (x);
            hPh += hRate / sr; if (hPh >= 1.0f) hPh -= 1.0f;
            dPh += dRate / sr; if (dPh >= 1.0f) dPh -= 1.0f;
            const float hs = std::sin (kTwoPi * hPh), hc = std::cos (kTwoPi * hPh);
            const float ds = std::sin (kTwoPi * dPh), dc = std::cos (kTwoPi * dPh);
            hd[0].push (hi); ddl[0].push (lo);
            const float hL = hd[0].read ((1.3f + 0.8f * hs) * ms) * (1.0f - 0.35f * (1.0f - hc) * 0.5f);
            const float hR = hd[0].read ((1.3f - 0.8f * hs * sep) * ms) * (1.0f - 0.35f * (1.0f + hc) * 0.5f * sep);
            const float dL = ddl[0].read ((0.8f + 0.3f * ds) * ms) * (1.0f - 0.22f * (1.0f - dc) * 0.5f);
            const float dR = ddl[0].read ((0.8f - 0.3f * ds * sep) * ms) * (1.0f - 0.22f * (1.0f + dc) * 0.5f * sep);
            L[i] = hL * hiLvl + dL * loLvl;
            R[i] = hR * hiLvl + dR * loLvl;
        }
    }
};

/** Modulated delay: chorus / flanger family. */
struct ModDelayBlock
{
    float sr = 48000, pre = 5, rate = 0.3f, depth = 2, fb = 0, spread = 0.25f, phase = 0, wet = 0.5f;
    int voices = 1;
    bool step = false, tremolo = false, spaceD = false;
    float stepRate = 4, stepPh = 0, held = 0, tremDepth = 0;
    float fbs[2] {};
    DelayLine d[2];
    void prepare (float s) { sr = s; d[0].allocate ((int) (0.1f * sr)); d[1].allocate ((int) (0.1f * sr)); }
    void reset() { d[0].clear(); d[1].clear(); fbs[0] = fbs[1] = 0; }
    void setChorus (const uint8_t* p, float s, int nVoices, float wetMix)
    {
        sr = s; voices = nVoices; step = false; tremolo = false; spaceD = false;
        pre = 1.0f + frac (p[0]) * 30.0f; rate = rateHz (p[1]) * 0.5f; depth = 0.3f + frac (p[2]) * 7.0f;
        fb = frac (p[3]) * 0.8f; spread = 0.1f + frac (p[4]) * 0.4f; wet = wetMix;
    }
    void setFlanger (const uint8_t* p, float s, float wetMix, bool stepped)
    {
        sr = s; voices = 1; step = stepped; tremolo = false; spaceD = false;
        pre = 0.2f + frac (p[0]) * 8.0f; rate = rateHz (p[1]) * 0.4f; depth = frac (p[2]) * 4.0f;
        fb = (frac (p[3]) * 2.0f - 1.0f) * 0.92f; spread = frac (p[4]) * 0.5f; wet = wetMix;
        stepRate = 0.5f + frac (p[5]) * 20.0f;
    }
    void process (float* L, float* R, int n)
    {
        const float ms = sr * 0.001f;
        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            phase += rate / sr; if (phase >= 1.0f) phase -= 1.0f;
            if (step) { stepPh += stepRate / sr; if (stepPh >= 1.0f) { stepPh -= 1.0f; held = std::sin (kTwoPi * phase); } }
            for (int c = 0; c < 2; ++c)
            {
                const float in = ch[c][i];
                d[c].push (flushDenormal (in + fbs[c] * fb));
                float y = 0.0f;
                for (int v = 0; v < voices; ++v)
                {
                    const float ph = phase + spread * (float) c + (float) v / (float) voices;
                    const float lfo = step ? held : std::sin (kTwoPi * ph);
                    y += d[c].read (std::max (1.0f, (pre + depth * (0.5f + 0.5f * lfo)) * ms));
                }
                y /= std::sqrt ((float) voices);
                fbs[c] = y;
                if (tremolo) y *= 1.0f - tremDepth * (0.5f + 0.5f * std::sin (kTwoPi * (phase * 3.0f + (float) c * 0.5f)));
                ch[c][i] = in * (1.0f - wet) + y * wet;
            }
        }
    }
};

struct TremBlock
{
    float sr = 48000, rate = 4, depth = 0.5f, phase = 0;
    int wave = 1;
    bool pan = false;
    void set (const uint8_t* p, float s, bool autopan) { sr = s; wave = std::clamp ((int) p[0], 0, 3); rate = rateHz (p[1]); depth = frac (p[2]); pan = autopan; }
    float shape (float ph) const
    {
        switch (wave)
        {
            case 0: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;          // triangle
            case 2: return std::clamp (std::sin (kTwoPi * ph) * 3.0f, -1.0f, 1.0f);    // square (soft)
            case 3: return 1.0f - 2.0f * ph;                                           // saw
            default: return std::sin (kTwoPi * ph);
        }
    }
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            phase += rate / sr; if (phase >= 1.0f) phase -= 1.0f;
            const float m = shape (phase) * depth;
            if (pan)
            {
                const float a = (m * 0.5f + 0.5f) * kPi * 0.5f;
                const float mono = 0.5f * (L[i] + R[i]);
                L[i] = mono * std::cos (a) * 1.414f; R[i] = mono * std::sin (a) * 1.414f;
            }
            else { const float g = 1.0f - depth * 0.5f + m * 0.5f; L[i] *= g; R[i] *= g; }
        }
    }
};

struct CompBlock
{
    float sr = 48000, thresh = 0.3f, ratio = 4, post = 1, gain = 1;
    EnvFollower env;
    void setComp (const uint8_t* p, float s)
    {
        sr = s;
        env.set (0.2f + frac (p[0]) * 40.0f, 150.0f, sr);
        thresh = dbToGain (-frac (p[1]) * 36.0f); ratio = 4.0f; post = dbToGain (frac (p[2]) * 18.0f);
    }
    void setLimiter (const uint8_t* p, float s)
    {
        sr = s;
        thresh = dbToGain (-frac (127 - p[0]) * 30.0f);
        env.set (0.3f, 20.0f + frac (p[1]) * 600.0f, sr);
        static const float r[4] = { 1.5f, 2.0f, 4.0f, 100.0f };
        ratio = r[std::clamp ((int) p[2], 0, 3)];
        post = dbToGain (frac (p[3]) * 12.0f);
    }
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float e = env.process (std::max (std::abs (L[i]), std::abs (R[i])));
            float g = 1.0f;
            if (e > thresh) g = std::pow (e / thresh, 1.0f / ratio - 1.0f);
            L[i] *= g * post; R[i] *= g * post;
        }
    }
};

/** Up to four taps with feedback; optional modulation and time-change smoothing. */
struct TapDelayBlock
{
    float sr = 48000, fb = 0.3f, wet = 0.3f, rate = 0, depth = 0, phase = 0;
    int numTaps = 2;
    float t[4] {}, g[4] {}, panT[4] {};
    int fbTap = 0;
    Smoothed ts[4];
    DelayLine d[2];
    OnePoleLP damp[2];
    bool cross = false;
    void prepare (float s) { sr = s; d[0].allocate ((int) (2.1f * sr)); d[1].allocate ((int) (2.1f * sr)); for (auto& x : ts) x.setNow (sr * 0.2f); }
    void reset() { d[0].clear(); d[1].clear(); damp[0].reset(); damp[1].reset(); }
    void setTimes (int nTaps, const float* ms, const float* gains, const float* pans, float feedback, int dampV, float wetMix, float smoothSec = 0.06f)
    {
        numTaps = nTaps;
        for (int i = 0; i < nTaps; ++i)
        {
            t[i] = std::clamp (ms[i] * 0.001f * sr, 1.0f, (float) d[0].capacity() - 8.0f);
            g[i] = gains[i]; panT[i] = pans[i];
            ts[i].setTarget (t[i], (int) (smoothSec * sr));
        }
        fb = feedback; wet = wetMix;
        damp[0].setHz (16000.0f / std::exp2 (frac (dampV) * 4.0f), sr);
        damp[1].setHz (16000.0f / std::exp2 (frac (dampV) * 4.0f), sr);
    }
    void process (float* L, float* R, int n)
    {
        const float ms = sr * 0.001f;
        for (int i = 0; i < n; ++i)
        {
            float mod = 0.0f;
            if (depth > 0.0f) { phase += rate / sr; if (phase >= 1.0f) phase -= 1.0f; mod = std::sin (kTwoPi * phase) * depth * ms; }
            float yl = 0.0f, yr = 0.0f, fbl = 0.0f, fbr = 0.0f;
            for (int k = 0; k < numTaps; ++k)
            {
                const float tt = ts[k].next();
                const float a = d[0].read (tt + (k & 1 ? -mod : mod)), bb = d[1].read (tt + (k & 1 ? mod : -mod));
                const float pl = std::cos ((panT[k] * 0.5f + 0.5f) * kPi * 0.5f), pr = std::sin ((panT[k] * 0.5f + 0.5f) * kPi * 0.5f);
                yl += (a + (cross ? bb : 0.0f)) * g[k] * pl * 1.414f;
                yr += ((cross ? a : 0.0f) + bb) * g[k] * pr * 1.414f;
                if (k == fbTap) { fbl = a; fbr = bb; }
            }
            d[0].push (flushDenormal (L[i] + damp[0].process (fbl) * fb));
            d[1].push (flushDenormal (R[i] + damp[1].process (fbr) * fb));
            L[i] = L[i] * (1.0f - wet) + yl * wet;
            R[i] = R[i] * (1.0f - wet) + yr * wet;
        }
    }
};

struct PitchBlock
{
    float sr = 48000, ratioA = 1, ratioB = 1, levelA = 1, levelB = 0, fb = 0, wet = 0.5f, preDelay = 0;
    float window = 2000, phA = 0, phB = 0, fbs = 0;
    DelayLine d;
    void prepare (float s) { sr = s; d.allocate ((int) (0.3f * sr)); window = 0.045f * sr; }
    void reset() { d.clear(); fbs = 0; }
    float shift (float& ph, float ratio)
    {
        ph += (1.0f - ratio) / window; ph -= std::floor (ph);
        const float a = ph, b = ph + 0.5f - std::floor (ph + 0.5f);
        const float wa = std::sin (kPi * a), wb = std::sin (kPi * b);
        return d.read (preDelay + 4.0f + a * window) * wa * wa + d.read (preDelay + 4.0f + b * window) * wb * wb;
    }
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (L[i] + R[i]);
            d.push (flushDenormal (x + fbs * fb));
            const float ya = shift (phA, ratioA);
            const float yb = levelB > 0.0f ? shift (phB, ratioB) : 0.0f;
            fbs = ya;
            L[i] = L[i] * (1.0f - wet) + (ya * levelA + yb * levelB * 0.6f) * wet;
            R[i] = R[i] * (1.0f - wet) + (ya * levelA * 0.6f + yb * levelB) * wet;
        }
    }
};

struct LoFiBlock
{
    float sr = 48000, hold = 1, cnt = 0, hl = 0, hr = 0, q = 32768, noise = 0;
    OnePoleLP preF[2], postF[2];
    Rng rng;
    void set (int rateV, int bitsV, int filtV, int noiseV, float s)
    {
        sr = s;
        hold = 1.0f + (float) std::clamp (rateV, 0, 127) * 0.35f;
        q = std::exp2 (16.0f - (float) std::clamp (bitsV, 0, 13));
        noise = frac (noiseV) * 0.02f;
        for (int c = 0; c < 2; ++c) { preF[c].setHz (sr * 0.45f / hold, sr); postF[c].setHz (1500.0f * std::exp2 (frac (filtV) * 3.5f), sr); }
    }
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float l = preF[0].process (L[i]), r = preF[1].process (R[i]);
            cnt += 1.0f;
            if (cnt >= hold) { cnt -= hold; hl = std::round (l * q) / q; hr = std::round (r * q) / q; }
            L[i] = postF[0].process (hl + rng.bipolar() * noise);
            R[i] = postF[1].process (hr + rng.bipolar() * noise);
        }
    }
};

struct EnhancerBlock
{
    float sens = 0.5f, mix = 0.5f;
    Biquad hp[2];
    void set (const uint8_t* p, float sr) { sens = frac (p[0]); mix = frac (p[1]); for (auto& h : hp) h.highPass (2800.0f, 0.7f, sr); }
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            L[i] += fastTanh (hp[0].process (L[i]) * (1.0f + sens * 8.0f)) * mix * 0.5f;
            R[i] += fastTanh (hp[1].process (R[i]) * (1.0f + sens * 8.0f)) * mix * 0.5f;
        }
    }
};

struct EqBlock
{
    Biquad st[2][8];
    int stages = 0;
    void setStereoEq (const uint8_t* p, float sr)
    {
        stages = 4;
        auto qOf = [] (int v) { static const float q[5] = { 0.5f, 1.0f, 2.0f, 4.0f, 9.0f }; return q[std::clamp (v, 0, 4)]; };
        auto fOf = [] (int v) { return 200.0f * std::exp2 (frac (v) * 5.3f); };
        for (int c = 0; c < 2; ++c)
        {
            st[c][0].lowShelf (p[0] ? 400.0f : 200.0f, (float) std::clamp ((int) p[1] - 64, -12, 12), sr);
            st[c][1].highShelf (p[2] ? 8000.0f : 4000.0f, (float) std::clamp ((int) p[3] - 64, -12, 12), sr);
            st[c][2].peak (fOf (p[4]), (float) std::clamp ((int) p[6] - 64, -12, 12), qOf (p[5]), sr);
            st[c][3].peak (fOf (p[7]), (float) std::clamp ((int) p[9] - 64, -12, 12), qOf (p[8]), sr);
        }
    }
    void setSpectrum (const uint8_t* p, float sr)
    {
        stages = 8;
        static const float f[8] = { 250, 500, 1000, 1250, 2000, 3150, 4000, 8000 };
        const float q = 0.7f + frac (p[8]) * 8.0f;
        for (int c = 0; c < 2; ++c)
            for (int b = 0; b < 8; ++b) st[c][b].peak (f[b], (float) std::clamp ((int) p[b] - 64, -15, 15), q, sr);
    }
    void reset() { for (auto& c : st) for (auto& b : c) b.reset(); }
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
            for (int s = 0; s < stages; ++s) { L[i] = st[0][s].process (L[i]); R[i] = st[1][s].process (R[i]); }
    }
};

struct HumanizerBlock
{
    float sr = 48000, rate = 0.5f, depth = 0.5f, phase = 0;
    int v1 = 0, v2 = 3;
    Biquad bp[2][3];
    int counter = 0;
    void set (const uint8_t* p, float s) { sr = s; v1 = std::clamp ((int) p[0], 0, 4); v2 = std::clamp ((int) p[1], 0, 4); rate = rateHz (p[2]) * 0.5f; depth = frac (p[3]); }
    void process (float* L, float* R, int n)
    {
        //                         a           e           i           o           u
        static const float F[5][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
        for (int i = 0; i < n; ++i)
        {
            if ((counter++ & 31) == 0)
            {
                phase += rate * 32.0f / sr; if (phase >= 1.0f) phase -= 1.0f;
                const float m = depth * (0.5f + 0.5f * std::sin (kTwoPi * phase));
                for (int k = 0; k < 3; ++k)
                {
                    const float f = F[v1][k] + (F[v2][k] - F[v1][k]) * m;
                    bp[0][k].bandPass (f, 6.0f + (float) k * 2.0f, sr); bp[1][k] = bp[0][k];
                }
            }
            float yl = 0, yr = 0;
            for (int k = 0; k < 3; ++k) { const float w = k == 0 ? 1.0f : 0.6f; yl += bp[0][k].process (L[i]) * w; yr += bp[1][k].process (R[i]) * w; }
            L[i] = yl * 2.0f; R[i] = yr * 2.0f;
        }
    }
};

/** "3D": pseudo-binaural panner (interaural delay + head shadow) - manual or auto azimuth. */
struct Pan3DBlock
{
    float sr = 48000, az = 0, rate = 0.3f, depth = 1, phase = 0;
    bool autoMode = false;
    DelayLine d[2];
    OnePoleLP shadow[2];
    void prepare (float s) { sr = s; d[0].allocate ((int) (0.002f * sr) + 8); d[1].allocate ((int) (0.002f * sr) + 8); }
    void set (const uint8_t* p, float s, bool isAuto) { sr = s; autoMode = isAuto; az = (frac (p[0]) * 2.0f - 1.0f); rate = rateHz (p[1]) * 0.3f; depth = frac (p[2]); }
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            float a = az;
            if (autoMode) { phase += rate / sr; if (phase >= 1.0f) phase -= 1.0f; a = std::sin (kTwoPi * phase) * depth; }
            const float x = 0.5f * (L[i] + R[i]);
            d[0].push (x); d[1].push (x);
            const float itd = 0.00066f * sr;
            const float dl = 1.0f + std::max (0.0f, a) * itd, dr = 1.0f + std::max (0.0f, -a) * itd;
            shadow[0].setHz (20000.0f - std::max (0.0f, a) * 16000.0f, sr);
            shadow[1].setHz (20000.0f - std::max (0.0f, -a) * 16000.0f, sr);
            const float gl = std::cos ((a * 0.5f + 0.5f) * kPi * 0.5f) * 1.2f + 0.2f, gr = std::sin ((a * 0.5f + 0.5f) * kPi * 0.5f) * 1.2f + 0.2f;
            L[i] = shadow[0].process (d[0].read (dl)) * gl;
            R[i] = shadow[1].process (d[1].read (dr)) * gr;
        }
    }
};
} // namespace

struct InsertionFX::Blocks
{
    DriveBlock drive;
    PhaserBlock phaser;
    WahBlock wah;
    RotaryBlock rotary;
    ModDelayBlock mod1, mod2;
    TremBlock trem;
    CompBlock comp;
    TapDelayBlock tap;
    GSReverb reverb;
    PitchBlock pitch;
    LoFiBlock lofi;
    EnhancerBlock enh;
    EqBlock eq;
    HumanizerBlock human;
    Pan3DBlock pan3d;
    Biquad postLo[2], postHi[2];
    bool postEq = false;
    float level = 1.0f, panL = 1.0f, panR = 1.0f;
    // gate reverb
    EnvFollower gateEnv;
    float gateTime = 0.2f, gateCount = 0.0f, gateGain = 0.0f;
    int gateType = 0;
    std::vector<float> dryL, dryR;
};

InsertionFX::InsertionFX() : b (std::make_unique<Blocks>()) { setType (0x0000); }
InsertionFX::~InsertionFX() = default;

int InsertionFX::numTypes() { return (int) (sizeof (kTypes) / sizeof (kTypes[0])); }
const EfxTypeInfo& InsertionFX::typeAt (int i) { return kTypes[std::clamp (i, 0, numTypes() - 1)]; }
int InsertionFX::indexOf (int code)
{
    for (int i = 0; i < numTypes(); ++i) if (kTypes[i].code == code) return i;
    return -1;
}
const EfxTypeInfo& InsertionFX::info (int code)
{
    const int i = indexOf (code);
    return kTypes[i < 0 ? 0 : i];
}

void InsertionFX::prepare (float sampleRate, int maxBlock)
{
    sr = sampleRate;
    b->drive.prepare (sr, maxBlock);
    b->rotary.prepare (sr);
    b->mod1.prepare (sr); b->mod2.prepare (sr);
    b->tap.prepare (sr);
    b->reverb.prepare (sr);
    b->pitch.prepare (sr);
    b->pan3d.prepare (sr);
    b->gateEnv.set (1.0f, 60.0f, sr);
    b->dryL.assign ((size_t) std::max (maxBlock, 64), 0.0f);
    b->dryR.assign ((size_t) std::max (maxBlock, 64), 0.0f);
    configure();
    reset();
}

void InsertionFX::reset()
{
    b->drive.reset(); b->phaser.reset(); b->wah.reset(); b->rotary.reset(); b->mod1.reset(); b->mod2.reset();
    b->tap.reset(); b->reverb.clear(); b->pitch.reset(); b->eq.reset();
    for (int c = 0; c < 2; ++c) { b->postLo[c].reset(); b->postHi[c].reset(); }
}

void InsertionFX::setType (int code)
{
    const int idx = indexOf (code);
    const auto& t = kTypes[idx < 0 ? 0 : idx];
    prm.type = t.code;
    for (int i = 0; i < 20; ++i) prm.param[i] = t.defaults[i];
    algo = t.algo;
    configure();
    reset();
}

void InsertionFX::setParam (int index, int value)
{
    if (index < 0 || index >= 20) return;
    prm.param[index] = (uint8_t) std::clamp (value, 0, 127);
    configure();
}

void InsertionFX::setParams (const EfxParams& p)
{
    const bool typeChanged = p.type != prm.type;
    prm = p;
    const int idx = indexOf (p.type);
    algo = kTypes[idx < 0 ? 0 : idx].algo;
    configure();
    if (typeChanged) reset();
}

void InsertionFX::configure()
{
    const uint8_t* p = prm.param;
    auto& B = *b;
    const float wet = frac (p[15]);
    B.level = frac (p[19]);
    const float pan = (frac (p[18]) * 2.0f - 1.0f);
    B.panL = std::min (1.0f, 1.0f - pan); B.panR = std::min (1.0f, 1.0f + pan);
    const int lo = std::clamp ((int) p[16] - 64, -12, 12), hi = std::clamp ((int) p[17] - 64, -12, 12);
    B.postEq = lo != 0 || hi != 0;
    for (int c = 0; c < 2; ++c) { B.postLo[c].lowShelf (200.0f, (float) lo, sr); B.postHi[c].highShelf (4000.0f, (float) hi, sr); }

    auto stereoDelay = [&] (const uint8_t* q, float w, bool mod)
    {
        const float ms[2] = { GSDelay::timeMs (q[0]), GSDelay::timeMs (q[1]) };
        const float gains[2] = { 1.0f, 1.0f }, pans[2] = { -1.0f, 1.0f };
        B.tap.cross = false; B.tap.fbTap = 0;
        B.tap.setTimes (2, ms, gains, pans, frac (q[2]) * 0.9f, q[3], w);
        B.tap.depth = mod ? frac (q[5]) * 3.0f : 0.0f; B.tap.rate = mod ? rateHz (q[4]) * 0.3f : 0.0f;
    };

    switch (algo)
    {
        case A_StereoEQ: B.eq.setStereoEq (p, sr); break;
        case A_Spectrum: B.eq.setSpectrum (p, sr); break;
        case A_Enhancer: B.enh.set (p, sr); break;
        case A_Humanizer: B.human.set (p, sr); break;
        case A_Overdrive: B.drive.set (p, false); break;
        case A_Distortion: B.drive.set (p, true); break;
        case A_Phaser: B.phaser.set (p, sr); break;
        case A_AutoWah: B.wah.set (p, sr); break;
        case A_Rotary: B.rotary.set (p, sr); break;
        case A_StFlanger: B.mod1.setFlanger (p, sr, wet, false); break;
        case A_StepFlanger: B.mod1.setFlanger (p, sr, wet, true); break;
        case A_Tremolo: B.trem.set (p, sr, false); break;
        case A_AutoPan: B.trem.set (p, sr, true); break;
        case A_Compressor: B.comp.setComp (p, sr); break;
        case A_Limiter: B.comp.setLimiter (p, sr); break;
        case A_HexaChorus: B.mod1.setChorus (p, sr, 6, wet); break;
        case A_TremChorus: B.mod1.setChorus (p, sr, 3, wet); B.mod1.tremolo = true; B.mod1.tremDepth = frac (p[6]); break;
        case A_StChorus: B.mod1.setChorus (p, sr, 2, wet); break;
        case A_SpaceD: B.mod1.setChorus (p, sr, 2, wet); B.mod1.spread = 0.5f; break;
        case A_Chorus3D: B.mod1.setChorus (p, sr, 3, wet); B.mod1.spread = 0.33f + frac (p[4]) * 0.17f; break;
        case A_StDelay: stereoDelay (p, wet, false); break;
        case A_ModDelay: stereoDelay (p, wet, true); break;
        case A_Tap3Delay: case A_Delay3D:
        {
            const float ms[3] = { GSDelay::timeMs (p[0]), GSDelay::timeMs (p[1]), GSDelay::timeMs (p[2]) };
            const float g[3] = { 1.0f, 0.8f, 0.8f }, pn[3] = { 0.0f, algo == A_Delay3D ? -1.0f : -0.8f, algo == A_Delay3D ? 1.0f : 0.8f };
            B.tap.cross = algo == A_Delay3D; B.tap.fbTap = 0; B.tap.depth = 0;
            B.tap.setTimes (3, ms, g, pn, frac (p[3]) * 0.9f, p[4], wet);
            break;
        }
        case A_Tap4Delay:
        {
            const float ms[4] = { GSDelay::timeMs (p[0]), GSDelay::timeMs (p[1]), GSDelay::timeMs (p[2]), GSDelay::timeMs (p[3]) };
            const float g[4] = { 1.0f, 0.8f, 0.7f, 0.6f }, pn[4] = { -0.6f, 0.6f, -1.0f, 1.0f };
            B.tap.cross = false; B.tap.fbTap = 0; B.tap.depth = 0;
            B.tap.setTimes (4, ms, g, pn, frac (p[4]) * 0.9f, p[5], wet);
            break;
        }
        case A_TmCtrlDelay:
        {
            const float ms[2] = { GSDelay::timeMs (p[0]), GSDelay::timeMs (p[0]) * 1.01f };
            const float g[2] = { 1.0f, 1.0f }, pn[2] = { -0.4f, 0.4f };
            B.tap.cross = false; B.tap.fbTap = 0; B.tap.depth = 0;
            B.tap.setTimes (2, ms, g, pn, frac (p[2]) * 0.9f, p[3], wet, 0.05f + frac (p[1]) * 1.5f);
            break;
        }
        case A_Reverb: case A_GateReverb:
        {
            ReverbParams rp;
            static const int ch[6] = { 0, 1, 2, 3, 3, 4 };
            rp.character = algo == A_GateReverb ? 5 : ch[std::clamp ((int) p[0], 0, 5)];
            rp.macro = rp.character;
            rp.preDelay = std::clamp ((int) p[1] * 2, 0, 127);
            rp.time = algo == A_GateReverb ? 90 : p[2];
            rp.preLpf = algo == A_GateReverb ? 0 : std::clamp ((int) (p[3] / 18), 0, 7);
            rp.level = 127;
            B.reverb.setParams (rp);
            B.gateType = std::clamp ((int) p[0], 0, 2);
            B.gateTime = 0.01f + frac (p[2]) * 0.45f;
            break;
        }
        case A_PitchShift2:
            B.pitch.ratioA = std::exp2 ((float) (std::clamp ((int) p[0] - 64, -24, 12) * 100 + ((int) p[1] - 64) * 100 / 64) / 1200.0f);
            B.pitch.ratioB = std::exp2 ((float) (std::clamp ((int) p[2] - 64, -24, 12) * 100 + ((int) p[3] - 64) * 100 / 64) / 1200.0f);
            B.pitch.preDelay = frac (p[4]) * 0.05f * sr; B.pitch.levelA = 1.0f; B.pitch.levelB = 1.0f; B.pitch.fb = 0.0f; B.pitch.wet = wet;
            break;
        case A_FbPitchShift:
            B.pitch.ratioA = std::exp2 ((float) (std::clamp ((int) p[0] - 64, -24, 12) * 100 + ((int) p[1] - 64) * 100 / 64) / 1200.0f);
            B.pitch.levelA = 1.0f; B.pitch.levelB = 0.0f; B.pitch.fb = frac (p[2]) * 0.85f; B.pitch.preDelay = frac (p[3]) * 0.05f * sr; B.pitch.wet = wet;
            break;
        case A_Auto3D: B.pan3d.set (p, sr, true); break;
        case A_Manual3D: B.pan3d.set (p, sr, false); break;
        case A_LoFi1:
        {
            static const int rates[10] = { 0, 2, 4, 6, 9, 13, 18, 26, 36, 48 };
            const int t = std::clamp ((int) p[1], 0, 9);
            B.lofi.set (rates[t], 2 + t, p[2], 0, sr);
            break;
        }
        case A_LoFi2: B.lofi.set (p[0] * 4, p[1], p[2], p[3], sr); break;
        case A_OdCho: case A_OdFlg: case A_OdDly: case A_DsCho: case A_DsFlg: case A_DsDly:
        case A_EhCho: case A_EhFlg: case A_EhDly: case A_ChoDly: case A_FlgDly: case A_ChoFlg: case A_RotaryMulti:
        {
            const uint8_t* q = p + 5;
            if (algo <= A_OdDly || algo == A_RotaryMulti) B.drive.set (p, false);
            else if (algo <= A_DsDly) B.drive.set (p, true);
            else if (algo <= A_EhDly) B.enh.set (p, sr);
            else if (algo == A_ChoDly || algo == A_ChoFlg) B.mod1.setChorus (p, sr, 2, 0.5f);
            else if (algo == A_FlgDly) B.mod1.setFlanger (p, sr, 0.5f, false);
            const int second = secondBlock (algo);
            if (second == 0) B.mod2.setChorus (q, sr, 2, wet);
            else if (second == 1) B.mod2.setFlanger (q, sr, wet, false);
            else if (second == 2) stereoDelay (q, wet, false);
            else B.rotary.set (q, sr);
            break;
        }
        default: break;
    }
}

void InsertionFX::process (float* L, float* R, int n)
{
    auto& B = *b;
    if (algo == A_Thru) return;

    switch (algo)
    {
        case A_StereoEQ: case A_Spectrum: B.eq.process (L, R, n); break;
        case A_Enhancer: B.enh.process (L, R, n); break;
        case A_Humanizer: B.human.process (L, R, n); break;
        case A_Overdrive: case A_Distortion:
            B.drive.process (L, R, n);
            for (int i = 0; i < n; ++i) { const float m = 0.5f * (L[i] + R[i]); L[i] = m * B.panL; R[i] = m * B.panR; }
            break;
        case A_Phaser: B.phaser.process (L, R, n); break;
        case A_AutoWah: B.wah.process (L, R, n); break;
        case A_Rotary: B.rotary.process (L, R, n); break;
        case A_StFlanger: case A_StepFlanger: case A_HexaChorus: case A_TremChorus: case A_StChorus: case A_SpaceD:
        case A_Chorus3D: B.mod1.process (L, R, n); break;
        case A_Tremolo: case A_AutoPan: B.trem.process (L, R, n); break;
        case A_Compressor: case A_Limiter: B.comp.process (L, R, n); break;
        case A_StDelay: case A_ModDelay: case A_Tap3Delay: case A_Tap4Delay: case A_TmCtrlDelay: case A_Delay3D:
            B.tap.process (L, R, n); break;
        case A_Reverb: case A_GateReverb:
        {
            const float wet = frac (prm.param[15]);
            float mono[512];
            for (int off = 0; off < n; off += 512)
            {
                const int m = std::min (512, n - off);
                float wl[512] {}, wr[512] {};
                for (int i = 0; i < m; ++i) mono[i] = 0.5f * (L[off + i] + R[off + i]);
                B.reverb.process (mono, wl, wr, m);
                for (int i = 0; i < m; ++i)
                {
                    float g = 1.0f;
                    if (algo == A_GateReverb)
                    {
                        const float e = B.gateEnv.process (mono[i]);
                        if (e > 0.02f) { if (B.gateCount <= 0.0f) B.gateCount = B.gateTime * sr; }
                        if (B.gateCount > 0.0f)
                        {
                            B.gateCount -= 1.0f;
                            const float pos = 1.0f - B.gateCount / (B.gateTime * sr);
                            g = B.gateType == 1 ? pos : 1.0f; // 1 = reverse (rising)
                        }
                        else g = 0.0f;
                        B.gateGain += (g - B.gateGain) * 0.01f;
                        g = B.gateGain;
                    }
                    L[off + i] = L[off + i] * (1.0f - wet) + wl[i] * g * wet;
                    R[off + i] = R[off + i] * (1.0f - wet) + wr[i] * g * wet;
                }
            }
            break;
        }
        case A_PitchShift2: case A_FbPitchShift: B.pitch.process (L, R, n); break;
        case A_Auto3D: case A_Manual3D: B.pan3d.process (L, R, n); break;
        case A_LoFi1: case A_LoFi2: B.lofi.process (L, R, n); break;
        default:
        {
            if (algo <= A_DsDly || algo == A_RotaryMulti) B.drive.process (L, R, n);
            else if (algo <= A_EhDly) B.enh.process (L, R, n);
            else B.mod1.process (L, R, n);
            const int second = secondBlock (algo);
            if (second == 0 || second == 1) B.mod2.process (L, R, n);
            else if (second == 2) B.tap.process (L, R, n);
            else B.rotary.process (L, R, n);
            break;
        }
    }

    if (B.postEq)
        for (int i = 0; i < n; ++i)
        {
            L[i] = B.postHi[0].process (B.postLo[0].process (L[i]));
            R[i] = B.postHi[1].process (B.postLo[1].process (R[i]));
        }
    for (int i = 0; i < n; ++i) { L[i] *= B.level; R[i] *= B.level; }
}
} // namespace sc
