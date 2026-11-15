// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - band-limited polyphase windowed-sinc interpolator tables
#pragma once

namespace sc
{
/** Kaiser-windowed sinc kernels. Several cut-off "bands" are prepared so that pitching a sample up
    (read increment > 1) lowers the kernel cut-off accordingly: the voice never folds partials above the
    output Nyquist back into the audio band (a cubic Hermite interpolator aliases heavily there). */
struct SincTable
{
    static constexpr int kTaps = 24;        // kernel length: taps -11 .. +12 around the read position
    static constexpr int kHalf = 11;         // taps before the read position
    static constexpr int kPhases = 256;     // sub-sample phases (linearly interpolated between them)
    static constexpr int kBands = 7;

    alignas (32) float coef[kBands][kPhases + 1][kTaps];
    alignas (32) float delta[kBands][kPhases][kTaps];
    float bandEdge[kBands];                 // the largest read increment each band handles alias-free

    static const SincTable& get();          // built once (call from prepare(), not first on the audio thread)

    int bandFor (double inc) const
    {
        for (int b = 0; b < kBands - 1; ++b)
            if (inc <= bandEdge[b]) return b;
        return kBands - 1;
    }

private:
    SincTable();
};
} // namespace sc
