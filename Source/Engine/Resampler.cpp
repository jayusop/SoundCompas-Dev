// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "Resampler.h"

#include <cmath>

namespace sc
{
namespace
{
double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;
    const double q = x * x * 0.25;
    for (int k = 1; k < 64; ++k)
    {
        term *= q / ((double) k * (double) k);
        sum += term;
        if (term < sum * 1.0e-17) break;
    }
    return sum;
}
} // namespace

SincTable::SincTable()
{
    // Band 0 covers playback at (or below) the sample's own rate; the others progressively lower the cut-off.
    const double edges[kBands] = { 1.0, 1.19, 1.41, 1.68, 2.0, 2.52, 3.17 };
    const double beta = 8.6;          // Kaiser window: ~ -90 dB side lobes (the 16-bit source is the limit)
    const double baseCut = 0.45;     // -6 dB point in cycles/sample at band 0 (19.8 kHz for 44.1 kHz samples)
    const double halfSpan = (double) kTaps * 0.5;
    const double i0b = besselI0 (beta);
    const double pi = 3.14159265358979323846;

    for (int b = 0; b < kBands; ++b)
    {
        bandEdge[b] = (float) edges[b];
        const double fc = baseCut / edges[b]; // normalised to the source sample rate
        for (int p = 0; p <= kPhases; ++p)
        {
            const double frac = (double) p / (double) kPhases;
            double row[kTaps];
            double sum = 0.0;
            for (int j = 0; j < kTaps; ++j)
            {
                const double t = (double) (j - kHalf) - frac;        // distance from the read position
                const double x = 2.0 * fc * t;
                const double sinc = std::abs (x) < 1.0e-12 ? 1.0 : std::sin (pi * x) / (pi * x);
                const double w = t / halfSpan;                         // -1 .. 1 over the kernel
                const double win = std::abs (w) >= 1.0 ? 0.0 : besselI0 (beta * std::sqrt (1.0 - w * w)) / i0b;
                row[j] = 2.0 * fc * sinc * win;
                sum += row[j];
            }
            for (int j = 0; j < kTaps; ++j) coef[b][p][j] = (float) (row[j] / sum); // unity DC gain per phase
        }
        for (int p = 0; p < kPhases; ++p)
            for (int j = 0; j < kTaps; ++j)
                delta[b][p][j] = coef[b][p + 1][j] - coef[b][p][j];
    }
}

const SincTable& SincTable::get()
{
    static const SincTable table;
    return table;
}
} // namespace sc
