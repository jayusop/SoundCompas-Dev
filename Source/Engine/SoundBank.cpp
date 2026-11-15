// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "SoundBank.h"

#include <algorithm>
#include <cstring>

namespace sc
{
namespace
{
int16_t defaultGen (int g)
{
    switch (g)
    {
        case G_InitialFilterFc: return 13500;
        case G_DelayModLFO: case G_DelayVibLFO: case G_DelayModEnv: case G_AttackModEnv: case G_HoldModEnv:
        case G_DecayModEnv: case G_ReleaseModEnv: case G_DelayVolEnv: case G_AttackVolEnv: case G_HoldVolEnv:
        case G_DecayVolEnv: case G_ReleaseVolEnv:
            return -12000;
        case G_ScaleTuning: return 100;
        case G_Keynum: case G_Velocity: case G_OverridingRootKey: return -1;
        default: return 0;
    }
}

/** Generators that are not additive at preset level (SF2 2.04 8.5). */
bool presetAdditive (int g)
{
    switch (g)
    {
        case G_StartAddrsOffset: case G_EndAddrsOffset: case G_StartloopAddrsOffset: case G_EndloopAddrsOffset:
        case G_StartAddrsCoarseOffset: case G_EndAddrsCoarseOffset: case G_StartloopAddrsCoarseOffset:
        case G_EndloopAddrsCoarseOffset: case G_Instrument: case G_KeyRange: case G_VelRange: case G_Keynum:
        case G_Velocity: case G_SampleID: case G_SampleModes: case G_ExclusiveClass: case G_OverridingRootKey:
            return false;
        default: return true;
    }
}

uint32_t rd32 (const uint8_t* p) { return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24); }
uint16_t rd16 (const uint8_t* p) { return (uint16_t) (p[0] | (p[1] << 8)); }

std::string fixedString (const uint8_t* p, size_t maxLen)
{
    size_t n = 0;
    while (n < maxLen && p[n] != 0) ++n;
    std::string s ((const char*) p, n);
    while (! s.empty() && (s.back() == ' ' || (unsigned char) s.back() < 32)) s.pop_back();
    for (auto& c : s) if ((unsigned char) c < 32 || (unsigned char) c > 126) c = '?';
    return s;
}

// The GS layer of the synth implements these SF2 default modulators itself (CC7/CC11 volume, CC10 pan,
// CC91/CC93 sends, pitch wheel, CC1 and channel pressure vibrato) with the Roland control curves.
// A bank modulator with the same source and destination is a re-definition of that default: skip it so
// the control is not applied twice.
bool handledByGSLayer (const Modulator& m)
{
    const int idx = m.src & 0x7F;
    const bool cc = (m.src & 0x80) != 0;
    if (cc && (idx == 7 || idx == 11) && m.dest == G_InitialAttenuation) return true;
    if (cc && idx == 10 && m.dest == G_Pan) return true;
    if (cc && idx == 91 && m.dest == G_ReverbEffectsSend) return true;
    if (cc && idx == 93 && m.dest == G_ChorusEffectsSend) return true;
    if (cc && idx == 1 && m.dest == G_VibLfoToPitch) return true;
    if (! cc && idx == 13 && m.dest == G_VibLfoToPitch) return true;
    if (! cc && idx == 14 && m.dest == 59 /* initial pitch (non-standard dest used by defaults) */) return true;
    return false;
}

struct Chunk { const uint8_t* data = nullptr; uint32_t size = 0; };
} // namespace

void SoundBank::buildIndex()
{
    index.assign (129 * 128, -1);
    for (size_t i = 0; i < presets.size(); ++i)
    {
        const auto& p = presets[i];
        if (p.bank < 0 || p.bank > 128 || p.program < 0 || p.program > 127) continue;
        auto& slot = index[(size_t) (p.bank * 128 + p.program)];
        if (slot < 0) slot = (int) i; // first definition wins
    }
}

