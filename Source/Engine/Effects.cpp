// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "Effects.h"

namespace sc
{
using namespace dsp;

const char* reverbTypeName (int m)
{
    static const char* n[] = { "Room 1", "Room 2", "Room 3", "Hall 1", "Hall 2", "Plate", "Delay", "Panning Delay" };
    return n[std::clamp (m, 0, 7)];
}
const char* chorusTypeName (int m)
{
    static const char* n[] = { "Chorus 1", "Chorus 2", "Chorus 3", "Chorus 4", "Feedback Chorus", "Flanger", "Short Delay", "Short Delay FB" };
    return n[std::clamp (m, 0, 7)];
}
const char* delayTypeName (int m)
{
    static const char* n[] = { "Delay 1", "Delay 2", "Delay 3", "Delay 4", "Pan Delay 1", "Pan Delay 2", "Pan Delay 3",
                               "Pan Delay 4", "Delay to Reverb", "Pan Repeat" };
    return n[std::clamp (m, 0, 9)];
}

static float preLpfHz (int v) { return 16000.0f / std::exp2 ((float) v * 0.62f); } // 0 = off, 7 = ~800 Hz

// ===================================================================================================
//  Reverb
// ===================================================================================================
ReverbParams GSReverb::macro (int m)
{
    ReverbParams p;
    p.macro = std::clamp (m, 0, 7);
    p.character = p.macro;
    p.level = 64;
    p.delayFeedback = 0;
    p.preDelay = 0;
    static const int lpf[8] = { 3, 4, 0, 4, 0, 0, 0, 0 };
    static const int tim[8] = { 80, 56, 64, 72, 64, 88, 32, 64 };
    static const int fb[8] = { 0, 0, 0, 0, 0, 0, 40, 32 };
    p.preLpf = lpf[p.macro];
    p.time = tim[p.macro];
    p.delayFeedback = fb[p.macro];
    return p;
}

void GSReverb::prepare (float sampleRate)
{
    sr = sampleRate;
    const float k = sr / 48000.0f;
    for (auto& l : line) l.allocate ((int) (5200 * k) + 64);
    for (auto& a : diff) a.allocate ((int) (1400 * k));
    pre.allocate ((int) (0.13f * sr) + 8);
    er.allocate ((int) (0.12f * sr) + 8);
    dl.allocate ((int) (1.3f * sr));
    dr.allocate ((int) (1.3f * sr));
    dcL.setHz (12.0f, sr); dcR.setHz (12.0f, sr);
    configure();
    clear();
}

void GSReverb::clear()
{
    for (auto& l : line) l.clear();
    for (auto& a : diff) a.d.clear();
    pre.clear(); er.clear(); dl.clear(); dr.clear();
    for (auto& z : dampZ) z = 0.0f;
    fbL = fbR = 0.0f;
    preLpf.reset(); fbLpL.reset(); fbLpR.reset(); dcL.reset(); dcR.reset();
}

void GSReverb::setParams (const ReverbParams& p)
{
    const bool typeChange = p.character != params.character;
    params = p;
    configure();
    if (typeChange) clear();
}

void GSReverb::configure()
{
    type = std::clamp (params.character, 0, 7);
    const float k = sr / 48000.0f;
    preLpfOn = params.preLpf > 0;
    preLpf.setHz (preLpfHz (params.preLpf), sr);
    preDelaySamples = std::max (1.0f, (float) params.preDelay * 0.001f * sr);
    outGain = (float) params.level / 127.0f;

    if (type >= 6)
    {
        // Delay / Panning Delay
        delaySamples = std::max (1.0f, (0.0005f + (float) params.time * 0.0039f) * sr);
        feedback = std::min (0.94f, (float) params.delayFeedback / 127.0f * 0.98f);
        fbLpL.setHz (6500.0f, sr); fbLpR.setHz (6500.0f, sr);
        return;
    }

    //                           Room1  Room2  Room3  Hall1  Hall2  Plate
    static const float size[6] = { 0.42f, 0.55f, 0.68f, 0.88f, 1.00f, 0.62f };
    static const float rtMul[6] = { 0.34f, 0.46f, 0.58f, 0.88f, 1.00f, 0.80f };
    static const float hfRatio[6] = { 0.42f, 0.55f, 0.36f, 0.52f, 0.62f, 0.86f }; // HF decay time / LF decay time
    static const float erLev[6] = { 0.55f, 0.45f, 0.42f, 0.32f, 0.26f, 0.0f };
    static const float diffG[6] = { 0.62f, 0.64f, 0.66f, 0.68f, 0.70f, 0.76f };

    // mutually prime-ish base lengths (samples @ 48 kHz) for the 8 feedback lines
    static const float base[kLines] = { 1557, 1617, 1491, 1422, 1277, 1356, 1188, 1116 };
    const float rt60 = rtMul[type] * 0.3f * std::exp ((float) params.time / 127.0f * std::log (30.0f)); // 0.3..9 s x type
    const float sizeK = size[type] * 2.15f * k;
    const float hf = std::max (0.05f, hfRatio[type]);
    for (int i = 0; i < kLines; ++i)
    {
        lineLen[i] = base[i] * sizeK;
        const float g = std::pow (10.0f, -3.0f * lineLen[i] / (rt60 * sr));
        lineGain[i] = g;
        // Jot absorption filter: one-pole low-pass giving HF decay = hf * LF decay
        const float p = std::log (10.0f) / 4.0f * std::log10 (g) * (1.0f - 1.0f / (hf * hf));
        damp[i] = std::clamp (p, 0.0f, 0.95f);
        modRate[i] = 0.11f + 0.07f * (float) i;
    }
    modDepth = (type == 5 ? 3.0f : 6.0f) * k;
    static const float dlen[4] = { 142, 107, 379, 277 };
    for (int i = 0; i < 4; ++i) { diff[i].len = (int) (dlen[i] * k * (0.8f + 0.4f * size[type])); diff[i].g = diffG[type]; }

    erLevel = erLev[type];
    static const float tL[6] = { 0.0043f, 0.0215f, 0.0225f, 0.0268f, 0.0270f, 0.0298f };
    static const float tR[6] = { 0.0067f, 0.0191f, 0.0233f, 0.0256f, 0.0281f, 0.0306f };
    for (int i = 0; i < 6; ++i)
    {
        const float sc = 0.6f + size[type] * 1.4f;
        erTapL[i] = std::max (1.0f, tL[i] * sc * sr * (0.6f + 0.18f * (float) i));
        erTapR[i] = std::max (1.0f, tR[i] * sc * sr * (0.6f + 0.18f * (float) i));
        erGainL[i] = (i & 1 ? -1.0f : 1.0f) * (0.9f - 0.12f * (float) i);
        erGainR[i] = (i & 1 ? 1.0f : -1.0f) * (0.85f - 0.12f * (float) i);
    }
}

void GSReverb::process (const float* in, float* outL, float* outR, int n)
{
    if (outGain <= 0.0f) return;
    if (type >= 6)
    {
        const bool pan = type == 7;
        for (int i = 0; i < n; ++i)
        {
            float x = in[i];
            if (preLpfOn) x = preLpf.process (x);
            pre.push (x);
            const float xd = pre.read (preDelaySamples);
            const float yl = dl.read (delaySamples), yr = dr.read (delaySamples);
            if (pan) { dl.push (xd + fbLpR.process (yr) * feedback); dr.push (fbLpL.process (yl) * feedback); }
            else { dl.push (xd + fbLpL.process (yl) * feedback); dr.push (xd + fbLpR.process (yr) * feedback); }
            outL[i] += yl * outGain;
            outR[i] += yr * outGain;
        }
        return;
    }

    const float twoPiOverSr = kTwoPi / sr;
    for (int i = 0; i < n; ++i)
    {
        float x = in[i];
        if (preLpfOn) x = preLpf.process (x);
        pre.push (x);
        float xd = pre.read (preDelaySamples);
        er.push (xd);

        // early reflections
        float eL = 0.0f, eR = 0.0f;
        if (erLevel > 0.0f)
            for (int t = 0; t < 6; ++t) { eL += er.read (erTapL[t]) * erGainL[t]; eR += er.read (erTapR[t]) * erGainR[t]; }

        // input diffusion
        float dfs = xd;
        for (auto& a : diff) dfs = a.process (dfs);

        // read the 8 lines (two of them modulated), absorb, mix with a Hadamard matrix
        float y[kLines];
        for (int l = 0; l < kLines; ++l)
        {
            float len = lineLen[l];
            if (l == 1 || l == 6 || l == 3)
            {
                modPhase[l] += modRate[l] * twoPiOverSr;
                if (modPhase[l] > kTwoPi) modPhase[l] -= kTwoPi;
                len += modDepth * std::sin (modPhase[l]);
            }
            float v = line[l].read (len) * lineGain[l];
            dampZ[l] = v * (1.0f - damp[l]) + damp[l] * dampZ[l];
            y[l] = flushDenormal (dampZ[l]);
        }
        // fast Walsh-Hadamard transform (8 points)
        for (int h = 1; h < kLines; h <<= 1)
            for (int a = 0; a < kLines; a += h << 1)
                for (int b = a; b < a + h; ++b) { const float u = y[b], v = y[b + h]; y[b] = u + v; y[b + h] = u - v; }
        const float norm = 0.35355339f;
        for (int l = 0; l < kLines; ++l)
            line[l].push (y[l] * norm + dfs * ((l & 1) ? -0.5f : 0.5f));

        float wl = (y[0] - y[2] + y[4] - y[6]) * 0.25f * norm;
        float wr = (y[1] - y[3] + y[5] - y[7]) * 0.25f * norm;
        wl += eL * erLevel * 0.35f;
        wr += eR * erLevel * 0.35f;
        outL[i] += dcL.process (wl) * outGain * 2.2f;
        outR[i] += dcR.process (wr) * outGain * 2.2f;
    }
}

// ===================================================================================================
//  Chorus
// ===================================================================================================
ChorusParams GSChorus::macro (int m)
{
    ChorusParams p;
    p.macro = std::clamp (m, 0, 7);
    //                     Ch1  Ch2  Ch3  Ch4  FbCh Flg  SDly SDlyFB
    static const int fb[8]  = { 0,   5,   8,  16,  64, 112,   0,  80 };
    static const int dl[8]  = { 112, 80,  80,  64, 127, 127, 127, 127 };
    static const int rt[8]  = { 3,   9,   3,   9,   2,   1,   0,   0 };
    static const int dp[8]  = { 5,  19,  19,  16,  24,   5, 127, 127 };
    p.preLpf = 0; p.level = 64; p.feedback = fb[p.macro]; p.delay = dl[p.macro]; p.rate = rt[p.macro]; p.depth = dp[p.macro];
    p.toReverb = 0; p.toDelay = 0;
    return p;
}

void GSChorus::prepare (float sampleRate)
{
    sr = sampleRate;
    d.allocate ((int) (0.12f * sr));
    setParams (params);
    baseSm.setNow (baseDelay);
    clear();
}

void GSChorus::clear() { d.clear(); fbState = 0.0f; preLpf.reset(); }

void GSChorus::setParams (const ChorusParams& p)
{
    params = p;
    const int m = std::clamp (p.macro, 0, 7);
    preLpfOn = p.preLpf > 0;
    preLpf.setHz (preLpfHz (p.preLpf), sr);
    level = (float) p.level / 127.0f;
    toRev = (float) p.toReverb / 127.0f;
    toDly = (float) p.toDelay / 127.0f;
    rate = (float) p.rate * 0.0775f;
    const float dv = (float) p.delay / 127.0f, dep = (float) p.depth / 127.0f;
    if (m == 5)       { baseDelay = 0.3f + dv * 4.0f;  depth = dep * 2.6f; taps = 1; modulated = true;  fb = (float) p.feedback / 127.0f * 0.9f; }
    else if (m >= 6)  { baseDelay = 2.0f + dv * 70.0f; depth = 0.0f;       taps = 1; modulated = false; fb = (float) p.feedback / 127.0f * 0.8f; }
    else              { baseDelay = 1.5f + dv * 22.0f; depth = 0.4f + dep * 7.0f; taps = 3; modulated = true; fb = (float) p.feedback / 127.0f * 0.85f; }
    baseSm.setTarget (baseDelay, (int) (0.05f * sr));
}

void GSChorus::process (const float* in, float* outL, float* outR, float* revIn, float* dlyL, float* dlyR, int n)
{
    if (level <= 0.0f) return;
    const float msToS = sr * 0.001f;
    const float inc = rate / sr;
    for (int i = 0; i < n; ++i)
    {
        float x = in[i];
        if (preLpfOn) x = preLpf.process (x);
        d.push (x + fbState * fb);
        const float bd = baseSm.next();
        float l = 0.0f, r = 0.0f;
        if (! modulated)
        {
            l = r = d.read (std::max (1.0f, bd * msToS));
            fbState = l;
            // short delay: small stereo offset
            r = d.read (std::max (1.0f, bd * 1.07f * msToS));
        }
        else
        {
            phase += inc; if (phase >= 1.0f) phase -= 1.0f;
            if (taps == 1)
            {
                const float lfoL = std::sin (kTwoPi * phase), lfoR = std::sin (kTwoPi * (phase + 0.25f));
                l = d.read (std::max (1.0f, (bd + depth * (0.5f + 0.5f * lfoL)) * msToS));
                r = d.read (std::max (1.0f, (bd + depth * (0.5f + 0.5f * lfoR)) * msToS));
                fbState = 0.5f * (l + r);
            }
            else
            {
                for (int t = 0; t < 3; ++t)
                {
                    const float pl = phase + (float) t / 3.0f, pr = pl + 1.0f / 6.0f;
                    l += d.read (std::max (1.0f, (bd + depth * (0.5f + 0.5f * std::sin (kTwoPi * pl))) * msToS));
                    r += d.read (std::max (1.0f, (bd + depth * (0.5f + 0.5f * std::sin (kTwoPi * pr))) * msToS));
                }
                l *= 0.42f; r *= 0.42f;
                fbState = 0.5f * (l + r);
            }
        }
        fbState = flushDenormal (fbState);
        const float ol = l * level, orr = r * level;
        outL[i] += ol; outR[i] += orr;
        if (toRev > 0.0f) revIn[i] += 0.5f * (ol + orr) * toRev;
        if (toDly > 0.0f) { dlyL[i] += ol * toDly; dlyR[i] += orr * toDly; }
    }
}

// ===================================================================================================
//  Delay
// ===================================================================================================
float GSDelay::timeMs (int v)
{
    // Roland delay-time table (SC-88): 0.1 ms steps up to 2 ms ... 50 ms steps up to 1000 ms
    struct Seg { int v0; float t0, step; };
    static const Seg seg[] = { { 0, 0.1f, 0.1f }, { 20, 2.0f, 0.2f }, { 35, 5.0f, 0.5f }, { 45, 10.0f, 1.0f },
                               { 55, 20.0f, 2.0f }, { 70, 50.0f, 5.0f }, { 80, 100.0f, 10.0f }, { 90, 200.0f, 20.0f },
                               { 105, 500.0f, 50.0f } };
    v = std::clamp (v, 0, 115);
    for (int i = 8; i >= 0; --i)
        if (v >= seg[i].v0) return std::min (1000.0f, seg[i].t0 + (float) (v - seg[i].v0) * seg[i].step);
    return 0.1f;
}

DelayParams GSDelay::macro (int m)
{
    DelayParams p;
    p.macro = std::clamp (m, 0, 9);
    //                         D1   D2   D3   D4  PD1  PD2  PD3  PD4  D2R  PRep
    static const int tc[10] = { 97, 106, 115,  83, 105, 109, 115,  93, 109, 116 };
    static const int rl[10] = {  1,   1,   1,   1,  12,  12,  12,  12,   1,  21 };
    static const int rr[10] = {  1,   1,   1,   1,  24,  24,  24,  24,   1,  32 };
    static const int lc[10] = { 127, 127, 127, 127,  0,   0,   0,   0, 127,  97 };
    static const int ll[10] = {  0,   0,   0,   0, 125, 125, 120, 120,   0, 127 };
    static const int lr[10] = {  0,   0,   0,   0,  60,  60,  64,  64,   0,  67 };
    static const int fb[10] = { 80,  80,  72,  72,  74,  71,  73,  70,  80,  40 };
    static const int tv[10] = {  0,   0,   0,   0,   0,   0,   0,   0,  64,   0 };
    p.preLpf = 0; p.timeCenter = tc[p.macro]; p.ratioLeft = rl[p.macro]; p.ratioRight = rr[p.macro];
    p.levelCenter = lc[p.macro]; p.levelLeft = ll[p.macro]; p.levelRight = lr[p.macro]; p.level = 64;
    p.feedback = fb[p.macro]; p.toReverb = tv[p.macro];
    return p;
}

void GSDelay::prepare (float sampleRate)
{
    sr = sampleRate;
    d.allocate ((int) (5.0f * sr));
    fbLp.setHz (7000.0f, sr);
    setParams (params);
    tCs.setNow (tC); tLs.setNow (tL); tRs.setNow (tR);
    clear();
}

void GSDelay::clear() { d.clear(); preLpf.reset(); fbLp.reset(); }

void GSDelay::setParams (const DelayParams& p)
{
    params = p;
    preLpfOn = p.preLpf > 0;
    preLpf.setHz (preLpfHz (p.preLpf), sr);
    tC = std::max (1.0f, timeMs (p.timeCenter) * 0.001f * sr);
    tL = std::max (1.0f, tC * (float) std::clamp (p.ratioLeft, 1, 120) * 0.04f);
    tR = std::max (1.0f, tC * (float) std::clamp (p.ratioRight, 1, 120) * 0.04f);
    const float cap = (float) d.capacity() - 4.0f;
    tL = std::min (tL, cap); tR = std::min (tR, cap); tC = std::min (tC, cap);
    gC = (float) p.levelCenter / 127.0f; gL = (float) p.levelLeft / 127.0f; gR = (float) p.levelRight / 127.0f;
    level = (float) p.level / 127.0f;
    fb = ((float) p.feedback - 64.0f) / 64.0f * 0.98f;
    toRev = (float) p.toReverb / 127.0f;
    const int ramp = (int) (0.08f * sr);
    tCs.setTarget (tC, ramp); tLs.setTarget (tL, ramp); tRs.setTarget (tR, ramp);
}

void GSDelay::process (const float* inL, const float* inR, float* outL, float* outR, float* revIn, int n)
{
    if (level <= 0.0f) return;
    for (int i = 0; i < n; ++i)
    {
        float x = 0.5f * (inL[i] + inR[i]);
        if (preLpfOn) x = preLpf.process (x);
        const float c = d.read (tCs.next());
        const float l = d.read (tLs.next()), r = d.read (tRs.next());
        d.push (flushDenormal (x + fbLp.process (c) * fb));
        const float ol = (c * gC + l * gL) * level, orr = (c * gC + r * gR) * level;
        outL[i] += ol; outR[i] += orr;
        if (toRev > 0.0f) revIn[i] += 0.5f * (ol + orr) * toRev;
    }
}

// ===================================================================================================
//  EQ / limiter
// ===================================================================================================
void GSEq::setParams (const EqParams& p)
{
    params = p;
    const float lg = (float) std::clamp (p.lowGain - 64, -12, 12), hg = (float) std::clamp (p.highGain - 64, -12, 12);
    active = lg != 0.0f || hg != 0.0f;
    const float lf = p.lowFreq ? 400.0f : 200.0f, hf = p.highFreq ? 6000.0f : 3000.0f;
    for (int c = 0; c < 2; ++c) { lo[c].lowShelf (lf, lg, sr); hi[c].highShelf (hf, hg, sr); }
}

void GSEq::process (float* L, float* R, int n)
{
    if (! active) return;
    for (int i = 0; i < n; ++i)
    {
        L[i] = hi[0].process (lo[0].process (L[i]));
        R[i] = hi[1].process (lo[1].process (R[i]));
    }
}

void MasterLimiter::prepare (float sampleRate)
{
    att = 1.0f - std::exp (-1.0f / (0.00025f * sampleRate)); // settles well inside the 64-sample look-ahead
    rel = 1.0f - std::exp (-1.0f / (0.150f * sampleRate));
    gain = 1.0f;
    std::fill (std::begin (bufL), std::end (bufL), 0.0f);
    std::fill (std::begin (bufR), std::end (bufR), 0.0f);
    std::fill (std::begin (peakWin), std::end (peakWin), 0.0f);
}

void MasterLimiter::process (float* L, float* R, int n)
{
    float minGain = 1.0f;
    for (int i = 0; i < n; ++i)
    {
        const float pk = std::max (std::abs (L[i]), std::abs (R[i]));
        peakWin[w] = pk;
        float wmax = 0.0f;
        for (float v : peakWin) wmax = std::max (wmax, v);
        const float target = wmax > threshold ? threshold / wmax : 1.0f;
        gain += (target < gain ? att : rel) * (target - gain);
        const float dl = bufL[w], dr = bufR[w];
        bufL[w] = L[i]; bufR[w] = R[i];
        w = (w + 1) % kLook;
        L[i] = std::clamp (dl * gain, -1.0f, 1.0f);
        R[i] = std::clamp (dr * gain, -1.0f, 1.0f);
        minGain = std::min (minGain, gain);
    }
    grDb = gainToDb (minGain);
}
// ===================================================================================================
// Damper / sympathetic resonance
// ===================================================================================================
void DamperResonance::prepare (float rate)
{
    sr = rate;
    const int maxDelay = (int) std::ceil (sr / 27.5f) + 8;
    int size = 1;
    while (size < maxDelay) size <<= 1;
    mask = size - 1;
    lines.assign ((size_t) size * kStrings, 0.0f);
    damp = 1.0f - std::exp (-kTwoPi * 6000.0f / sr);        // loop loss: upper partials die faster
    const float lpDelay = (1.0f - damp) / damp;              // one-pole phase delay at low frequencies
    for (int k = 0; k < kStrings; ++k)
    {
        auto& s = str[k];
        const float f = 440.0f * std::exp2 ((float) (kLowKey + k - 69) / 12.0f);
        const float d = std::max (2.0f, sr / f - lpDelay);
        s.base = k * size;
        s.delayI = (int) d;
        s.frac = d - (float) s.delayI;
        const float t = (float) k / (float) (kStrings - 1);
        const float t60Free = 6.0f * std::pow (0.9f / 6.0f, t); // bass strings ring for seconds, the top octave briefly
        s.lgFree = -3.0f * 2.302585f / (f * t60Free);
        s.lgDamp = -3.0f * 2.302585f / (f * 0.09f);
        s.g = std::exp (s.lgDamp);
        const float ang = (0.18f + 0.64f * t) * kPi * 0.5f;
        s.gl = std::cos (ang); s.gr = std::sin (ang);
    }
    inLp.setHz (5000.0f, sr);
    hpA = std::exp (-kTwoPi * 45.0f / sr);
    reset();
}

void DamperResonance::reset()
{
    std::fill (lines.begin(), lines.end(), 0.0f);
    for (auto& s : str) s.lp = 0.0f;
    inLp.reset();
    hpX = hpY = 0.0f;
    w = 0; quietBlocks = 0;
    idle = true;
}

void DamperResonance::process (const float* in, float* outL, float* outR, int n, float pedal, const bool* keyHeld, float level)
{
    if (lines.empty() || n <= 0) return;
    float inPeak = 0.0f;
    for (int i = 0; i < n; ++i) inPeak = std::max (inPeak, std::abs (in[i]));
    if (idle && inPeak < 1.0e-7f) return;
    idle = false;

    // excitation: the part signal, band-limited (the soundboard couples little sub-bass and air)
    float ex[64];
    n = std::min (n, 64);
    for (int i = 0; i < n; ++i)
    {
        hpY = hpA * (hpY + in[i] - hpX); hpX = in[i];
        ex[i] = inLp.process (hpY) * 5.0e-4f;
    }

    // half pedalling: the dampers lift between about CC64 40 and 90
    const float ped = clamp01 ((pedal - 0.3f) / 0.4f);
    float outPeak = 0.0f;
    for (int k = 0; k < kStrings; ++k)
    {
        auto& s = str[k];
        const float free = std::max (ped, keyHeld[kLowKey + k] ? 1.0f : 0.0f);
        s.g = std::exp (s.lgDamp + (s.lgFree - s.lgDamp) * free);
        float* buf = lines.data() + s.base;
        float lp = s.lp;
        const float g = s.g, fr = s.frac, gl = s.gl * level, gr = s.gr * level;
        int wi = w;
        for (int i = 0; i < n; ++i)
        {
            const int r0 = (wi - s.delayI) & mask;
            const float a = buf[r0], b = buf[(r0 - 1) & mask];
            const float d = a + fr * (b - a);
            lp += damp * (d - lp);
            buf[wi] = ex[i] + g * lp;
            outL[i] += d * gl; outR[i] += d * gr;
            outPeak = std::max (outPeak, std::abs (d));
            wi = (wi + 1) & mask;
        }
        s.lp = lp;
    }
    w = (w + n) & mask;

    if (inPeak < 1.0e-7f && outPeak < 1.0e-6f) { if (++quietBlocks > 64) reset(); }
    else quietBlocks = 0;
}

} // namespace sc
