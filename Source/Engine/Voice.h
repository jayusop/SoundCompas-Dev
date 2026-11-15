// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - one sample-playback voice (SF2 2.04 synthesis model + GS real-time controls)
#pragma once

#include "Dsp.h"
#include "Part.h"
#include "Resampler.h"

namespace sc
{
constexpr int kBlock = 32; // control-rate block; all gains are ramped per sample inside it

struct Buses
{
    float* dryL; float* dryR;
    float* revL; float* revR;
    float* choL; float* choR;
    float* dlyL; float* dlyR;
    float* efxL; float* efxR;
};

struct NoteStart
{
    const SoundBank* bank = nullptr;
    const SoundBank::Region* region = nullptr;
    Part* part = nullptr;
    int key = 60;              // key used for synthesis (after drum "play note" remap)
    int noteKey = 60;          // key of the note-on (matches the note-off)
    int vel = 100;             // velocity after the GS velocity sense
    uint64_t age = 0;
    float outRate = 48000.0f;
    bool drum = false;
    bool ignoreNoteOff = false;
    float drumPitchSemis = 0.0f, drumLevel = 1.0f, drumPan = -1000.0f, drumRev = 1.0f, drumCho = 1.0f, drumDly = 1.0f;
    float portaFromSemis = 0.0f, portaTimeSec = 0.0f;
};

class Voice
{
public:
    enum class State : uint8_t { Off, On, Released, Dying };

    void start (const NoteStart& ns);
    /** Note-off (the synth has already applied the hold / sostenuto pedals). */
    void release();
    /** Fast (about 2 ms) fade - voice stealing, exclusive class, all-sound-off. */
    void kill (float outRate);
    /** Renders n <= kBlock samples into the buses. */
    void render (int n, const Buses& b, const PartRT& rt);

    bool active() const { return state != State::Off; }
    bool releasing() const { return state == State::Released || state == State::Dying; }
    float loudness() const { return envAmp * baseGain; }

    State state = State::Off;
    int partIndex = -1, noteKey = -1, exclusive = 0;
    uint64_t age = 0;
    bool held = false, sustained = false, sostenutoHeld = false, ignoreNoteOff = false;
    Part* part = nullptr;

private:
    // ---- sample ----
    const int16_t* d16 = nullptr;
    const float* d24 = nullptr;
    int64_t start0 = 0, end0 = 0, loopStart = 0, loopEnd = 0;
    int loopMode = 0;
    bool loopActive = false, looped = false;
    double pos = 0.0, inc = 1.0;
    double rateRatio = 1.0;          // sample rate / output rate
    float outRate = 48000.0f;

    // ---- static (note-on) synthesis values ----
    int key = 60, vel = 100;
    bool drum = false;
    float baseCents = 0;             // key, root, tuning generators
    float fcBaseCents = 13500, qBaseCb = 0, attenBaseCb = 0, panBase = 0;
    float revGen = 0, choGen = 0;
    float modEnvToPitch = 0, modEnvToFc = 0;
    float vibFreq = 8.176f, vibDelay = 0, vibToPitch = 0;
    float modFreq = 8.176f, modDelay = 0, modToPitch = 0, modToFc = 0, modToVolCb = 0;
    float drumPitchCents = 0, drumLevel = 1, drumPan = -1000, drumRev = 1, drumCho = 1, drumDly = 1;
    float portaSemis = 0, portaRate = 0;
    float baseGain = 1;              // for stealing decisions
    bool filterOn = false;

    // ---- modulators ----
    Modulator rtMods[SoundBank::kMaxRegionMods];
    int numRtMods = 0;
    float rtAdd[kNumGens] {};

    // ---- envelopes ----
    int volStage = 0, modStage = 0;
    float volT = 0, modT = 0;
    float envAmp = 0, envDb = 0;
    float modEnv = 0, modRelStart = 0;
    float vDelay = 0, vAttack = 0, vHold = 0, vDecay = 0, vSusDb = 0, vRelease = 0;
    float mDelay = 0, mAttack = 0, mHold = 0, mDecay = 0, mSus = 1, mRelease = 0;
    float time = 0;                  // seconds since note-on
    float vibPhase = 0, modPhase = 0;
    float fade = 1.0f, fadeStep = 0.0f;

    // ---- per-block ramps ----
    float gain0 = 0, fc0 = 20000;
    float panL0 = 0, panR0 = 0, rev0 = 0, cho0 = 0, dly0 = 0;
    bool firstBlock = true;
    int band = 0;
    dsp::TptSvf svf;
    float filterComp = 1.0f;

    void advanceEnvelopes (float dt);
    float srcValue (uint16_t src) const;
    float modValue (const Modulator& m) const;
    template <typename T> void renderSamples (const T* data, float* out, int n, double inc0, double inc1);
};
} // namespace sc
