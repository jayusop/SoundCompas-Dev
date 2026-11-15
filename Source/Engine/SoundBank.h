// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - SoundFont 2.04 bank (generators, modulators, 16/24-bit samples)
#pragma once

#include <juce_core/juce_core.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sc
{
enum Gen
{
    G_StartAddrsOffset = 0, G_EndAddrsOffset = 1, G_StartloopAddrsOffset = 2, G_EndloopAddrsOffset = 3,
    G_StartAddrsCoarseOffset = 4, G_ModLfoToPitch = 5, G_VibLfoToPitch = 6, G_ModEnvToPitch = 7,
    G_InitialFilterFc = 8, G_InitialFilterQ = 9, G_ModLfoToFilterFc = 10, G_ModEnvToFilterFc = 11,
    G_EndAddrsCoarseOffset = 12, G_ModLfoToVolume = 13, G_ChorusEffectsSend = 15, G_ReverbEffectsSend = 16,
    G_Pan = 17, G_DelayModLFO = 21, G_FreqModLFO = 22, G_DelayVibLFO = 23, G_FreqVibLFO = 24,
    G_DelayModEnv = 25, G_AttackModEnv = 26, G_HoldModEnv = 27, G_DecayModEnv = 28, G_SustainModEnv = 29,
    G_ReleaseModEnv = 30, G_KeynumToModEnvHold = 31, G_KeynumToModEnvDecay = 32,
    G_DelayVolEnv = 33, G_AttackVolEnv = 34, G_HoldVolEnv = 35, G_DecayVolEnv = 36, G_SustainVolEnv = 37,
    G_ReleaseVolEnv = 38, G_KeynumToVolEnvHold = 39, G_KeynumToVolEnvDecay = 40,
    G_Instrument = 41, G_KeyRange = 43, G_VelRange = 44, G_StartloopAddrsCoarseOffset = 45, G_Keynum = 46,
    G_Velocity = 47, G_InitialAttenuation = 48, G_EndloopAddrsCoarseOffset = 50, G_CoarseTune = 51,
    G_FineTune = 52, G_SampleID = 53, G_SampleModes = 54, G_ScaleTuning = 56, G_ExclusiveClass = 57,
    G_OverridingRootKey = 58,
    kNumGens = 61
};

/** One SF2 modulator (sfModList / sfInstModList record). */
struct Modulator
{
    uint16_t src = 0, dest = 0, amtSrc = 0, trans = 0;
    int16_t amount = 0;
    bool sameAs (const Modulator& o) const { return src == o.src && dest == o.dest && amtSrc == o.amtSrc; }
};

class SoundBank
{
public:
    /** Loads a .sf2 file. Returns nullptr and sets error on failure. */
    static std::shared_ptr<SoundBank> loadSF2 (const juce::File& file, juce::String& error);

    struct Zone
    {
        int16_t gen[kNumGens] {};
        uint64_t setMask = 0;
        int keyLo = 0, keyHi = 127, velLo = 0, velHi = 127;
        int link = -1; // instrument (preset zones) or sample (instrument zones)
        std::vector<Modulator> mods;
        bool isSet (int g) const { return (setMask >> g) & 1u; }
        void set (int g, int v) { gen[g] = (int16_t) v; setMask |= (1ull << g); }
    };

    struct Sample
    {
        uint32_t start = 0, end = 0, loopStart = 0, loopEnd = 0, rate = 44100;
        int root = 60, correction = 0;
        uint16_t type = 1;
        std::string name;
    };

    struct Instrument { std::string name; Zone global; bool hasGlobal = false; std::vector<Zone> zones; };
    struct Preset { std::string name; int bank = 0, program = 0; Zone global; bool hasGlobal = false; std::vector<Zone> zones; };

    static constexpr int kMaxRegionMods = 32;

    /** A fully resolved (preset + instrument) zone, ready to start one voice. */
    struct Region
    {
        int gen[kNumGens];
        uint64_t setMask = 0;           // generators set explicitly anywhere in the hierarchy
        Modulator mods[kMaxRegionMods];
        int numMods = 0;
        const Sample* sample = nullptr;
        bool velLayered = false;        // the zone covers only part of the velocity range (velocity layers)
    };

    /** Preset lookup (bank 0..128, program 0..127). nullptr when absent. O(1). */
    const Preset* find (int bank, int program) const
    {
        if (bank < 0 || bank > 128 || program < 0 || program > 127) return nullptr;
        const int i = index[(size_t) (bank * 128 + program)];
        return i < 0 ? nullptr : &presets[(size_t) i];
    }

    /** Collects every region of the preset that the key/velocity triggers. Allocation-free. */
    int collect (const Preset& p, int key, int vel, Region* out, int maxOut) const;

    /** Sample data: 16-bit always; samples24 holds the full 24-bit data (as float) when the bank has sm24. */
    const int16_t* data16() const { return samples16.data(); }
    const float* data24() const { return samples24.empty() ? nullptr : samples24.data(); }
    size_t numSampleFrames() const { return samples16.size(); }

    std::string name;
    juce::File file;
    bool builtIn = false;
    std::vector<int16_t> samples16;
    std::vector<float> samples24;
    std::vector<Sample> samples;
    std::vector<Instrument> instruments;
    std::vector<Preset> presets;

    /** Merges an overlay bank (e.g. a dedicated piano SoundFont): its presets replace the presets with the same
        bank / program here, everything else stays. Returns the number of presets taken over. Not real-time safe:
        call before the bank is handed to the synth. */
    int addOverlay (const SoundBank& overlay);
    std::vector<std::string> overlayNames;

    /** Builds the (bank, program) lookup table. Call after presets are filled. */
    void buildIndex();

    /** Padding (zero frames) appended after the sample pool so interpolators may read ahead. */
    static constexpr int kGuard = 64;

    /** Rough loudness of a preset at full velocity (dB, keys 48 / 60 / 72): used to level-match overlays. */
    double loudnessDb (const Preset& p) const;

private:
    std::vector<int> index;
};
} // namespace sc
