// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - allocation-free DSP building blocks
#pragma once

#ifndef _USE_MATH_DEFINES
 #define _USE_MATH_DEFINES
#endif
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#ifndef M_PI
 #define M_PI 3.14159265358979323846
#endif

namespace sc::dsp
{
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float clamp01 (float x) { return std::min (1.0f, std::max (0.0f, x)); }
inline float flushDenormal (float x) { return std::abs (x) < 1.0e-20f ? 0.0f : x; }

/** Soft saturator, C1-continuous, unity slope at 0. */
inline float softClip (float x)
{
    const float a = std::abs (x);
    if (a < 0.5f) return x;
    const float s = x < 0 ? -1.0f : 1.0f;
    const float y = 0.5f + (a - 0.5f) / (1.0f + (a - 0.5f) * 2.0f);
    return s * std::min (y, 1.0f);
}

inline float fastTanh (float x)
{
    x = std::clamp (x, -4.5f, 4.5f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

struct Rng
{
    uint32_t s = 0x9E3779B9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float bipolar() { return (float) (int32_t) next() * (1.0f / 2147483648.0f); }
    float unipolar() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }
};

struct OnePoleLP
{
    float a = 1.0f, z = 0.0f;
    void setHz (float hz, float sr) { a = 1.0f - std::exp (-kTwoPi * std::min (hz, sr * 0.49f) / sr); }
    float process (float x) { z += a * (x - z); return z; }
    void reset() { z = 0.0f; }
};

struct OnePoleHP
{
    float a = 1.0f, z = 0.0f;
    void setHz (float hz, float sr) { a = 1.0f - std::exp (-kTwoPi * hz / sr); }
    float process (float x) { z += a * (x - z); return x - z; }
    void reset() { z = 0.0f; }
};

/** RBJ biquad (transposed direct form II). */
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0.0f; }

    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2)
    {
        b0 = (float) (nb0 / na0); b1 = (float) (nb1 / na0); b2 = (float) (nb2 / na0);
        a1 = (float) (na1 / na0); a2 = (float) (na2 / na0);
    }
    void lowShelf (float f, float db, float sr, float q = 0.7071f)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * M_PI * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / (2.0 * q), sq = 2.0 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
             (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
    void highShelf (float f, float db, float sr, float q = 0.7071f)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * M_PI * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / (2.0 * q), sq = 2.0 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
             (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
    }
    void peak (float f, float db, float q, float sr)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * M_PI * f / sr, al = std::sin (w) / (2.0 * q), c = std::cos (w);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowPass (float f, float q, float sr)
    {
        const double w = 2.0 * M_PI * std::min (f, sr * 0.49f) / sr, al = std::sin (w) / (2.0 * q), c = std::cos (w);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highPass (float f, float q, float sr)
    {
        const double w = 2.0 * M_PI * f / sr, al = std::sin (w) / (2.0 * q), c = std::cos (w);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void bandPass (float f, float q, float sr)
    {
        const double w = 2.0 * M_PI * std::min (f, sr * 0.49f) / sr, al = std::sin (w) / (2.0 * q), c = std::cos (w);
        set (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
};

/** Topology-preserving-transform state-variable filter (Zavalishin): stable under fast modulation. */
struct TptSvf
{
    float g = 0.5f, k = 1.414f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (float fc, float q, float sr)
    {
        g = std::tan (kPi * std::min (fc, sr * 0.47f) / sr);
        k = 1.0f / std::max (q, 0.5f);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void reset() { ic1 = ic2 = 0.0f; }
    float lp (float x)
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        return v2;
    }
    /** returns band-pass; low/high in the out parameters */
    float process (float x, float& low, float& high)
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        low = v2; high = x - k * v1 - v2;
        return v1;
    }
};

/** Power-of-two circular delay line with fractional (cubic) reads. */
class DelayLine
{
public:
    void allocate (int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1;
        w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    int capacity() const { return mask - 3; }
    void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    /** integer delay (>= 1: 1 = the sample pushed last) */
    float tap (int d) const { return buf[(size_t) ((w - d) & mask)]; }
    /** fractional delay >= 1, cubic Hermite */
    float read (float d) const
    {
        d = std::clamp (d, 1.0f, (float) (mask - 3));
        const int i = (int) d;
        const float f = d - (float) i;
        const float xm1 = tap (i - 1 < 1 ? 1 : i - 1), x0 = tap (i), x1 = tap (i + 1), x2 = tap (i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
private:
    std::vector<float> buf;
    int mask = 0, w = 0;
};

/** Schroeder all-pass diffuser on a delay line. */
struct Allpass
{
    DelayLine d;
    int len = 1;
    float g = 0.6f;
    void allocate (int maxLen) { d.allocate (maxLen + 64); }
    float process (float x)
    {
        const float del = d.tap (len);
        const float v = x + g * del;
        d.push (v);
        return del - g * v;
    }
    float processMod (float x, float delay)
    {
        const float del = d.read (delay);
        const float v = x + g * del;
        d.push (v);
        return del - g * v;
    }
};

/** Linear ramp for click-free gain changes. */
struct Smoothed
{
    float cur = 0.0f, target = 0.0f, step = 0.0f;
    int left = 0;
    void setNow (float v) { cur = target = v; left = 0; step = 0.0f; }
    void setTarget (float v, int samples)
    {
        if (left == 0 && std::abs (v - target) < 1.0e-9f && std::abs (cur - v) < 1.0e-9f) return;
        target = v;
        left = std::max (1, samples);
        step = (target - cur) / (float) left;
    }
    float next()
    {
        if (left > 0) { cur += step; if (--left == 0) cur = target; }
        return cur;
    }
};

/** Peak envelope follower (dB-domain attack / release). */
struct EnvFollower
{
    float att = 0.01f, rel = 0.001f, env = 0.0f;
    void set (float attackMs, float releaseMs, float sr)
    {
        att = 1.0f - std::exp (-1.0f / (attackMs * 0.001f * sr));
        rel = 1.0f - std::exp (-1.0f / (releaseMs * 0.001f * sr));
    }
    float process (float x)
    {
        const float a = std::abs (x);
        env += (a > env ? att : rel) * (a - env);
        return env;
    }
};
} // namespace sc::dsp
