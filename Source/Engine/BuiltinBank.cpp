// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "BuiltinBank.h"
#include "GMNames.h"

#include <cmath>

namespace sc
{
namespace
{
constexpr int kCycle = 512;
constexpr double kRate = 44100.0;
constexpr double kPi2 = 6.283185307179586;

int tc (double sec) { return sec <= 0.0005 ? -12000 : (int) std::lround (1200.0 * std::log2 (sec)); }
int hzToCents (double hz) { return (int) std::lround (1200.0 * std::log2 (hz / 8.176)); }

struct Builder
{
    std::shared_ptr<SoundBank> bank = std::make_shared<SoundBank>();
    std::vector<float> pool;

    int addSample (const std::vector<float>& data, int64_t loopS, int64_t loopE, double rate, int root, int corr, const char* name)
    {
        SoundBank::Sample s;
        s.start = (uint32_t) pool.size();
        pool.insert (pool.end(), data.begin(), data.end());
        s.end = (uint32_t) pool.size();
        s.loopStart = (uint32_t) (s.start + loopS);
        s.loopEnd = (uint32_t) (s.start + loopE);
        s.rate = (uint32_t) rate;
        s.root = root;
        s.correction = corr;
        s.name = name;
        pool.insert (pool.end(), 46, 0.0f);
        bank->samples.push_back (s);
        return (int) bank->samples.size() - 1;
    }

    void finish()
    {
        bank->samples16.resize (pool.size() + SoundBank::kGuard, 0);
        for (size_t i = 0; i < pool.size(); ++i)
            bank->samples16[i] = (int16_t) std::lround (std::clamp (pool[i], -1.0f, 1.0f) * 32767.0f);
        bank->buildIndex();
    }
};

// ---- single-cycle harmonic spectra ----
float harmonicAmp (int wave, int h, double& phase, uint32_t& seed)
{
    auto rnd = [&seed]() { seed = seed * 1664525u + 1013904223u; return (double) (seed >> 8) / 16777216.0; };
    phase = 0.0;
    const double hd = h;
    switch (wave)
    {
        case 0: return h == 1 ? 1.0f : 0.0f;                                         // sine
        case 1: return (float) (1.0 / hd);                                           // saw
        case 2: return (h & 1) ? (float) (1.0 / hd) : 0.0f;                         // square
        case 3: return (h & 1) ? (float) (((h / 2) & 1 ? -1.0 : 1.0) / (hd * hd)) : 0.0f; // triangle
        case 4: { static const float d[9] = { 0, 1.0f, 0.75f, 0.55f, 0.45f, 0.0f, 0.28f, 0.0f, 0.3f }; return h <= 8 ? d[h] : (h == 10 ? 0.12f : (h == 12 ? 0.1f : 0.0f)); } // organ
        case 5: phase = rnd() * 0.3; return (float) (std::pow (hd, -1.15) * (1.0 + 0.35 * std::sin (hd * 0.9)));   // piano-like
        case 6: phase = rnd() * kPi2; return (float) (1.0 / hd * (1.0 + 0.6 * std::exp (-std::pow ((hd - 6.0) / 4.0, 2.0)))); // strings
        case 7: return (float) (std::pow (hd, -0.85) * (1.0 + 0.9 * std::exp (-std::pow ((hd - 4.0) / 2.5, 2.0))));   // brass
        case 8: return (h & 1) ? (float) (1.0 / hd) : (float) (0.12 / hd);           // reed
        case 9: { static const float d[6] = { 0, 1.0f, 0.22f, 0.08f, 0.035f, 0.02f }; return h <= 5 ? d[h] : 0.0f; } // flute
        case 10: { static const float d[9] = { 0, 1.0f, 0.05f, 0.42f, 0.25f, 0.0f, 0.2f, 0.0f, 0.12f }; return h <= 8 ? d[h] : 0.0f; } // mallet
        case 11: { static const float d[6] = { 0, 1.0f, 0.38f, 0.1f, 0.03f, 0.05f }; return h <= 5 ? d[h] : 0.0f; } // e-piano
        case 12: phase = rnd() * kPi2; return (float) (1.0 / hd * (0.4 + std::exp (-std::pow ((hd - 3.0) / 1.5, 2.0)) + 0.6 * std::exp (-std::pow ((hd - 8.0) / 2.5, 2.0)))); // vocal
        default: return 0.0f;
    }
}

std::vector<float> makeCycle (int wave, int maxHarm)
{
    std::vector<double> c (kCycle, 0.0);
    uint32_t seed = 12345u + (uint32_t) wave * 977u;
    for (int h = 1; h <= maxHarm; ++h)
    {
        double ph = 0.0;
        const float a = harmonicAmp (wave, h, ph, seed);
        if (a == 0.0f) continue;
        for (int i = 0; i < kCycle; ++i) c[(size_t) i] += a * std::sin (kPi2 * h * i / kCycle + ph);
    }
    double rms = 0.0, pk = 0.0;
    for (double v : c) { rms += v * v; pk = std::max (pk, std::abs (v)); }
    rms = std::sqrt (rms / kCycle);
    double g = rms > 0 ? 0.25 / rms : 0.0;
    if (pk * g > 0.95) g = 0.95 / pk;
    std::vector<float> out ((size_t) kCycle * 3);
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < kCycle; ++i) out[(size_t) (k * kCycle + i)] = (float) (c[(size_t) i] * g);
    return out;
}

// ---- synthesised drum one-shots ----
struct Noise { uint32_t s = 0x1234567u; float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (int32_t) s / 2147483648.0f; } };

