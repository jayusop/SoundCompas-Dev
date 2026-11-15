// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "Voice.h"

namespace sc
{
namespace
{
inline float tcToSec (float tc) { return tc <= -32000.0f ? 0.0f : std::exp2 (tc / 1200.0f); }
inline float absCentsToHz (float c) { return 8.176f * std::exp2 (c / 1200.0f); }

inline float curve (int type, float x)
{
    x = dsp::clamp01 (x);
    switch (type)
    {
        case 1: // concave
            return x >= 0.9999f ? 1.0f : dsp::clamp01 (-(20.0f / 96.0f) * std::log10 ((1.0f - x) * (1.0f - x)));
        case 2: // convex
            return x <= 0.0001f ? 0.0f : dsp::clamp01 (1.0f + (20.0f / 96.0f) * std::log10 (x * x));
        case 3: return x >= 0.5f ? 1.0f : 0.0f; // switch
        default: return x;
    }
}

inline bool isStaticSource (uint16_t src)
{
    if (src & 0x80) return false;          // MIDI CC
    const int idx = src & 0x7F;
    return idx == 0 || idx == 2 || idx == 3; // none / velocity / key
}

template <typename T> inline float rd (const T* d, int64_t i);
template <> inline float rd<int16_t> (const int16_t* d, int64_t i) { return (float) d[i] * (1.0f / 32768.0f); }
template <> inline float rd<float> (const float* d, int64_t i) { return d[i]; }
} // namespace

float Voice::srcValue (uint16_t src) const
{
    const int idx = src & 0x7F;
    const bool cc = (src & 0x80) != 0;
    const bool negative = (src & 0x100) != 0;
    const bool bipolar = (src & 0x200) != 0;
    const int type = (src >> 10) & 0x3F;

    float x = 0.0f;
    if (cc)
        x = part ? (float) part->cc[idx] / 127.0f : 0.0f;
    else
    {
        switch (idx)
        {
            case 0: return 1.0f; // "no controller"
            case 2: x = (float) vel / 127.0f; break;
            case 3: x = (float) key / 127.0f; break;
            case 10: x = part ? (float) part->polyPressure[key & 127] / 127.0f : 0.0f; break;
            case 13: x = part ? (float) part->chanPressure / 127.0f : 0.0f; break;
            case 14: x = part ? ((float) part->pitchBend + 8192.0f) / 16383.0f : 0.5f; break;
            case 16: x = part ? (part->ctrl[CS_BEND].pitchSemis + (float) part->bendRangeCents / 100.0f) / 127.0f : 0.0f; break;
            default: return 0.0f;
        }
    }
    if (negative) x = 1.0f - x;
    if (bipolar)
    {
        const float s = 2.0f * x - 1.0f;
        return s < 0.0f ? -curve (type, -s) : curve (type, s);
    }
    return curve (type, x);
}

float Voice::modValue (const Modulator& m) const
{
    float v = (float) m.amount * srcValue (m.src) * srcValue (m.amtSrc);
    if (m.trans == 2) v = std::abs (v);
    return v;
}

void Voice::start (const NoteStart& ns)
{
    const auto& r = *ns.region;
    const auto& s = *r.sample;
    const int* g = r.gen;

    part = ns.part;
    partIndex = ns.part ? ns.part->index : -1;
    noteKey = ns.noteKey;
    key = g[G_Keynum] >= 0 ? std::clamp (g[G_Keynum], 0, 127) : ns.key;
    vel = g[G_Velocity] >= 0 ? std::clamp (g[G_Velocity], 1, 127) : ns.vel;
    age = ns.age;
    drum = ns.drum;
    ignoreNoteOff = ns.ignoreNoteOff;
    exclusive = g[G_ExclusiveClass];
    held = true; sustained = false; sostenutoHeld = false;
    outRate = ns.outRate;

    d16 = ns.bank->data16();
    d24 = ns.bank->data24();
    const int64_t maxI = (int64_t) ns.bank->numSampleFrames() - SoundBank::kGuard;
    start0 = std::clamp<int64_t> ((int64_t) s.start + g[G_StartAddrsOffset] + 32768LL * g[G_StartAddrsCoarseOffset], 0, maxI - 1);
    end0 = std::clamp<int64_t> ((int64_t) s.end + g[G_EndAddrsOffset] + 32768LL * g[G_EndAddrsCoarseOffset], start0 + 1, maxI);
    loopStart = std::clamp<int64_t> ((int64_t) s.loopStart + g[G_StartloopAddrsOffset] + 32768LL * g[G_StartloopAddrsCoarseOffset], start0, end0);
    loopEnd = std::clamp<int64_t> ((int64_t) s.loopEnd + g[G_EndloopAddrsOffset] + 32768LL * g[G_EndloopAddrsCoarseOffset], loopStart, end0);
    loopMode = g[G_SampleModes] & 3;
    if (loopMode == 2) loopMode = 0;
    if (loopEnd - loopStart < 2) loopMode = 0;
    loopActive = loopMode != 0;
    looped = false;
    pos = (double) start0;
    rateRatio = (double) s.rate / (double) outRate;

    // ---- modulators: static ones (velocity / key) are folded in now, real-time ones each block ----
    float staticAdd[kNumGens] {};
    numRtMods = 0;
    for (int i = 0; i < r.numMods; ++i)
    {
        const auto& m = r.mods[i];
        if (isStaticSource (m.src) && isStaticSource (m.amtSrc)) staticAdd[m.dest] += modValue (m);
        else rtMods[numRtMods++] = m;
    }
    std::fill (std::begin (rtAdd), std::end (rtAdd), 0.0f);

    auto gv = [&] (int gen) { return (float) g[gen] + staticAdd[gen]; };

    const float rootKey = (float) (g[G_OverridingRootKey] >= 0 ? g[G_OverridingRootKey] : s.root);
    baseCents = gv (G_ScaleTuning) * ((float) key - rootKey) + gv (G_CoarseTune) * 100.0f + gv (G_FineTune) + (float) s.correction
              + ns.humanCents;
    fcBaseCents = gv (G_InitialFilterFc);
    qBaseCb = gv (G_InitialFilterQ);
    // EMU-style 0.4 dB scaling of the attenuation generator (what the bank authors hear on EMU / RSE / FluidSynth);
    // modulator attenuation (velocity) is in true centibels.
    attenBaseCb = 0.4f * (float) g[G_InitialAttenuation] + staticAdd[G_InitialAttenuation] - ns.humanDb * 10.0f;
    panBase = gv (G_Pan);
    revGen = gv (G_ReverbEffectsSend);
    choGen = gv (G_ChorusEffectsSend);
    modEnvToPitch = gv (G_ModEnvToPitch);
    modEnvToFc = gv (G_ModEnvToFilterFc);

    // GS vibrato edits (NRPN / CC76-78) scale the bank's vibrato LFO
    const Part& p = *part;
    const bool vibSet = (r.setMask >> G_FreqVibLFO) & 1u;
    vibFreq = vibSet ? absCentsToHz (gv (G_FreqVibLFO)) : 5.6f; // unset in the bank: a Sound Canvas-like rate
    vibFreq *= std::exp2 (((float) p.vibRate() - 64.0f) / 32.0f);
    vibDelay = tcToSec (gv (G_DelayVibLFO)) * std::exp2 (((float) p.vibDelay() - 64.0f) / 21.0f);
    vibToPitch = gv (G_VibLfoToPitch);
    modFreq = absCentsToHz (gv (G_FreqModLFO));
    modDelay = tcToSec (gv (G_DelayModLFO));
    modToPitch = gv (G_ModLfoToPitch);
    modToFc = gv (G_ModLfoToFilterFc);
    modToVolCb = gv (G_ModLfoToVolume);

    // ---- envelopes (GS attack / decay offsets: 56 timecents per step = x/÷8 at the extremes) ----
    const float keyFactor = (float) (60 - key);
    const float atkOff = ((float) p.envAttack() - 64.0f) * 56.0f;
    const float decOff = ((float) p.envDecay() - 64.0f) * 56.0f;
    vDelay = tcToSec (gv (G_DelayVolEnv));
    vAttack = tcToSec (gv (G_AttackVolEnv) + atkOff);
    vHold = tcToSec (gv (G_HoldVolEnv) + gv (G_KeynumToVolEnvHold) * keyFactor);
    vDecay = tcToSec (gv (G_DecayVolEnv) + gv (G_KeynumToVolEnvDecay) * keyFactor + decOff);
    vSusDb = -std::clamp (gv (G_SustainVolEnv), 0.0f, 1440.0f) / 10.0f;
    vRelease = tcToSec (gv (G_ReleaseVolEnv));
    mDelay = tcToSec (gv (G_DelayModEnv));
    mAttack = tcToSec (gv (G_AttackModEnv) + atkOff);
    mHold = tcToSec (gv (G_HoldModEnv) + gv (G_KeynumToModEnvHold) * keyFactor);
    mDecay = tcToSec (gv (G_DecayModEnv) + gv (G_KeynumToModEnvDecay) * keyFactor + decOff);
    mSus = 1.0f - std::clamp (gv (G_SustainModEnv), 0.0f, 1000.0f) / 1000.0f;
    mRelease = tcToSec (gv (G_ReleaseModEnv));

    volStage = modStage = 0;
    volT = modT = 0.0f;
    envAmp = 0.0f; envDb = 0.0f; modEnv = 0.0f;
    time = 0.0f;
    vibPhase = modPhase = 0.0f;
    fade = 1.0f; fadeStep = 0.0f;

    drumPitchCents = ns.drumPitchSemis * 100.0f;
    drumLevel = ns.drumLevel;
    drumPan = ns.drumPan;
    drumRev = ns.drumRev; drumCho = ns.drumCho; drumDly = ns.drumDly;
    portaSemis = ns.portaFromSemis;
    portaRate = ns.portaTimeSec > 0.0f ? std::abs (ns.portaFromSemis) / ns.portaTimeSec : 1.0e9f;

    filterOn = (((r.setMask >> G_InitialFilterFc) & 1u) && fcBaseCents < 13490.0f) || qBaseCb > 0.0f || modEnvToFc != 0.0f
               || modToFc != 0.0f || p.tvfCutoff() != 64 || p.tvfReso() != 64;
    for (int i = 0; i < numRtMods; ++i) if (rtMods[i].dest == G_InitialFilterFc || rtMods[i].dest == G_InitialFilterQ) filterOn = true;
    svf.reset();
    filterComp = 1.0f;

    // ---- realism: slow intonation drift, velocity -> brightness ----
    rng.s = ns.seed | 1u;
    driftDepth = (loopMode != 0 && ! drum) ? ns.driftCents : 0.0f;
    drift = driftTarget = driftDepth * rng.bipolar();
    driftTimer = 0.0f;
    toneOn = false; toneA = 1.0f; toneZ = 0.0f;
    if (ns.velTimbre > 0.0f)
    {
        // Acoustic instruments get darker when played softly. Banks that voice this themselves (their own
        // filter or a velocity -> cutoff modulator) are left alone.
        bool bankHandles = r.velLayered || (((r.setMask >> G_InitialFilterFc) & 1u) && fcBaseCents < 13490.0f);
        for (int i = 0; i < r.numMods; ++i)
            if (r.mods[i].dest == G_InitialFilterFc && ((r.mods[i].src & 0xFF) == 2 || (r.mods[i].amtSrc & 0xFF) == 2)
                && ! (r.mods[i].src == 0x0102 && r.mods[i].amount == -2400))
                bankHandles = true;
        if (! bankHandles)
        {
            const float f0 = ns.timbreRefHz > 0.0f ? ns.timbreRefHz : 8.176f * std::exp2 ((float) key / 12.0f);
            const float vn = std::pow ((float) vel / 127.0f, 0.8f);
            const float oct = 9.5f - 8.0f * (1.0f - vn) * ns.velTimbre;
            const float fc = f0 * std::exp2 (oct);
            if (fc < 0.4f * outRate)
            {
                toneA = 1.0f - std::exp (-dsp::kTwoPi * std::max (fc, 120.0f) / outRate);
                toneOn = true;
            }
        }
    }
    firstBlock = true;
    baseGain = dsp::dbToGain (-attenBaseCb / 10.0f);
    state = State::On;
}

void Voice::release()
{
    if (state != State::On) return;
    state = State::Released;
    if (loopMode == 3) loopActive = false;
    // GS release offset (CC72 / NRPN) is sampled at note-off
    const float relOff = part ? ((float) part->envRelease() - 64.0f) * 56.0f : 0.0f;
    if (relOff != 0.0f) { vRelease *= std::exp2 (relOff / 1200.0f); mRelease *= std::exp2 (relOff / 1200.0f); }
    if (volStage < 5)
    {
        if (volStage <= 2) envDb = dsp::gainToDb (std::max (envAmp, 1.0e-6f));
        volStage = 5; volT = 0.0f;
    }
    if (modStage < 5) { modStage = 5; modT = 0.0f; modRelStart = modEnv; }
}

void Voice::kill (float rate)
{
    if (state == State::Off) return;
    state = State::Dying;
    const float len = std::max (16.0f, rate * 0.0025f);
    fadeStep = fade / len;
}

void Voice::advanceEnvelopes (float dt)
{
    // ---- volume envelope: linear-amplitude attack, dB-linear decay / release (100 dB full scale) ----
    float t = dt;
    while (t > 0.0f && volStage < 6)
    {
        switch (volStage)
        {
            case 0:
            {
                const float rem = vDelay - volT;
                if (t < rem) { volT += t; t = 0.0f; } else { t -= std::max (rem, 0.0f); volStage = 1; volT = 0.0f; }
                envAmp = 0.0f;
                break;
            }
            case 1:
            {
                if (vAttack <= 0.0f) { envAmp = 1.0f; volStage = 2; volT = 0.0f; break; }
                const float rem = vAttack - volT;
                if (t < rem) { volT += t; t = 0.0f; envAmp = volT / vAttack; }
                else { t -= rem; envAmp = 1.0f; volStage = 2; volT = 0.0f; }
                break;
            }
            case 2:
            {
                envAmp = 1.0f;
                const float rem = vHold - volT;
                if (t < rem) { volT += t; t = 0.0f; } else { t -= std::max (rem, 0.0f); volStage = 3; volT = 0.0f; envDb = 0.0f; }
                break;
            }
            case 3:
            {
                const float rate = 100.0f / std::max (vDecay, 0.001f);
                const float need = (envDb - vSusDb) / rate;
                if (t < need) { envDb -= rate * t; t = 0.0f; }
                else { t -= std::max (need, 0.0f); envDb = vSusDb; volStage = vSusDb <= -100.0f ? 6 : 4; }
                envAmp = dsp::dbToGain (envDb);
                break;
            }
            case 4: t = 0.0f; envAmp = dsp::dbToGain (envDb); break;
            case 5:
            {
                const float rate = 100.0f / std::max (vRelease, 0.004f);
                envDb -= rate * t; t = 0.0f;
                if (envDb <= -100.0f) { envDb = -100.0f; volStage = 6; }
                envAmp = dsp::dbToGain (envDb);
                break;
            }
            default: t = 0.0f; break;
        }
    }
    if (volStage >= 6) envAmp = 0.0f;

    // ---- modulation envelope: linear segments ----
    t = dt;
    while (t > 0.0f && modStage < 6)
    {
        switch (modStage)
        {
            case 0:
            {
                const float rem = mDelay - modT;
                if (t < rem) { modT += t; t = 0.0f; } else { t -= std::max (rem, 0.0f); modStage = 1; modT = 0.0f; }
                modEnv = 0.0f;
                break;
            }
            case 1:
            {
                if (mAttack <= 0.0f) { modEnv = 1.0f; modStage = 2; modT = 0.0f; break; }
                const float rem = mAttack - modT;
                if (t < rem) { modT += t; t = 0.0f; modEnv = modT / mAttack; }
                else { t -= rem; modEnv = 1.0f; modStage = 2; modT = 0.0f; }
                break;
            }
            case 2:
            {
                modEnv = 1.0f;
                const float rem = mHold - modT;
                if (t < rem) { modT += t; t = 0.0f; } else { t -= std::max (rem, 0.0f); modStage = 3; modT = 0.0f; }
                break;
            }
            case 3:
            {
                const float rate = 1.0f / std::max (mDecay, 0.001f);
                const float need = (modEnv - mSus) / rate;
                if (t < need) { modEnv -= rate * t; t = 0.0f; } else { t -= std::max (need, 0.0f); modEnv = mSus; modStage = 4; }
                break;
            }
            case 4: t = 0.0f; break;
            case 5:
            {
                const float rate = 1.0f / std::max (mRelease, 0.004f);
                modEnv -= rate * t; t = 0.0f;
                if (modEnv <= 0.0f) { modEnv = 0.0f; modStage = 6; }
                break;
            }
            default: t = 0.0f; break;
        }
    }
}

template <typename T>
void Voice::renderSamples (const T* data, float* out, int n, double incA, double incB)
{
    const SincTable& tbl = SincTable::get();
    constexpr int H = SincTable::kHalf, N = SincTable::kTaps;
    const double dInc = (incB - incA) / (double) n;
    double curInc = incA;

    for (int i = 0; i < n; ++i)
    {
        curInc += dInc;
        const int64_t ip = (int64_t) pos;
        const float frac = (float) (pos - (double) ip);
        const float ph = frac * (float) SincTable::kPhases;
        const int pi = std::min ((int) ph, SincTable::kPhases - 1);
        const float pf = ph - (float) pi;
        const float* c = tbl.coef[band][pi];
        const float* dl = tbl.delta[band][pi];

        const int64_t lo = ip - H, hi = ip - H + N; // [lo, hi)
        const int64_t lowLimit = looped ? loopStart : start0;
        const int64_t highLimit = loopActive ? loopEnd : end0;
        float acc = 0.0f;
        if (lo >= lowLimit && hi <= highLimit)
        {
            const T* x = data + lo;
            for (int j = 0; j < N; ++j) acc += rd (x, j) * (c[j] + pf * dl[j]);
        }
        else
        {
            const int64_t len = loopEnd - loopStart;
            for (int j = 0; j < N; ++j)
            {
                int64_t idx = lo + j;
                if (loopActive && len > 0)
                {
                    while (idx >= loopEnd) idx -= len;
                    if (looped) while (idx < loopStart) idx += len;
                }
                const float v = (idx < start0 || idx >= end0) ? 0.0f : rd (data, idx);
                acc += v * (c[j] + pf * dl[j]);
            }
        }
        out[i] = acc;

        pos += curInc;
        if (loopActive)
        {
            if (pos >= (double) loopEnd)
            {
                const double len = (double) (loopEnd - loopStart);
                do pos -= len; while (pos >= (double) loopEnd);
                looped = true;
            }
        }
        else if (pos >= (double) end0)
        {
            for (int k = i + 1; k < n; ++k) out[k] = 0.0f;
            volStage = 6;
            break;
        }
    }
}

void Voice::render (int n, const Buses& b, const PartRT& rt)
{
    if (state == State::Off || n <= 0) return;
    const float dt = (float) n / outRate;

    // ---- real-time modulators ----
    for (int i = 0; i < numRtMods; ++i) rtAdd[rtMods[i].dest] = 0.0f;
    for (int i = 0; i < numRtMods; ++i) rtAdd[rtMods[i].dest] += modValue (rtMods[i]);

    advanceEnvelopes (firstBlock ? 0.0f : dt);
    if (! firstBlock) time += dt;

    // ---- LFOs (SF2 triangle) ----
    auto tri = [] (float ph) { return ph < 0.25f ? 4.0f * ph : (ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f); };
    float vib = 0.0f, mod = 0.0f;
    if (time >= vibDelay)
    {
        const float f = std::max (0.01f, vibFreq * rt.lfoRateMul + rt.lfoRateAdd);
        vibPhase += f * dt; vibPhase -= std::floor (vibPhase);
        vib = tri (vibPhase);
    }
    if (time >= modDelay)
    {
        modPhase += modFreq * dt; modPhase -= std::floor (modPhase);
        mod = tri (modPhase);
    }

    // ---- portamento ----
    if (portaSemis != 0.0f)
    {
        const float step = portaRate * dt;
        portaSemis = std::abs (portaSemis) <= step ? 0.0f : portaSemis - (portaSemis > 0 ? step : -step);
    }

    // ---- realism: intonation drift (smoothed random walk, a new target every 0.2 .. 0.6 s) ----
    if (driftDepth > 0.0f)
    {
        driftTimer -= dt;
        if (driftTimer <= 0.0f) { driftTarget = driftDepth * rng.bipolar(); driftTimer = 0.2f + 0.4f * rng.unipolar(); }
        drift += (driftTarget - drift) * std::min (1.0f, dt * 3.0f);
    }

    // ---- pitch ----
    float pafPitch = 0.0f, pafTvf = 0.0f, pafAmp = 0.0f;
    if (part && part->polyPressure[key & 127] != 0)
    {
        const float v = (float) part->polyPressure[key & 127] / 127.0f;
        const auto& c = part->ctrl[CS_PAF];
        pafPitch = v * c.pitchSemis * 100.0f; pafTvf = v * c.tvfCents; pafAmp = v * c.ampFrac;
    }
    const float vibDepth = std::max (0.0f, vibToPitch + rtAdd[G_VibLfoToPitch] + rt.lfoPitchCents + rt.vibDepthCents);
    float cents = baseCents + rtAdd[G_CoarseTune] * 100.0f + rtAdd[G_FineTune] + rt.pitchCents + drumPitchCents
                + pafPitch + portaSemis * 100.0f + modEnv * (modEnvToPitch + rtAdd[G_ModEnvToPitch])
                + vib * vibDepth + mod * (modToPitch + rtAdd[G_ModLfoToPitch]) + drift;
    const double incTarget = std::exp2 ((double) cents / 1200.0) * rateRatio;
    const double incStart = firstBlock ? incTarget : inc;
    inc = incTarget;
    band = SincTable::get().bandFor (std::max (incStart, incTarget));

    // ---- filter ----
    if (! filterOn && (rt.tvfCents != 0.0f || rt.qCb != 0.0f || rt.lfoTvfCents != 0.0f || pafTvf != 0.0f)) filterOn = true;
    if (filterOn)
    {
        float fcC = fcBaseCents + rtAdd[G_InitialFilterFc] + modEnv * (modEnvToFc + rtAdd[G_ModEnvToFilterFc])
                  + mod * (modToFc + rtAdd[G_ModLfoToFilterFc]) + vib * rt.lfoTvfCents + rt.tvfCents + pafTvf;
        if (rt.soft) fcC -= 600.0f;
        const float fc = std::clamp (absCentsToHz (fcC), 20.0f, std::min (20000.0f, outRate * 0.45f));
        const float qCb = std::clamp (qBaseCb + rtAdd[G_InitialFilterQ] + rt.qCb, 0.0f, 960.0f);
        const float q = std::pow (10.0f, (qCb / 10.0f - 3.01f) / 20.0f);
        svf.set (fc, q, outRate);
        filterComp = q > 1.0f ? 1.0f / std::sqrt (q) : 1.0f;
        fc0 = fc;
    }

    // ---- amplitude ----
    const float attenCb = std::max (0.0f, attenBaseCb + rtAdd[G_InitialAttenuation] + mod * (modToVolCb + rtAdd[G_ModLfoToVolume]));
    float ampMul = rt.ampMul * (1.0f + pafAmp) * (1.0f - 0.5f * rt.lfoAmpFrac * (1.0f + vib));
    ampMul = std::max (0.0f, ampMul);
    baseGain = dsp::dbToGain (-attenCb / 10.0f);
    const float gainTarget = envAmp * baseGain * rt.gain * ampMul * drumLevel * filterComp * (rt.soft ? 0.8f : 1.0f);

    // ---- pan & sends ----
    float pan = panBase + rtAdd[G_Pan];
    if (drumPan > -999.0f) pan = (std::abs (panBase) >= 450.0f ? panBase * 0.5f : 0.0f) + drumPan;
    pan = std::clamp (pan + rt.pan, -500.0f, 500.0f);
    const float ang = (pan + 500.0f) * (dsp::kPi * 0.5f / 1000.0f);
    const float panL = std::cos (ang), panR = std::sin (ang);
    const float revT = dsp::clamp01 (rt.rev * (1.0f + (revGen + rtAdd[G_ReverbEffectsSend]) / 1000.0f) * drumRev);
    const float choT = dsp::clamp01 (rt.cho * (1.0f + (choGen + rtAdd[G_ChorusEffectsSend]) / 1000.0f) * drumCho);
    const float dlyT = dsp::clamp01 (rt.dly * drumDly);

    if (firstBlock)
    {
        gain0 = gainTarget; panL0 = panL; panR0 = panR; rev0 = revT; cho0 = choT; dly0 = dlyT;
        firstBlock = false;
        // a zero-attack note starts at full level: ramp in over the first block to avoid a click
        if (vAttack <= 0.0005f && vDelay <= 0.0f) gain0 = 0.0f;
    }

    // ---- oscillator ----
    float buf[kBlock];
    if (d24) renderSamples (d24, buf, n, incStart, incTarget);
    else renderSamples (d16, buf, n, incStart, incTarget);

    if (toneOn)
        for (int i = 0; i < n; ++i) { toneZ += toneA * (buf[i] - toneZ); buf[i] = toneZ; }

    // ---- filter, gain ramp, fade ----
    const float inv = 1.0f / (float) n;
    const float dg = (gainTarget - gain0) * inv;
    float g = gain0;
    if (filterOn)
        for (int i = 0; i < n; ++i) { g += dg; buf[i] = svf.lp (buf[i]) * g; }
    else
        for (int i = 0; i < n; ++i) { g += dg; buf[i] *= g; }

    if (state == State::Dying)
    {
        for (int i = 0; i < n; ++i) { fade = std::max (0.0f, fade - fadeStep); buf[i] *= fade; }
        if (fade <= 0.0f) volStage = 6;
    }

    // ---- mix into the buses (per-sample ramps for pan / sends) ----
    const float dL = (panL - panL0) * inv, dR = (panR - panR0) * inv;
    const bool toEfx = part && part->efx && b.efxL;
    float* oL = toEfx ? b.efxL : b.dryL;
    float* oR = toEfx ? b.efxR : b.dryR;
    {
        float l = panL0, r = panR0;
        for (int i = 0; i < n; ++i) { l += dL; r += dR; oL[i] += buf[i] * l; oR[i] += buf[i] * r; }
    }
    auto send = [&] (float* L, float* R, float s0, float s1)
    {
        if (s0 <= 0.0f && s1 <= 0.0f) return;
        const float ds = (s1 - s0) * inv;
        float s = s0, l = panL0, r = panR0;
        for (int i = 0; i < n; ++i) { s += ds; l += dL; r += dR; L[i] += buf[i] * l * s; R[i] += buf[i] * r * s; }
    };
    if (b.resIn && rt.resSend > 0.0f)
    {
        float l = panL0 + panR0;
        const float dl = (dL + dR);
        for (int i = 0; i < n; ++i) { l += dl; b.resIn[i] += buf[i] * l * (0.7071f * rt.resSend); }
    }
    if (! toEfx)
    {
        send (b.revL, b.revR, rev0, revT);
        send (b.choL, b.choR, cho0, choT);
        send (b.dlyL, b.dlyR, dly0, dlyT);
    }

    gain0 = gainTarget; panL0 = panL; panR0 = panR; rev0 = revT; cho0 = choT; dly0 = dlyT;
    if (volStage >= 6) state = State::Off;
}
} // namespace sc
