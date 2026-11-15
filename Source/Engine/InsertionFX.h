// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - GS insertion effect (SC-88Pro / SC-8850 "EFX"): one stereo processor shared by the
// parts whose EFX switch is on.
#pragma once

#include "Dsp.h"
#include "Effects.h"
#include "Part.h"
#include <memory>

namespace juce::dsp { template <typename T> class Oversampling; }

namespace sc
{
struct EfxTypeInfo
{
    int code;                 // 40 03 00 MSB/LSB
    const char* name;
    int algo;
    uint8_t defaults[20];
    const char* paramNames[4]; // the first four parameters (shown on the LCD)
};

class InsertionFX
{
public:
    InsertionFX();
    ~InsertionFX();

    void prepare (float sampleRate, int maxBlock);
    void reset();
    /** Sets the type and loads its default parameters (as the Sound Canvas does). */
    void setType (int code);
    void setParam (int index, int value);
    void setParams (const EfxParams& p);
    const EfxParams& params() const { return prm; }
    bool isThru() const { return algo == 0; }
    /** Stereo in place. */
    void process (float* L, float* R, int n);

    static int numTypes();
    static const EfxTypeInfo& typeAt (int i);
    static const EfxTypeInfo& info (int code);
    static int indexOf (int code);

private:
    struct Blocks;
    std::unique_ptr<Blocks> b;
    EfxParams prm;
    int algo = 0;
    float sr = 48000.0f;
    void configure();
};
} // namespace sc