std::shared_ptr<SoundBank> SoundBank::loadSF2 (const juce::File& file, juce::String& error)
{
    juce::FileInputStream in (file);
    if (! in.openedOk()) { error = "cannot open " + file.getFileName(); return nullptr; }

    uint8_t hdr[12];
    if (in.read (hdr, 12) != 12 || std::memcmp (hdr, "RIFF", 4) != 0 || std::memcmp (hdr + 8, "sfbk", 4) != 0)
    {
        error = file.getFileName() + " is not a SoundFont 2 file";
        return nullptr;
    }

    auto bank = std::make_shared<SoundBank>();
    bank->file = file;
    juce::MemoryBlock pdta;
    std::vector<uint8_t> sm24;
    int64_t smplFrames = -1;
    std::string bankName;
    const int64_t total = in.getTotalLength();

    // Walk the top-level LIST chunks. The (large) sample pool is read straight into its final vector.
    while (in.getPosition() + 8 <= total)
    {
        uint8_t ch[8];
        if (in.read (ch, 8) != 8) break;
        const uint32_t sz = rd32 (ch + 4);
        const int64_t next = in.getPosition() + sz + (sz & 1);
        if (std::memcmp (ch, "LIST", 4) == 0 && sz >= 4)
        {
            uint8_t type[4];
            in.read (type, 4);
            const int64_t listEnd = in.getPosition() - 4 + sz;
            if (std::memcmp (type, "pdta", 4) == 0)
            {
                pdta.setSize (sz - 4);
                in.read (pdta.getData(), (int) (sz - 4));
            }
            else
            {
                while (in.getPosition() + 8 <= listEnd)
                {
                    uint8_t sub[8];
                    if (in.read (sub, 8) != 8) break;
                    const uint32_t ssz = rd32 (sub + 4);
                    const int64_t subNext = in.getPosition() + ssz + (ssz & 1);
                    if (std::memcmp (sub, "smpl", 4) == 0)
                    {
                        smplFrames = ssz / 2;
                        bank->samples16.assign ((size_t) smplFrames + kGuard, 0);
                        const int64_t bytes = smplFrames * 2;
                        int64_t done = 0;
                        auto* dst = reinterpret_cast<char*> (bank->samples16.data());
                        while (done < bytes)
                        {
                            const int chunk = (int) std::min<int64_t> (bytes - done, 1 << 24);
                            const int got = in.read (dst + done, chunk);
                            if (got <= 0) break;
                            done += got;
                        }
                        if (done != bytes) { error = "truncated sample data"; return nullptr; }
                    }
                    else if (std::memcmp (sub, "sm24", 4) == 0)
                    {
                        sm24.resize (ssz);
                        in.read (sm24.data(), (int) ssz);
                    }
                    else if (std::memcmp (sub, "INAM", 4) == 0 && ssz < 1024)
                    {
                        std::vector<uint8_t> s (ssz + 1, 0);
                        in.read (s.data(), (int) ssz);
                        bankName = fixedString (s.data(), ssz);
                    }
                    in.setPosition (subNext);
                }
            }
            in.setPosition (listEnd + (sz & 1));
        }
        else
        {
            in.setPosition (next);
        }
    }

    if (smplFrames < 0 || pdta.getSize() == 0)
    {
        error = "incomplete SoundFont (compressed SF3 banks are not supported)";
        return nullptr;
    }

    // ---- pdta sub-chunks ----
    Chunk phdr, pbag, pmod, pgen, inst, ibag, imod, igen, shdr;
    {
        const auto* d = static_cast<const uint8_t*> (pdta.getData());
        const size_t n = pdta.getSize();
        size_t p = 0;
        while (p + 8 <= n)
        {
            const uint32_t csz = rd32 (d + p + 4);
            if (p + 8 + csz > n) break;
            const Chunk c { d + p + 8, csz };
            const char* id = (const char*) (d + p);
            if (! std::memcmp (id, "phdr", 4)) phdr = c;
            else if (! std::memcmp (id, "pbag", 4)) pbag = c;
            else if (! std::memcmp (id, "pmod", 4)) pmod = c;
            else if (! std::memcmp (id, "pgen", 4)) pgen = c;
            else if (! std::memcmp (id, "inst", 4)) inst = c;
            else if (! std::memcmp (id, "ibag", 4)) ibag = c;
            else if (! std::memcmp (id, "imod", 4)) imod = c;
            else if (! std::memcmp (id, "igen", 4)) igen = c;
            else if (! std::memcmp (id, "shdr", 4)) shdr = c;
            p += 8 + csz + (csz & 1);
        }
    }
    if (! phdr.data || ! pbag.data || ! pgen.data || ! inst.data || ! ibag.data || ! igen.data || ! shdr.data)
    {
        error = "SoundFont is missing preset data";
        return nullptr;
    }

    // ---- 24-bit samples ----
    if (! sm24.empty() && (int64_t) sm24.size() >= smplFrames)
    {
        bank->samples24.assign ((size_t) smplFrames + kGuard, 0.0f);
        for (int64_t i = 0; i < smplFrames; ++i)
        {
            const int32_t v = ((int32_t) bank->samples16[(size_t) i] << 8) | sm24[(size_t) i];
            bank->samples24[(size_t) i] = (float) v * (1.0f / 8388608.0f);
        }
    }

    // ---- samples ----
    const size_t nsh = shdr.size / 46;
    for (size_t i = 0; i + 1 < nsh; ++i)
    {
        const uint8_t* p = shdr.data + i * 46;
        Sample s;
        s.name = fixedString (p, 20);
        s.start = rd32 (p + 20); s.end = rd32 (p + 24); s.loopStart = rd32 (p + 28); s.loopEnd = rd32 (p + 32);
        s.rate = rd32 (p + 36); s.root = p[40]; s.correction = (int8_t) p[41]; s.type = rd16 (p + 44);
        if (s.type & 0x10) { error = "compressed (SF3) samples are not supported"; return nullptr; }
        const auto maxIdx = (uint32_t) smplFrames;
        s.end = std::min (s.end, maxIdx);
        s.start = std::min (s.start, s.end);
        if (s.rate < 400 || s.rate > 384000) s.rate = 44100;
        if (s.root > 127) s.root = 60;
        if (s.type & 0x8000) s.end = s.start; // ROM sample: not available
        bank->samples.push_back (std::move (s));
    }

    auto readMods = [] (const Chunk& mod, int m0, int m1, std::vector<Modulator>& out)
    {
        if (! mod.data) return;
        const int nmod = (int) (mod.size / 10);
        for (int m = m0; m < m1 && m < nmod; ++m)
        {
            const uint8_t* p = mod.data + m * 10;
            Modulator md;
            md.src = rd16 (p); md.dest = rd16 (p + 2); md.amount = (int16_t) rd16 (p + 4);
            md.amtSrc = rd16 (p + 6); md.trans = rd16 (p + 8);
            if (md.dest >= kNumGens || (md.dest & 0x8000)) continue; // linked modulators unsupported
            if (handledByGSLayer (md)) continue;
            bool replaced = false;
            for (auto& e : out) if (e.sameAs (md)) { e = md; replaced = true; break; }
            if (! replaced) out.push_back (md);
        }
    };

    auto readZones = [&] (const Chunk& bag, const Chunk& gen, const Chunk& mod, int bagStart, int bagEnd, int linkGen,
                          Zone& global, bool& hasGlobal, std::vector<Zone>& zones)
    {
        const int nbag = (int) (bag.size / 4);
        const int ngen = (int) (gen.size / 4);
        for (int b = bagStart; b < bagEnd && b + 1 < nbag; ++b)
        {
            const int g0 = rd16 (bag.data + b * 4), g1 = rd16 (bag.data + (b + 1) * 4);
            const int m0 = rd16 (bag.data + b * 4 + 2), m1 = rd16 (bag.data + (b + 1) * 4 + 2);
            Zone z;
            bool hasLink = false;
            for (int g = g0; g < g1 && g < ngen; ++g)
            {
                const uint8_t* p = gen.data + g * 4;
                const int oper = rd16 (p);
                if (oper >= kNumGens) continue;
                if (oper == G_KeyRange) { z.keyLo = p[2]; z.keyHi = p[3]; }
                else if (oper == G_VelRange) { z.velLo = p[2]; z.velHi = p[3]; }
                else z.gen[oper] = (int16_t) rd16 (p + 2);
                z.setMask |= (1ull << oper);
                if (oper == linkGen) { z.link = rd16 (p + 2); hasLink = true; break; } // link is last
            }
            readMods (mod, m0, m1, z.mods);
            if (hasLink) zones.push_back (std::move (z));
            else if (b == bagStart) { global = std::move (z); hasGlobal = true; }
        }
    };

    const int ninst = (int) (inst.size / 22);
    for (int i = 0; i + 1 < ninst; ++i)
    {
        const uint8_t* p = inst.data + i * 22;
        Instrument in2;
        in2.name = fixedString (p, 20);
        readZones (ibag, igen, imod, rd16 (p + 20), rd16 (p + 22 + 20), G_SampleID, in2.global, in2.hasGlobal, in2.zones);
        bank->instruments.push_back (std::move (in2));
    }

    const int nph = (int) (phdr.size / 38);
    for (int i = 0; i + 1 < nph; ++i)
    {
        const uint8_t* p = phdr.data + i * 38;
        Preset pr;
        pr.name = fixedString (p, 20);
        pr.program = rd16 (p + 20); pr.bank = rd16 (p + 22);
        readZones (pbag, pgen, pmod, rd16 (p + 24), rd16 (p + 38 + 24), G_Instrument, pr.global, pr.hasGlobal, pr.zones);
        bank->presets.push_back (std::move (pr));
    }

    if (bank->presets.empty()) { error = "SoundFont has no presets"; return nullptr; }
    bank->name = bankName.empty() ? file.getFileNameWithoutExtension().toStdString() : bankName;
    bank->buildIndex();
    return bank;
}