std::vector<float> drum (int type)
{
    const double lens[] = { 0.5, 0.32, 0.3, 0.1, 0.7, 0.14, 0.55, 1.9, 1.6, 0.06, 0.35, 0.28, 0.1, 0.08, 1.3 };
    const int n = (int) (lens[type] * kRate);
    std::vector<float> o ((size_t) n, 0.0f);
    Noise nz;
    double ph = 0.0, ph2 = 0.0, lp = 0.0, hpz = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / kRate;
        double v = 0.0;
        const double w = nz.next();
        switch (type)
        {
            case 0: { const double f = 46.0 + 120.0 * std::exp (-t * 32.0); ph += kPi2 * f / kRate; v = std::sin (ph) * std::exp (-t * 6.5) + (t < 0.004 ? w * 0.4 * (1.0 - t / 0.004) : 0.0); break; } // kick
            case 1: { ph += kPi2 * (185.0 + 40.0 * std::exp (-t * 40)) / kRate; lp += 0.55 * (w - lp); v = std::sin (ph) * 0.55 * std::exp (-t * 22.0) + (w - lp * 0.7) * 0.75 * std::exp (-t * 13.0); break; } // snare
            case 2: { const double burst = std::fmod (t, 0.011) < 0.004 && t < 0.035 ? 1.0 : 0.0; lp += 0.35 * (w - lp); v = (w - lp) * (burst * 0.8 + std::exp (-std::max (0.0, t - 0.03) * 16.0) * (t > 0.03 ? 0.7 : 0.0)); break; } // clap
            case 3: case 4: case 5:
            {
                const double dec = type == 3 ? 48.0 : (type == 4 ? 4.2 : 30.0);
                const double metal = std::sin (kPi2 * 3140.0 * t) * std::sin (kPi2 * 4320.0 * t + 1.0) * std::sin (kPi2 * 6150.0 * t);
                const double hp = w - hpz; hpz = w; // first difference: bright noise
                v = (hp * 0.55 + metal * 0.5) * std::exp (-t * dec) * 0.9;
                break;
            }
            case 6: { const double f = 95.0 + 70.0 * std::exp (-t * 18.0); ph += kPi2 * f / kRate; v = std::sin (ph) * std::exp (-t * 6.0) + w * 0.08 * std::exp (-t * 40.0); break; } // tom
            case 7: case 8:
            {
                const double hp = w - hpz; hpz = w;
                double metal = 0.0;
                const double fr[6] = { 1870.0, 2810.0, 3920.0, 4630.0, 5410.0, 7140.0 };
                for (int k = 0; k < 6; ++k) metal += std::sin (kPi2 * fr[k] * t + k) / (1.0 + k * 0.3);
                v = type == 7 ? (hp * 0.6 + metal * 0.12) * std::exp (-t * 1.9) * (1.0 - std::exp (-t * 300.0))
                              : (hp * 0.18 + metal * 0.22) * std::exp (-t * 2.4);
                break;
            }
            case 9: { ph += kPi2 * 1650.0 / kRate; v = (std::sin (ph) * 0.6 + w * 0.5) * std::exp (-t * 90.0); break; } // rim
            case 10: { ph += kPi2 * 545.0 / kRate; ph2 += kPi2 * 815.0 / kRate; v = ((std::sin (ph) > 0 ? 0.5 : -0.5) + (std::sin (ph2) > 0 ? 0.5 : -0.5)) * std::exp (-t * 14.0) * 0.6; break; } // cowbell
            case 11: { const double hp = w - hpz; hpz = w; const double env = std::exp (-t * 12.0) * (0.6 + 0.4 * std::sin (kPi2 * 22.0 * t)); v = hp * env * 0.7; break; } // tambourine
            case 12: { const double hp = w - hpz; hpz = w; v = hp * std::exp (-std::pow ((t - 0.03) / 0.018, 2.0)) * 0.7; break; } // shaker
            case 13: { ph += kPi2 * 1900.0 / kRate; v = std::sin (ph) * std::exp (-t * 70.0) * 0.9; break; } // woodblock / claves
            case 14: { v = (std::sin (kPi2 * 4520.0 * t) * 0.6 + std::sin (kPi2 * 6880.0 * t) * 0.3) * std::exp (-t * 2.8) * 0.6; break; } // triangle
            default: break;
        }
        o[(size_t) i] = (float) v;
    }
    float pk = 0.0f;
    for (float v : o) pk = std::max (pk, std::abs (v));
    if (pk > 0.0f) for (auto& v : o) v *= 0.9f / pk;
    // 2 ms fade-out
    const int fade = std::min (n, (int) (0.002 * kRate));
    for (int i = 0; i < fade; ++i) o[(size_t) (n - 1 - i)] *= (float) i / (float) fade;
    return o;
}

