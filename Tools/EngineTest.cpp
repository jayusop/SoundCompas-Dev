// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// Engine regression / quality test:  EngineTest [bank.sf2]
//  1. resampling quality: SoundCompas voice vs. the cubic-Hermite voice used by RSE-VST, same sample
//  2. GS / GM2 MIDI implementation checks
//  3. render sanity (NaN, level) of the built-in bank and, when given, a SoundFont + speed measurement
#include <juce_audio_formats/juce_audio_formats.h>
#include "Engine/BuiltinBank.h"
#include "Engine/Synth.h"

#include <chrono>
#include <cmath>
#include <cstdio>

using namespace sc;

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { std::printf ("  FAIL: %s (line %d)\n", #cond, __LINE__); ++failures; } } while (0)

// ---------------------------------------------------------------------------------------------------
static std::shared_ptr<SoundBank> makeSineBank (double fSrc, double rate)
{
    auto b = std::make_shared<SoundBank>();
    b->name = "sine";
    const int n = (int) rate / 10; // 0.1 s, fSrc multiple of 10 Hz -> integer number of cycles
    b->samples16.assign ((size_t) n * 3 + SoundBank::kGuard + 64, 0);
    for (int i = 0; i < n * 3; ++i)
        b->samples16[(size_t) i] = (int16_t) std::lround (0.5 * 32767.0 * std::sin (2.0 * M_PI * fSrc * i / rate));
    SoundBank::Sample s;
    s.start = 0; s.end = (uint32_t) n * 3; s.loopStart = (uint32_t) n; s.loopEnd = (uint32_t) n * 2; s.rate = (uint32_t) rate; s.root = 60;
    b->samples.push_back (s);
    SoundBank::Instrument ins;
    SoundBank::Zone iz; iz.set (G_SampleModes, 1); iz.set (G_ReleaseVolEnv, -2400); iz.link = 0; iz.set (G_SampleID, 0);
    ins.zones.push_back (iz);
    b->instruments.push_back (ins);
    SoundBank::Preset pr; pr.name = "Sine"; pr.bank = 0; pr.program = 0;
    SoundBank::Zone pz; pz.link = 0; pz.set (G_Instrument, 0);
    pr.zones.push_back (pz);
    b->presets.push_back (pr);
    b->buildIndex();
    return b;
}

/** Signal-to-(noise + aliasing) ratio of a sine of known frequency (least-squares fit). */
static double snrDb (const std::vector<float>& y, double f, double sr, int skip)
{
    double ss = 0, sc2 = 0, cc = 0, ys = 0, yc = 0, sum = 0, cnt = 0;
    for (size_t i = (size_t) skip; i < y.size(); ++i)
    {
        const double w = 2.0 * M_PI * f * (double) i / sr, s = std::sin (w), c = std::cos (w);
        ss += s * s; cc += c * c; sc2 += s * c; ys += y[i] * s; yc += y[i] * c; sum += y[i]; cnt += 1;
    }
    const double det = ss * cc - sc2 * sc2;
    const double a = (ys * cc - yc * sc2) / det, b = (yc * ss - ys * sc2) / det, dc = sum / cnt;
    double sig = 0, err = 0;
    for (size_t i = (size_t) skip; i < y.size(); ++i)
    {
        const double w = 2.0 * M_PI * f * (double) i / sr;
        const double fit = a * std::sin (w) + b * std::cos (w) + dc;
        sig += fit * fit; err += (y[i] - fit) * (y[i] - fit);
    }
    return 10.0 * std::log10 (sig / std::max (err, 1e-30));
}

/** The RSE-VST SF2 voice interpolator (cubic Hermite), reproduced for the comparison. */
static std::vector<float> renderHermite (const SoundBank& b, double inc, int frames)
{
    std::vector<float> out ((size_t) frames);
    const auto& s = b.samples[0];
    const int16_t* d = b.data16();
    double pos = s.start;
    for (int k = 0; k < frames; ++k)
    {
        const uint32_t i = (uint32_t) pos;
        const float f = (float) (pos - (double) i);
        const float xm1 = d[i > 0 ? i - 1 : 0] / 32768.0f, x0 = d[i] / 32768.0f, x1 = d[i + 1] / 32768.0f, x2 = d[i + 2] / 32768.0f;
        const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        out[(size_t) k] = ((c3 * f + c2) * f + c1) * f + x0;
        pos += inc;
        while (pos >= (double) s.loopEnd) pos -= (double) (s.loopEnd - s.loopStart);
    }
    return out;
}

static std::vector<float> renderSynthNote (Synth& syn, int key, int frames)
{
    const uint8_t rev[3] = { 0xB0, 91, 0 }, on[3] = { 0x90, (uint8_t) key, 100 };
    syn.midi (rev, 3, 0);
    syn.midi (on, 3, 0);
    std::vector<float> L ((size_t) frames), R ((size_t) frames);
    syn.render (L.data(), R.data(), frames);
    const uint8_t off[3] = { 0x80, (uint8_t) key, 0 };
    syn.midi (off, 3, 0);
    std::vector<float> tail (48000), tr (48000);
    syn.render (tail.data(), tr.data(), 48000);
    return L;
}

static void resamplingTest()
{
    std::printf ("== 1. Resampling quality (sine sample, 44.1 kHz source -> 48 kHz output) ==\n");
    std::printf ("  %-26s %10s %14s %14s %9s\n", "case", "out freq", "RSE (Hermite)", "SoundCompas", "gain");
    const double sr = 48000.0;
    struct Case { double fSrc; int key; };
    const Case cases[] = { { 1000, 60 }, { 5000, 60 }, { 8000, 60 }, { 12000, 60 }, { 5000, 67 }, { 8000, 67 }, { 3000, 79 }, { 6000, 72 } };
    double worstGain = 1e9;
    for (const auto& c : cases)
    {
        auto bank = makeSineBank (c.fSrc, 44100.0);
        Synth syn;
        syn.prepare (sr, 512);
        syn.setRealism (0); // the plain sampler model, measured against RSE
        syn.setBank (bank.get());
        const int frames = 48000;
        const auto ours = renderSynthNote (syn, c.key, frames);
        const double inc = std::pow (2.0, (c.key - 60) / 12.0) * 44100.0 / sr;
        const auto herm = renderHermite (*bank, inc, frames);
        const double fOut = c.fSrc * std::pow (2.0, (c.key - 60) / 12.0);
        const double a = snrDb (herm, fOut, sr, 2400), b = snrDb (ours, fOut, sr, 2400);
        char name[64];
        std::snprintf (name, sizeof (name), "%5.0f Hz, key %d (%+d st)", c.fSrc, c.key, c.key - 60);
        std::printf ("  %-26s %8.0f Hz %11.1f dB %11.1f dB %+7.1f dB\n", name, fOut, a, b, b - a);
        worstGain = std::min (worstGain, b - a);
    }
    std::printf ("  worst-case improvement over RSE: %+.1f dB\n", worstGain);
    CHECK (worstGain > 0.0);
}

// ---------------------------------------------------------------------------------------------------
static void send (Synth& s, std::vector<uint8_t> m, int port = 0) { s.midi (m.data(), (int) m.size(), port); }
static void send3 (Synth& s, int a, int b, int c, int port = 0) { const uint8_t m[3] = { (uint8_t) a, (uint8_t) b, (uint8_t) c }; s.midi (m, 3, port); }
static void send2 (Synth& s, int a, int b) { const uint8_t m[2] = { (uint8_t) a, (uint8_t) b }; s.midi (m, 2, 0); }

static void midiImplementationTest()
{
    std::printf ("== 2. GS / GM2 MIDI implementation ==\n");
    auto bank = makeBuiltinBank();
    Synth s;
    s.prepare (48000.0, 512);
    s.setBank (bank.get());

    send (s, msg::gsReset());
    CHECK (s.mode == SystemMode::GS);
    CHECK (s.parts[9].isDrum());
    CHECK (s.parts[0].cc[91] == 40);

    // GS part level (40 11 19) and pan for part 1, port A
    send (s, msg::gs (0x10, 0x401119, { 77 }));
    CHECK (s.parts[0].cc[7] == 77);
    // port B part 3 via 50 13 1C
    send (s, msg::gs (0x10, 0x50131C, { 20 }));
    CHECK (s.parts[16 + 2].cc[10] == 20);
    // port C/D via device 11H
    send (s, msg::gsPart (2 * 16 + 4, 0x19, { 33 }));
    CHECK (s.parts[32 + 4].cc[7] == 33);
    send (s, msg::gsPart (3 * 16 + 9, 0x19, { 44 }));
    CHECK (s.parts[48 + 9].cc[7] == 44);
    // part 10 is block 0
    send (s, msg::gs (0x10, 0x401022, { 99 }));
    CHECK (s.parts[9].cc[91] == 99);
    // bad checksum is rejected
    auto bad = msg::gs (0x10, 0x401119, { 10 });
    bad[bad.size() - 2] ^= 1;
    send (s, bad);
    CHECK (s.parts[0].cc[7] == 77);

    // use for rhythm: part 2 becomes a drum part
    send (s, msg::gs (0x10, 0x401215, { 1 }));
    CHECK (s.parts[1].drumMap == 1);

    // RPN 0: pitch bend range 12
    send3 (s, 0xB0, 101, 0); send3 (s, 0xB0, 100, 0); send3 (s, 0xB0, 6, 12);
    CHECK ((int) s.parts[0].ctrl[CS_BEND].pitchSemis == 12);
    // RPN 2: coarse tune -3
    send3 (s, 0xB0, 101, 0); send3 (s, 0xB0, 100, 2); send3 (s, 0xB0, 6, 61);
    CHECK (s.parts[0].coarseTune == -3);
    // NRPN TVF cutoff 01 20
    send3 (s, 0xB0, 99, 1); send3 (s, 0xB0, 98, 0x20); send3 (s, 0xB0, 6, 30);
    CHECK (s.parts[0].tvfCutoff() == 30);
    // drum NRPN level for note 38 on part 10
    send3 (s, 0xB9, 99, 0x1A); send3 (s, 0xB9, 98, 38); send3 (s, 0xB9, 6, 50);
    CHECK (s.drumMaps[0].note[38].level == 50);

    // bank select + program change: variation fallback to the capital tone
    send3 (s, 0xB2, 0, 8); send2 (s, 0xC2, 25);
    CHECK (s.parts[2].program == 25 && s.parts[2].bankMSB == 8 && s.parts[2].preset != nullptr && s.parts[2].toneFallback);

    // reverb macro + chorus level
    send (s, msg::gs (0x10, 0x400130, { 1 }));
    CHECK (s.reverbP.macro == 1 && s.reverbP.time == 56);
    send (s, msg::gs (0x10, 0x40013A, { 100 }));
    CHECK (s.chorusP.level == 100);
    // insertion EFX type + part assign
    send (s, msg::gs (0x10, 0x400300, { 0x01, 0x10 }));
    CHECK (s.efx.params().type == 0x0110);
    send (s, msg::gsPart4x (0, 0x22, 1));
    CHECK (s.parts[0].efx);

    // master volume (universal)
    send (s, { 0xF0, 0x7F, 0x7F, 0x04, 0x01, 0x00, 0x40, 0xF7 });
    CHECK (s.masterVolume >= 63 && s.masterVolume <= 64);

    // GM2 on: bank 120 = rhythm
    send (s, msg::gm2On());
    CHECK (s.mode == SystemMode::GM2);
    send3 (s, 0xB3, 0, 120); send2 (s, 0xC3, 0);
    CHECK (s.parts[3].isDrum());

    // SC display text + dot bitmap
    std::vector<uint8_t> txt { 0xF0, 0x41, 0x10, 0x45, 0x12, 0x10, 0x00, 0x00 };
    for (char c : std::string ("HELLO SC")) txt.push_back ((uint8_t) c);
    int sum = 0; for (size_t i = 5; i < txt.size(); ++i) sum += txt[i];
    txt.push_back ((uint8_t) ((128 - (sum & 127)) & 127)); txt.push_back (0xF7);
    send (s, txt);
    CHECK (std::string (s.displayText) == "HELLO SC");
    std::vector<uint8_t> dot { 0xF0, 0x41, 0x10, 0x45, 0x12, 0x10, 0x01, 0x00 };
    for (int i = 0; i < 64; ++i) dot.push_back (i == 0 ? 0x10 : 0x00); // row 0, column 0
    sum = 0; for (size_t i = 5; i < dot.size(); ++i) sum += dot[i];
    dot.push_back ((uint8_t) ((128 - (sum & 127)) & 127)); dot.push_back (0xF7);
    send (s, dot);
    CHECK (s.dotBitmap[0][0] == 1 && s.dotBitmap[0][1] == 0);

    // multi-part layering: two parts on the same channel both sound
    send (s, msg::gsReset());
    send (s, msg::gsPart (1, 0x02, { 0 })); // part 2 receives channel 1 as well
    send3 (s, 0x90, 60, 100);
    float L[256], R[256];
    s.render (L, R, 256);
    CHECK (s.activeVoices() >= 2);
    std::printf ("  checks done\n");
}

// ---------------------------------------------------------------------------------------------------
static void renderSanity (const SoundBank& bank, const char* label, bool timing)
{
    std::printf ("== 3. Render sanity: %s ==\n", label);
    Synth s;
    s.prepare (48000.0, 512);
    s.setBank (&bank);
    send (s, msg::gsReset());
    const int block = 512, seconds = 24;
    std::vector<float> L (block), R (block);
    double peak = 0, rms = 0;
    long frames = 0;
    bool nan = false;
    const auto t0 = std::chrono::steady_clock::now();
    int maxVoices = 0;
    for (int b = 0; b < seconds * 48000 / block; ++b)
    {
        const int t = b * block / 4800; // every 0.1 s
        if (b % 9 == 0)
        {
            // 15 melodic parts: one program per GM family, 4-note chords; drums on part 10
            for (int ch = 0; ch < 16; ++ch)
            {
                if (ch == 9) { for (int k : { 36, 38, 42, 46, 49 }) send3 (s, 0x99, k, 90 + (t % 30)); continue; }
                const int prog = ((t / 3) * 8 + ch * 8) % 128;
                const uint8_t pc[2] = { (uint8_t) (0xC0 | ch), (uint8_t) prog };
                s.midi (pc, 2, 0);
                for (int k = 0; k < 4; ++k) send3 (s, 0x90 | ch, 48 + ch % 3 * 5 + k * 4 + (t % 5), 70 + k * 10);
            }
        }
        if (b % 9 == 6) for (int ch = 0; ch < 16; ++ch) send3 (s, 0xB0 | ch, 123, 0);
        if (b % 37 == 0) for (int ch = 0; ch < 16; ++ch) send3 (s, 0xE0 | ch, 0, (uint8_t) (64 + (b % 3) * 10));
        s.render (L.data(), R.data(), block);
        maxVoices = std::max (maxVoices, s.activeVoices());
        for (int i = 0; i < block; ++i)
        {
            if (! std::isfinite (L[(size_t) i]) || ! std::isfinite (R[(size_t) i])) nan = true;
            peak = std::max (peak, (double) std::max (std::abs (L[(size_t) i]), std::abs (R[(size_t) i])));
            rms += (double) L[(size_t) i] * L[(size_t) i];
        }
        frames += block;
    }
    const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("  peak %.3f  rms %.1f dBFS  max voices %d  nan %s\n", peak, 10 * std::log10 (rms / (double) frames + 1e-20), maxVoices, nan ? "YES" : "no");
    if (timing) std::printf ("  render speed: %.1f x realtime (%.2f s for %d s of audio)\n", seconds / sec, sec, seconds);
    CHECK (! nan);
    CHECK (peak > 0.01 && peak <= 1.0);
}

// ---------------------------------------------------------------------------------------------------
static void reverbTest()
{
    std::printf ("== 4. GS reverb impulse responses ==\n");
    const float sr = 48000.0f;
    for (int type = 0; type < 8; ++type)
    {
        GSReverb rv;
        rv.prepare (sr);
        rv.setParams (GSReverb::macro (type));
        const int n = (int) (sr * 6);
        std::vector<float> in ((size_t) n, 0.0f), L ((size_t) n, 0.0f), R ((size_t) n, 0.0f);
        in[0] = 1.0f;
        for (int off = 0; off < n; off += 256) rv.process (in.data() + off, L.data() + off, R.data() + off, std::min (256, n - off));
        double e = 0, el = 0, er = 0, lr = 0;
        std::vector<double> edc ((size_t) n);
        for (int i = n - 1; i >= 0; --i) { e += (double) L[(size_t) i] * L[(size_t) i] + (double) R[(size_t) i] * R[(size_t) i]; edc[(size_t) i] = e; }
        for (int i = 0; i < n; ++i) { el += (double) L[(size_t) i] * L[(size_t) i]; er += (double) R[(size_t) i] * R[(size_t) i]; lr += (double) L[(size_t) i] * R[(size_t) i]; }
        // RT60 from the -5 .. -25 dB slope of the energy decay curve
        int i5 = -1, i25 = -1;
        for (int i = 0; i < n; ++i)
        {
            const double db = 10.0 * std::log10 (edc[(size_t) i] / edc[0] + 1e-30);
            if (i5 < 0 && db < -5.0) i5 = i;
            if (i25 < 0 && db < -25.0) { i25 = i; break; }
        }
        const double rt60 = (i5 >= 0 && i25 > i5) ? 3.0 * (i25 - i5) / sr : -1.0;
        std::printf ("  %-14s RT60 %5.2f s   wet energy %+5.1f dB   L/R correlation %+.2f\n", reverbTypeName (type), rt60,
                     10.0 * std::log10 (e + 1e-30), lr / std::sqrt (el * er + 1e-30));
        if (type < 6) CHECK (std::abs (lr / std::sqrt (el * er + 1e-30)) < 0.5);
    }
}

static void clickTest()
{
    std::printf ("== 5. Click / zipper test (sudden controller changes, voice stealing) ==\n");
    const double sr = 48000.0, f = 440.0;
    auto bank = makeSineBank (440.0, 44100.0);
    Synth s;
    s.prepare (sr, 512);
    s.setBank (bank.get());
    s.setRealism (0);
    s.setPolyphony (16);
    send3 (s, 0xB0, 91, 0);
    send3 (s, 0xB0, 93, 0);
    std::vector<float> out;
    float L[64], R[64];
    auto run = [&] (int blocks) { for (int b = 0; b < blocks; ++b) { s.render (L, R, 64); for (int i = 0; i < 64; ++i) out.push_back (L[i]); } };
    send3 (s, 0x90, 60, 100); run (200);
    send3 (s, 0xB0, 7, 20); run (100);         // volume jump
    send3 (s, 0xB0, 7, 127); run (100);
    send3 (s, 0xB0, 10, 0); run (100);         // pan jump
    send3 (s, 0xB0, 10, 127); run (100);
    send3 (s, 0xB0, 11, 30); run (100);        // expression jump
    send3 (s, 0xB0, 11, 127); run (100);
    send3 (s, 0xE0, 0, 127); run (100);        // full bend jump
    send3 (s, 0xE0, 0, 64); run (100);
    for (int k = 0; k < 40; ++k) { send3 (s, 0x90, 48 + (k % 24), 90); run (6); } // steals
    send3 (s, 0xB0, 123, 0); run (400);
    // max second difference vs. the largest plausible one for the loudest sine (x 2^(24/12) for the bend / transposed notes)
    double peak = 0, d2max = 0;
    for (size_t i = 2; i < out.size(); ++i)
    {
        peak = std::max (peak, (double) std::abs (out[i]));
        d2max = std::max (d2max, (double) std::abs (out[i] - 2 * out[i - 1] + out[i - 2]));
    }
    const double w = 2.0 * M_PI * f * 4.0 / sr; // highest frequency reached (2 octaves up via bend + key range)
    const double ratio = d2max / (peak * w * w);
    std::printf ("  peak %.3f, max |2nd difference| = %.2f x the smooth-signal bound (<= 1 means no click)\n", peak, ratio);
    CHECK (ratio <= 1.0);
}

// ---------------------------------------------------------------------------------------------------
static double toneCents (const std::vector<float>& y, double f, double sr, int skip, int len)
{
    // finds the frequency of a pure tone to ~0.05 cent (DFT peak search around f)
    double best = 0, bestC = 0;
    for (double c = -12.0; c <= 12.0; c += 0.05)
    {
        const double w = 2.0 * M_PI * f * std::pow (2.0, c / 1200.0) / sr;
        double re = 0, im = 0;
        for (int i = 0; i < len; ++i)
        {
            const double win = 0.5 - 0.5 * std::cos (2.0 * M_PI * i / len);
            re += y[(size_t) (skip + i)] * win * std::cos (w * i); im += y[(size_t) (skip + i)] * win * std::sin (w * i);
        }
        if (re * re + im * im > best) { best = re * re + im * im; bestC = c; }
    }
    return bestC;
}

static double rmsDb (const std::vector<float>& y, size_t a, size_t b)
{
    double e = 0;
    for (size_t i = a; i < b; ++i) e += (double) y[i] * y[i];
    return 10.0 * std::log10 (e / (double) (b - a) + 1e-30);
}

static void realismTest()
{
    std::printf ("== 6. Realism (humanize, velocity brightness, damper resonance) ==\n");
    const double sr = 48000.0;

    // a) humanize: repeated notes are a little different, but stay within a few cents
    {
        auto bank = makeSineBank (1000.0, 44100.0);
        Synth s;
        s.prepare (sr, 512);
        s.setBank (bank.get());
        s.setRealism (2);
        double lo = 1e9, hi = -1e9;
        for (int k = 0; k < 8; ++k)
        {
            const auto y = renderSynthNote (s, 60, 24000);
            const double c = toneCents (y, 1000.0, sr, 2400, 16384);
            lo = std::min (lo, c); hi = std::max (hi, c);
        }
        std::printf ("  humanize: 8 repeated notes span %.2f cents (%+.2f .. %+.2f)\n", hi - lo, lo, hi);
        CHECK (hi - lo > 0.2 && hi - lo < 3.0 && std::abs (lo) < 2.0 && std::abs (hi) < 2.0);
        s.setRealism (0);
        lo = 1e9; hi = -1e9;
        for (int k = 0; k < 4; ++k)
        {
            const auto y = renderSynthNote (s, 60, 24000);
            const double c = toneCents (y, 1000.0, sr, 2400, 16384);
            lo = std::min (lo, c); hi = std::max (hi, c);
        }
        std::printf ("  realism OFF: repeated notes span %.2f cents\n", hi - lo);
        CHECK (hi - lo < 0.06);
    }

    // b) velocity brightness: an 8 kHz partial of a soft note is damped, a hard note stays open
    {
        auto bank = makeSineBank (8000.0, 44100.0);
        auto level = [&] (int realism, int vel)
        {
            Synth s;
            s.prepare (sr, 512);
            s.setBank (bank.get());
            s.setRealism (realism);
            send3 (s, 0xB0, 91, 0); send3 (s, 0xB0, 93, 0);
            send3 (s, 0x90, 60, vel);
            std::vector<float> L (24000), R (24000);
            s.render (L.data(), R.data(), 24000);
            return rmsDb (L, 4800, 24000);
        };
        const double soft = level (2, 30) - level (0, 30), hard = level (2, 127) - level (0, 127);
        std::printf ("  velocity brightness at 8 kHz: vel 30 %+.1f dB, vel 127 %+.1f dB (vs realism OFF)\n", soft, hard);
        CHECK (soft < -3.0 && std::abs (hard) < 1.0);
    }

    // c) damper resonance: a piano-like tone, pedal down vs up
    {
        DamperResonance res;
        res.prepare ((float) sr);
        bool keys[128] {};
        auto run = [&] (float pedal, double& during, double& tail)
        {
            res.reset();
            const int n = (int) sr * 3;
            std::vector<float> in ((size_t) n, 0.0f), L ((size_t) n, 0.0f), R ((size_t) n, 0.0f);
            for (int i = 0; i < (int) sr; ++i) // C major triad, 1 s, decaying harmonics
                for (double f0 : { 261.63, 329.63, 392.0 })
                    for (int h = 1; h <= 8; ++h)
                        in[(size_t) i] += (float) (0.08 / h * std::exp (-i / sr * (1.5 + h)) * std::sin (2 * M_PI * f0 * h * i / sr));
            for (int off = 0; off < n; off += 32) res.process (in.data() + off, L.data() + off, R.data() + off, 32, pedal, keys, 1.0f);
            during = rmsDb (L, 4800, (size_t) sr) - rmsDb (in, 4800, (size_t) sr);
            tail = rmsDb (L, (size_t) (sr * 1.3), (size_t) (sr * 2.0)) - rmsDb (in, 4800, (size_t) sr);
        };
        double dDown, tDown, dUp, tUp;
        run (1.0f, dDown, tDown);
        run (0.0f, dUp, tUp);
        std::printf ("  damper resonance, pedal down: %+.1f dB during, tail %+.1f dB; pedal up: %+.1f dB, tail %+.1f dB\n", dDown, tDown, dUp, tUp);
        CHECK (dDown > -32.0 && dDown < -12.0);   // audible bloom, well below the direct sound
        CHECK (tDown > tUp + 20.0);               // the dampers stop the strings
    }

    // d) the full engine with realism on: piano, pedal, chords - finite, no runaway
    {
        auto builtin = makeBuiltinBank();
        Synth s;
        s.prepare (sr, 512);
        s.setBank (builtin.get());
        s.setRealism (3);
        send3 (s, 0xB0, 64, 127);
        std::vector<float> L (512), R (512);
        double peak = 0;
        bool nan = false;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < 940; ++b) // 10 s
        {
            if (b % 47 == 0) for (int k : { 36, 48, 55, 60, 64, 67, 72 }) send3 (s, 0x90, k + (b / 47) % 5, 60 + (b % 60));
            if (b % 47 == 30) for (int k = 30; k < 90; ++k) send3 (s, 0x80, k, 0);
            if (b == 600) send3 (s, 0xB0, 64, 0);
            s.render (L.data(), R.data(), 512);
            for (int i = 0; i < 512; ++i)
            {
                if (! std::isfinite (L[(size_t) i]) || ! std::isfinite (R[(size_t) i])) nan = true;
                peak = std::max (peak, (double) std::abs (L[(size_t) i]));
            }
        }
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("  piano + pedal, realism RICH: peak %.3f, nan %s, %.0f x realtime\n", peak, nan ? "YES" : "no", 10.0 / sec);
        CHECK (! nan && peak < 1.0);
    }
}

static void overlayTest()
{
    std::printf ("== 7. Overlay banks ==\n");
    auto base = makeBuiltinBank();
    auto ov = makeSineBank (1000.0, 44100.0);
    const auto* before = base->find (0, 0);
    const size_t presets = base->presets.size(), frames = base->numSampleFrames();
    const int taken = base->addOverlay (*ov);
    const auto* after = base->find (0, 0);
    std::printf ("  overlay took %d preset(s); program 0 '%s' -> '%s', other programs kept: %s\n", taken,
                 before ? "built-in" : "-", after ? after->name.c_str() : "-", base->find (0, 40) ? "yes" : "NO");
    CHECK (taken == 1 && after != nullptr && base->presets.size() == presets && base->find (0, 40) != nullptr);
    CHECK (base->numSampleFrames() == frames + ov->numSampleFrames());
    // the overlay's program 0 now plays the 1 kHz sine
    Synth s;
    s.prepare (48000.0, 512);
    s.setRealism (0);
    s.setBank (base.get());
    const auto y = renderSynthNote (s, 60, 24000);
    CHECK (std::abs (toneCents (y, 1000.0, 48000.0, 2400, 16384)) < 0.1);
}

int main (int argc, char** argv)
{
    resamplingTest();
    midiImplementationTest();
    reverbTest();
    clickTest();
    realismTest();
    overlayTest();
    auto builtin = makeBuiltinBank();
    std::printf ("built-in bank: %zu presets, %zu samples\n", builtin->presets.size(), builtin->samples.size());
    renderSanity (*builtin, "built-in bank", true);
    if (argc > 1)
    {
        juce::String err;
        const auto t0 = std::chrono::steady_clock::now();
        auto sf = SoundBank::loadSF2 (juce::File (juce::String::fromUTF8 (argv[1])), err);
        if (! sf) { std::printf ("load failed: %s\n", err.toRawUTF8()); return 1; }
        std::printf ("loaded '%s': %zu presets, %zu instruments, %zu samples, %s, %.2f s\n", sf->name.c_str(), sf->presets.size(),
                     sf->instruments.size(), sf->samples.size(), sf->data24() ? "24-bit" : "16-bit",
                     std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        renderSanity (*sf, sf->name.c_str(), true);
    }
    std::printf (failures == 0 ? "ALL TESTS PASSED\n" : "%d FAILURE(S)\n", failures);
    return failures == 0 ? 0 : 1;
}