int SoundBank::collect (const Preset& pr, int key, int vel, Region* out, int maxOut) const
{
    auto inRange = [key, vel] (const Zone& z, const Zone* global)
    {
        int kl = z.keyLo, kh = z.keyHi, vl = z.velLo, vh = z.velHi;
        if (global && ! z.isSet (G_KeyRange) && global->isSet (G_KeyRange)) { kl = global->keyLo; kh = global->keyHi; }
        if (global && ! z.isSet (G_VelRange) && global->isSet (G_VelRange)) { vl = global->velLo; vh = global->velHi; }
        return key >= kl && key <= kh && vel >= vl && vel <= vh;
    };

    int count = 0;
    const Zone* pglob = pr.hasGlobal ? &pr.global : nullptr;
    for (const auto& pz : pr.zones)
    {
        if (! inRange (pz, pglob)) continue;
        if (pz.link < 0 || pz.link >= (int) instruments.size()) continue;
        const Instrument& ins = instruments[(size_t) pz.link];
        const Zone* iglob = ins.hasGlobal ? &ins.global : nullptr;

        for (const auto& iz : ins.zones)
        {
            if (! inRange (iz, iglob)) continue;
            if (iz.link < 0 || iz.link >= (int) samples.size()) continue;
            const Sample& smp = samples[(size_t) iz.link];
            if (smp.end <= smp.start + 1) continue;
            if (count >= maxOut) return count;

            Region& r = out[count++];
            r.sample = &smp;
            r.setMask = 0;
            {
                auto layered = [] (const Zone& z, const Zone* g)
                {
                    int vl = z.velLo, vh = z.velHi;
                    if (g && ! z.isSet (G_VelRange) && g->isSet (G_VelRange)) { vl = g->velLo; vh = g->velHi; }
                    return vl > 0 || vh < 127;
                };
                r.velLayered = layered (iz, iglob) || layered (pz, pglob);
            }
            for (int g = 0; g < kNumGens; ++g)
            {
                int v = defaultGen (g);
                if (iglob && iglob->isSet (g)) { v = iglob->gen[g]; r.setMask |= (1ull << g); }
                if (iz.isSet (g)) { v = iz.gen[g]; r.setMask |= (1ull << g); }
                if (presetAdditive (g))
                {
                    int add = 0;
                    if (pglob && pglob->isSet (g)) { add = pglob->gen[g]; r.setMask |= (1ull << g); }
                    if (pz.isSet (g)) { add = pz.gen[g]; r.setMask |= (1ull << g); }
                    v += add;
                }
                r.gen[g] = v;
            }

            // ---- modulators: defaults <- instrument global <- instrument zone; preset level is additive ----
            r.numMods = 0;
            auto addOrReplace = [&r] (const Modulator& m)
            {
                for (int i = 0; i < r.numMods; ++i) if (r.mods[i].sameAs (m)) { r.mods[i] = m; return; }
                if (r.numMods < kMaxRegionMods) r.mods[r.numMods++] = m;
            };
            // 1) velocity -> attenuation (concave, negative, unipolar), 96 dB
            addOrReplace ({ 0x0502, G_InitialAttenuation, 0, 0, 960 });
            // 2) velocity -> filter cutoff, -2400 cents. Applied only when the zone defines its own filter, as
            //    sample-based GM banks are voiced for an open filter (same rule as the RSE engine).
            if ((r.setMask >> G_InitialFilterFc) & 1u && r.gen[G_InitialFilterFc] < 13500)
                addOrReplace ({ 0x0102, G_InitialFilterFc, 0, 0, -2400 });
            if (iglob) for (const auto& m : iglob->mods) addOrReplace (m);
            for (const auto& m : iz.mods) addOrReplace (m);

            const int instEnd = r.numMods;
            auto addPreset = [&r, instEnd] (const Modulator& m)
            {
                for (int i = instEnd; i < r.numMods; ++i) if (r.mods[i].sameAs (m)) { r.mods[i] = m; return; }
                if (r.numMods < kMaxRegionMods) r.mods[r.numMods++] = m;
            };
            if (pglob) for (const auto& m : pglob->mods) addPreset (m);
            for (const auto& m : pz.mods) addPreset (m);
        }
    }
    return count;
}
double SoundBank::loudnessDb (const Preset& p) const
{
    double sum = 0;
    int keys = 0;
    for (int key : { 48, 60, 72 })
    {
        Region r[32];
        const int n = collect (p, key, 127, r, 32);
        if (n <= 0) continue;
        double pw = 0;
        for (int i = 0; i < n; ++i)
        {
            const auto& s = *r[i].sample;
            const uint32_t len = std::min<uint32_t> (s.end - s.start, std::max<uint32_t> (1, s.rate / 2));
            double e = 0;
            for (uint32_t k = 0; k < len; ++k) { const double v = samples16[s.start + k] / 32768.0; e += v * v; }
            // same 0.4 dB attenuation scaling as the voice
            pw += e / len * std::pow (10.0, -0.4 * r[i].gen[G_InitialAttenuation] / 100.0);
        }
        sum += 10.0 * std::log10 (pw + 1e-20);
        ++keys;
    }
    return keys > 0 ? sum / keys : -200.0;
}