struct Family
{
    int wave; double atk, dec; int susCb; double rel; double fcHz; int q; int modFc; double mAtk, mDec; int mSus; int vib; int atten;
};

Family familyFor (int p)
{
    const int g = p / 8;
    switch (g)
    {
        case 0:
            if (p == 4 || p == 5) return { 11, 0.002, 3.5, 1000, 0.4, 0, 0, 0, 0, 0, 0, 0, 0 };
            if (p >= 6) return { 1, 0.001, 2.0, 1000, 0.15, 2500, 30, 3000, 0.001, 0.4, 600, 0, 30 };
            return { 5, 0.002, 4.5, 1000, 0.35, 2600, 0, 3600, 0.001, 1.8, 400, 0, 0 };
        case 1: return { p == 11 ? 9 : 10, 0.001, p == 14 ? 4.0 : 2.0, 1000, 0.6, 0, 0, 0, 0, 0, 0, 0, 0 };
        case 2: return { p >= 20 ? 8 : 4, 0.008, 1.0, 0, 0.07, p >= 20 ? 4500.0 : 0.0, 0, 0, 0, 0, 0, p >= 21 ? 6 : 0, 30 };
        case 3:
            if (p == 29 || p == 30) return { 2, 0.003, 4.0, 60, 0.2, 2800, 40, 1200, 0.001, 0.3, 500, 6, 40 };
            return { 1, 0.001, 3.0, 1000, 0.25, 1400, 20, 3600, 0.001, 0.6, 300, 0, 20 };
        case 4:
            if (p >= 38) return { 1, 0.002, 2.0, 200, 0.1, 500, 120, 3600, 0.001, 0.35, 250, 0, 20 };
            return { 3, 0.002, 2.8, 600, 0.12, 1200, 10, 1200, 0.001, 0.3, 300, 0, 0 };
        case 5:
            if (p == 45) return { 6, 0.002, 0.45, 1000, 0.15, 3500, 0, 0, 0, 0, 0, 0, 0 };
            if (p == 46) return { 3, 0.001, 2.5, 1000, 0.5, 0, 0, 0, 0, 0, 0, 0, 0 };
            if (p == 47) return { 9, 0.001, 1.6, 1000, 0.4, 0, 0, 0, 0, 0, 0, 0, 0 };
            return { 6, 0.12, 1.0, 0, 0.35, 5500, 0, 0, 0, 0, 0, 10, 20 };
        case 6:
            if (p >= 52 && p <= 54) return { 12, 0.2, 1.0, 0, 0.5, 0, 0, 0, 0, 0, 0, 8, 0 };
            if (p == 55) return { 7, 0.002, 0.45, 1000, 0.2, 0, 0, 0, 0, 0, 0, 0, 0 };
            if (p >= 50) return { 1, 0.15, 1.0, 0, 0.6, 3500, 0, 0, 0, 0, 0, 6, 30 };
            return { 6, 0.15, 1.0, 0, 0.45, 5000, 0, 0, 0, 0, 0, 8, 20 };
        case 7: return { 7, 0.03, 1.0, 0, 0.15, 1600, 0, 3000, 0.04, 0.35, 450, 6, 30 };
        case 8: return { 8, 0.03, 1.0, 0, 0.12, 3200, 0, 1200, 0.02, 0.3, 300, 8, 20 };
        case 9: return { 9, 0.05, 1.0, 0, 0.15, 0, 0, 0, 0, 0, 0, 6, 0 };
        case 10: return { p == 80 ? 2 : (p == 81 ? 1 : (p == 82 ? 9 : 1)), 0.005, 1.0, 0, 0.1, 6000, 30, 0, 0, 0, 0, 0, 40 };
        case 11: return { 6, 0.5, 1.0, 0, 1.2, 2600, 0, 1200, 0.8, 1.5, 300, 4, 20 };
        case 12: return { 12, 0.3, 1.0, 0, 1.5, 4000, 0, 0, 0, 0, 0, 0, 20 };
        case 13:
            if (p >= 109) return { p == 110 ? 6 : 8, 0.05, 1.0, 0, 0.15, 4000, 0, 0, 0, 0, 0, 6, 20 };
            return { 1, 0.001, 1.6, 1000, 0.3, 2200, 20, 3000, 0.001, 0.4, 300, 0, 20 };
        case 14: return { 10, 0.001, 0.7, 1000, 0.3, 0, 0, 0, 0, 0, 0, 0, 0 };
        default: return { 12, 0.01, 1.2, 1000, 0.4, 0, 0, 0, 0, 0, 0, 0, 0 };
    }
}
} // namespace