int SoundBank::addOverlay (const SoundBank& ov)
{
    if (ov.presets.empty() || ov.samples16.empty()) return 0;

    // loudness of the presets that are about to be replaced
    std::vector<double> oldLoud;
    for (const auto& p : ov.presets)
    {
        const auto* old = find (p.bank, p.program);
        oldLoud.push_back (old ? loudnessDb (*old) : 1.0e9);
    }

    // ---- sample pool: overlay frames appended after ours (both keep their guard padding) ----
    const auto frameOffset = (uint32_t) samples16.size();
    const bool want24 = ! samples24.empty() || ! ov.samples24.empty();
    if (want24)
    {
        if (samples24.empty())
        {
            samples24.resize (samples16.size());
            for (size_t i = 0; i < samples16.size(); ++i) samples24[i] = (float) samples16[i] * (1.0f / 32768.0f);
        }
        const size_t base = samples24.size();
        samples24.resize (base + ov.samples16.size());
        if (! ov.samples24.empty()) std::copy (ov.samples24.begin(), ov.samples24.end(), samples24.begin() + (std::ptrdiff_t) base);
        else for (size_t i = 0; i < ov.samples16.size(); ++i) samples24[base + i] = (float) ov.samples16[i] * (1.0f / 32768.0f);
    }
    samples16.insert (samples16.end(), ov.samples16.begin(), ov.samples16.end());

    const int sampleOffset = (int) samples.size();
    for (auto s : ov.samples)
    {
        s.start += frameOffset; s.end += frameOffset; s.loopStart += frameOffset; s.loopEnd += frameOffset;
        samples.push_back (std::move (s));
    }
    const int instOffset = (int) instruments.size();
    for (auto inst : ov.instruments)
    {
        // A multi-layer instrument (e.g. a piano with 16 recorded dynamics) already carries its dynamics in
        // the samples; the full SF2 default velocity curve on top would make pp far too quiet. Halve it,
        // unless the instrument defines its own velocity -> attenuation modulator.
        std::vector<std::pair<int, int>> layers;
        bool ownVelMod = false;
        for (const auto& z : inst.zones)
        {
            if ((z.velLo > 0 || z.velHi < 127) && std::find (layers.begin(), layers.end(), std::make_pair (z.velLo, z.velHi)) == layers.end())
                layers.emplace_back (z.velLo, z.velHi);
            for (const auto& m : z.mods) if (m.dest == G_InitialAttenuation && (m.src & 0xFF) == 2) ownVelMod = true;
        }
        for (const auto& m : inst.global.mods) if (m.dest == G_InitialAttenuation && (m.src & 0xFF) == 2) ownVelMod = true;
        if (layers.size() >= 4 && ! ownVelMod)
        {
            inst.hasGlobal = true;
            inst.global.mods.push_back ({ 0x0502, G_InitialAttenuation, 0, 0, 480 });
        }
        for (auto& z : inst.zones) if (z.link >= 0) z.link += sampleOffset;
        instruments.push_back (std::move (inst));
    }

    // ---- presets: the overlay wins on the same bank / program ----
    int taken = 0;
    for (auto p : ov.presets)
    {
        for (auto& z : p.zones) if (z.link >= 0) z.link += instOffset;
        presets.erase (std::remove_if (presets.begin(), presets.end(),
                                       [&] (const Preset& q) { return q.bank == p.bank && q.program == p.program; }),
                       presets.end());
        presets.push_back (std::move (p));
        ++taken;
    }
    overlayNames.push_back (ov.name);
    buildIndex();

    // level-match each overlay preset to the preset it replaced (preset-level attenuation is additive)
    for (size_t i = 0; i < ov.presets.size(); ++i)
    {
        if (oldLoud[i] > 1.0e8) continue;
        auto* p = const_cast<Preset*> (find (ov.presets[i].bank, ov.presets[i].program));
        if (! p) continue;
        const double diffDb = loudnessDb (*p) - oldLoud[i];
        const int addCb = (int) std::lround (std::clamp (diffDb, -30.0, 30.0) * 10.0 / 0.4);
        p->hasGlobal = true;
        p->global.set (G_InitialAttenuation, (p->global.isSet (G_InitialAttenuation) ? p->global.gen[G_InitialAttenuation] : 0) + addCb);
    }
    return taken;
}
} // namespace sc