std::shared_ptr<SoundBank> makeBuiltinBank()
{
    Builder b;
    auto& bank = *b.bank;
    bank.name = "SoundCompas Built-in GM";
    bank.builtIn = true;

    // ---- wavetables: 13 waves x 5 key zones, each band-limited to 18 kHz at the zone's top key ----
    const int zoneHi[5] = { 40, 55, 70, 88, 127 };
    const double f0 = kRate / kCycle;
    const double m = 69.0 + 12.0 * std::log2 (f0 / 440.0);
    const int root = (int) std::lround (m);
    const int corr = (int) std::lround ((root - m) * 100.0);
    int waveSample[13][5];
    for (int w = 0; w < 13; ++w)
        for (int z = 0; z < 5; ++z)
        {
            const double fTop = 440.0 * std::pow (2.0, (zoneHi[z] - 69) / 12.0);
            const int maxH = std::clamp ((int) (18000.0 / fTop), 1, kCycle / 2 - 1);
            const auto cyc = makeCycle (w, maxH);
            waveSample[w][z] = b.addSample (cyc, kCycle, 2 * kCycle, kRate, root, corr, "wave");
        }

    // ---- melodic instruments / presets ----
    for (int p = 0; p < 128; ++p)
    {
        const Family f = familyFor (p);
        SoundBank::Instrument ins;
        ins.name = gmProgramName (p);
        for (int z = 0; z < 5; ++z)
        {
            SoundBank::Zone iz;
            iz.keyLo = z == 0 ? 0 : zoneHi[z - 1] + 1;
            iz.keyHi = zoneHi[z];
            iz.setMask |= (1ull << G_KeyRange);
            iz.set (G_SampleModes, 1);
            iz.set (G_AttackVolEnv, tc (f.atk));
            iz.set (G_DecayVolEnv, tc (f.dec));
            iz.set (G_SustainVolEnv, f.susCb);
            iz.set (G_ReleaseVolEnv, tc (f.rel));
            if (f.susCb >= 1000) iz.set (G_KeynumToVolEnvDecay, 22); // higher notes decay faster
            if (f.fcHz > 0)
            {
                iz.set (G_InitialFilterFc, hzToCents (f.fcHz));
                iz.set (G_InitialFilterQ, f.q);
            }
            if (f.modFc != 0)
            {
                iz.set (G_ModEnvToFilterFc, f.modFc);
                iz.set (G_AttackModEnv, tc (f.mAtk));
                iz.set (G_DecayModEnv, tc (f.mDec));
                iz.set (G_SustainModEnv, f.mSus);
                iz.set (G_ReleaseModEnv, tc (0.3));
            }
            if (f.vib > 0) { iz.set (G_VibLfoToPitch, f.vib); iz.set (G_DelayVibLFO, tc (0.35)); iz.set (G_FreqVibLFO, hzToCents (5.4)); }
            iz.set (G_InitialAttenuation, f.atten);
            iz.set (G_ReverbEffectsSend, 0);
            iz.link = waveSample[f.wave][z];
            iz.set (G_SampleID, iz.link);
            ins.zones.push_back (iz);
        }
        bank.instruments.push_back (ins);

        SoundBank::Preset pr;
        pr.name = gmProgramName (p);
        pr.bank = 0;
        pr.program = p;
        SoundBank::Zone pz;
        pz.link = (int) bank.instruments.size() - 1;
        pz.set (G_Instrument, pz.link);
        pr.zones.push_back (pz);
        bank.presets.push_back (pr);
    }

    // ---- drum kit ----
    int ds[15];
    for (int t = 0; t < 15; ++t)
    {
        const auto d = drum (t);
        ds[t] = b.addSample (d, 0, 0, kRate, 60, 0, "drum");
    }
    struct DK { int key, type, semis, pan, excl, atten; };
    static const DK kit[] = {
        { 35, 0, -2, 0, 0, 0 }, { 36, 0, 0, 0, 0, 0 }, { 37, 9, 0, 0, 0, 40 }, { 38, 1, 0, 0, 0, 0 }, { 39, 2, 0, -150, 0, 20 },
        { 40, 1, 3, 0, 0, 0 }, { 41, 6, -5, -250, 0, 0 }, { 42, 3, 0, 150, 1, 60 }, { 43, 6, -3, -180, 0, 0 },
        { 44, 5, 0, 150, 1, 60 }, { 45, 6, 0, -100, 0, 0 }, { 46, 4, 0, 150, 1, 70 }, { 47, 6, 2, 0, 0, 0 },
        { 48, 6, 5, 100, 0, 0 }, { 49, 7, 0, -200, 0, 50 }, { 50, 6, 8, 180, 0, 0 }, { 51, 8, 0, 220, 0, 60 },
        { 52, 7, -3, 250, 0, 60 }, { 53, 8, 7, 220, 0, 60 }, { 54, 11, 0, 200, 0, 60 }, { 55, 7, 5, -150, 0, 70 },
        { 56, 10, 0, 150, 0, 60 }, { 57, 7, 1, 200, 0, 50 }, { 58, 12, -5, -200, 0, 60 }, { 59, 8, -1, 220, 0, 60 },
        { 60, 6, 19, 120, 0, 30 }, { 61, 6, 14, 120, 0, 30 }, { 62, 6, 11, -150, 0, 40 }, { 63, 6, 13, -150, 0, 30 },
        { 64, 6, 8, -150, 0, 30 }, { 65, 6, 16, 180, 0, 30 }, { 66, 6, 12, 180, 0, 30 }, { 67, 10, 9, -200, 0, 60 },
        { 68, 10, 5, -200, 0, 60 }, { 69, 12, 0, 200, 0, 60 }, { 70, 12, 4, 200, 0, 60 }, { 71, 14, -12, -250, 3, 80 },
        { 72, 14, -14, -250, 3, 80 }, { 73, 12, -4, 250, 4, 60 }, { 74, 12, -7, 250, 4, 60 }, { 75, 13, 3, 150, 0, 50 },
        { 76, 13, 0, -150, 0, 50 }, { 77, 13, -4, -150, 0, 50 }, { 78, 6, 22, 0, 5, 50 }, { 79, 6, 20, 0, 5, 50 },
        { 80, 14, 0, 250, 2, 70 }, { 81, 14, 0, 250, 2, 70 } };
    SoundBank::Instrument kitIns;
    kitIns.name = "Built-in Kit";
    for (const auto& k : kit)
    {
        SoundBank::Zone iz;
        iz.keyLo = iz.keyHi = k.key;
        iz.setMask |= (1ull << G_KeyRange);
        iz.set (G_OverridingRootKey, k.key - k.semis);
        iz.set (G_Pan, k.pan);
        iz.set (G_InitialAttenuation, k.atten);
        iz.set (G_ReleaseVolEnv, tc (k.type == 4 || k.key == 80 ? 0.08 : 0.6));
        if (k.excl) iz.set (G_ExclusiveClass, k.excl);
        iz.link = ds[k.type];
        iz.set (G_SampleID, iz.link);
        kitIns.zones.push_back (iz);
    }
    bank.instruments.push_back (kitIns);
    SoundBank::Preset kp;
    kp.name = "STANDARD";
    kp.bank = 128;
    kp.program = 0;
    SoundBank::Zone kz;
    kz.link = (int) bank.instruments.size() - 1;
    kz.set (G_Instrument, kz.link);
    kp.zones.push_back (kz);
    bank.presets.push_back (kp);

    b.finish();
    return b.bank;
}
} // namespace sc
