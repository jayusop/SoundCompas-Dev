// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "Synth.h"

#include <cstdio>
#include <cstring>
#if defined(_MSC_VER)
 #include <intrin.h>
#endif

namespace sc
{
namespace
{
constexpr float kOutputTrim = 0.85f; // -1.4 dB: headroom for many loud parts; the look-ahead limiter catches the rest

inline int lowestBit (uint64_t m)
{
#if defined(_MSC_VER)
    unsigned long i = 0;
    _BitScanForward64 (&i, m);
    return (int) i;
#else
    return __builtin_ctzll (m);
#endif
}

float portamentoSeconds (int v)
{
    if (v <= 0) return 0.0f;
    const float x = (float) v / 127.0f;
    return 0.004f + x * x * x * 6.0f + x * 0.2f; // ~ 4 ms .. 6 s, Sound Canvas-like curve
}
} // namespace

const char* Synth::modeName (SystemMode m)
{
    switch (m)
    {
        case SystemMode::GM: return "GM";
        case SystemMode::GM2: return "GM2";
        case SystemMode::GS: return "GS";
        default: return "GS";
    }
}

Synth::Synth()
{
    voices.resize ((size_t) (kMaxPolyphony + kExtraVoices));
    for (int i = 0; i < kNumParts; ++i) parts[i].reset (i, SystemMode::GS);
    reverbP = GSReverb::macro (4);
    chorusP = GSChorus::macro (2);
    delayP = GSDelay::macro (0);
    rebuildRouting();
}

void Synth::prepare (double sr, int maxBlockSize)
{
    sampleRate = sr;
    maxBlock = std::max (32, maxBlockSize);
    (void) SincTable::get();
    reverb.prepare ((float) sr);
    chorus.prepare ((float) sr);
    delay.prepare ((float) sr);
    eq.prepare ((float) sr);
    efx.prepare ((float) sr, kBlock);
    limiter.prepare ((float) sr);
    resonance.prepare ((float) sr);
    applyEffectParams();
    masterGain.setNow (kOutputTrim * std::pow ((float) masterVolume / 127.0f, 2.0f));
    for (auto& v : voices) v.state = Voice::State::Off;
}

void Synth::setBank (const SoundBank* b)
{
    for (auto& v : voices) v.state = Voice::State::Off;
    sf = b;
    refreshTones();
}

const char* Synth::realismName (int level)
{
    static const char* n[] = { "OFF", "LIGHT", "NORMAL", "RICH" };
    return n[std::clamp (level, 0, 3)];
}

namespace
{
inline float realismDepth (int level) { static const float d[] = { 0.0f, 0.5f, 1.0f, 1.5f }; return d[std::clamp (level, 0, 3)]; }
/** Acoustic piano programs (they have dampers and a soundboard). */
inline bool hasDamperResonance (const Part& p) { return ! p.isDrum() && p.program <= 3; }
}

void Synth::refreshTones() { for (auto& p : parts) applyTone (p); }

int Synth::activeVoices() const
{
    int n = 0;
    for (const auto& v : voices) if (v.active() && v.state != Voice::State::Dying) ++n;
    return n;
}

void Synth::setEvent (const char* text)
{
    std::snprintf (eventText, sizeof (eventText), "%s", text);
    eventStamp = sampleClock + 1;
}

void Synth::rebuildRouting()
{
    std::memset (routing, 0, sizeof (routing));
    for (const auto& p : parts)
        if (p.rxChannel >= 0 && p.rxChannel < 16) routing[p.port()][p.rxChannel] |= (1ull << p.index);
}

void Synth::systemReset (SystemMode m)
{
    allSoundOff();
    for (auto& v : voices) v.state = Voice::State::Off;
    mode = m;
    for (int i = 0; i < kNumParts; ++i) parts[i].reset (i, m);
    drumMaps[0].reset(); drumMaps[1].reset();
    masterVolume = 127; masterTuneCents = 0; masterKeyShift = 0; masterPan = 64;
    reverbP = GSReverb::macro (4);
    chorusP = GSChorus::macro (2);
    delayP = GSDelay::macro (0);
    eqP = EqParams();
    efx.setType (0x0000);
    applyEffectParams();
    reverb.clear(); chorus.clear(); delay.clear(); eq.clear(); efx.reset();
    rebuildRouting();
    refreshTones();
    setEvent (m == SystemMode::GS ? "GS RESET" : (m == SystemMode::GM2 ? "GM2 SYSTEM ON" : "GM SYSTEM ON"));
}

void Synth::allSoundOff()
{
    for (auto& v : voices) if (v.active()) v.kill ((float) sampleRate);
    resonance.reset();
}

void Synth::applyEffectParams()
{
    reverb.setParams (reverbP);
    chorus.setParams (chorusP);
    delay.setParams (delayP);
    eq.setParams (eqP);
}

void Synth::setPartMute (int part, bool m)
{
    if (part < 0 || part >= kNumParts) return;
    parts[part].mute = m;
    if (m) releasePart (parts[part], true);
}

void Synth::setPartTone (int part, int msb, int lsb, int program)
{
    if (part < 0 || part >= kNumParts) return;
    auto& p = parts[part];
    p.bankMSB = p.ccBankMSB = std::clamp (msb, 0, 127);
    p.bankLSB = p.ccBankLSB = std::clamp (lsb, 0, 127);
    p.program = std::clamp (program, 0, 127);
    applyTone (p);
}

// ---------------------------------------------------------------------------------------------------
//  Tone selection
// ---------------------------------------------------------------------------------------------------
const SoundBank::Preset* Synth::resolveTone (int msb, int program, bool drum, bool& fallback) const
{
    fallback = false;
    if (! sf) return nullptr;
    if (drum)
    {
        if (auto* p = sf->find (128, program)) return p;
        fallback = true;
        if (auto* p = sf->find (128, program & ~7)) return p;
        if (auto* p = sf->find (128, 0)) return p;
        for (const auto& p : sf->presets) if (p.bank == 128) return &p;
        return sf->find (0, 0);
    }
    if (auto* p = sf->find (msb, program)) return p;
    fallback = true;
    // GS variation fallback: sub-capital (multiple of 8), then the capital tone
    if (msb > 0 && (msb & ~7) != msb) if (auto* p = sf->find (msb & ~7, program)) return p;
    if (auto* p = sf->find (0, program)) return p;
    for (const auto& p : sf->presets) if (p.program == program && p.bank < 128) return &p;
    if (auto* p = sf->find (0, 0)) return p;
    return sf->presets.empty() ? nullptr : &sf->presets.front();
}

void Synth::applyTone (Part& p)
{
    bool fb = false;
    int msb = p.bankMSB;
    if (mode == SystemMode::GM) msb = 0;
    if (mode == SystemMode::GM2) msb = (p.bankMSB == 121) ? p.bankLSB : 0;
    p.preset = resolveTone (msb, p.program, p.isDrum(), fb);
    p.toneFallback = fb;
    if (p.preset) std::snprintf (p.toneName, sizeof (p.toneName), "%s", p.preset->name.c_str());
    else std::snprintf (p.toneName, sizeof (p.toneName), "%s", "--- no bank ---");
}

void Synth::programChange (Part& p, int program)
{
    if (! p.rx[RX_ProgramChange]) return;
    p.program = program & 127;
    if (mode == SystemMode::GM2)
    {
        // GM2: bank MSB 120 = rhythm, 121 = melodic (LSB = variation)
        if (p.ccBankMSB == 120) p.drumMap = 1;
        else if (p.ccBankMSB == 121) p.drumMap = 0;
    }
    p.bankMSB = p.ccBankMSB;
    p.bankLSB = p.ccBankLSB;
    applyTone (p);
}

// ---------------------------------------------------------------------------------------------------
//  MIDI
// ---------------------------------------------------------------------------------------------------
void Synth::midi (const uint8_t* d, int size, int port)
{
    if (size <= 0) return;
    port = std::clamp (port, 0, kNumPorts - 1);
    const uint8_t status = d[0];
    if (status == 0xF0) { sysEx (d, size, port); return; }
    if (status < 0x80 || status >= 0xF0) return; // realtime / common: ignored
    ++portActivity[port];
    const int ch = status & 15;
    const uint8_t d1 = size > 1 ? (uint8_t) (d[1] & 0x7F) : 0, d2 = size > 2 ? (uint8_t) (d[2] & 0x7F) : 0;
    uint64_t mask = routing[port][ch];
    while (mask)
    {
        const int idx = lowestBit (mask);
        mask &= mask - 1;
        channelMessage (parts[idx], status & 0xF0, d1, d2);
    }
}

void Synth::channelMessage (Part& p, uint8_t st, uint8_t d1, uint8_t d2)
{
    switch (st)
    {
        case 0x80: noteOff (p, d1); break;
        case 0x90: if (d2 == 0) noteOff (p, d1); else noteOn (p, d1, d2); break;
        case 0xA0: if (p.rx[RX_PolyPressure]) p.polyPressure[d1] = d2; break;
        case 0xB0: if (p.rx[RX_ControlChange]) controlChange (p, d1, d2); break;
        case 0xC0: programChange (p, d1); break;
        case 0xD0: if (p.rx[RX_ChPressure]) p.chanPressure = d1; break;
        case 0xE0: if (p.rx[RX_PitchBend]) p.pitchBend = (int) ((d2 << 7) | d1) - 8192; break;
        default: break;
    }
}

Voice* Synth::allocateVoice()
{
    int playing = 0;
    Voice* freeV = nullptr;
    for (auto& v : voices)
    {
        if (! v.active()) { if (! freeV) freeV = &v; }
        else if (v.state != Voice::State::Dying) ++playing;
    }
    if (playing >= polyphony)
    {
        // steal: released voices first, then the quietest / oldest; rhythm part 10 is protected a little
        Voice* victim = nullptr;
        float best = 1.0e30f;
        uint64_t minAge = ~0ull, maxAge = 0;
        for (auto& v : voices) if (v.active() && v.state != Voice::State::Dying) { minAge = std::min (minAge, v.age); maxAge = std::max (maxAge, v.age); }
        const float span = (float) std::max<uint64_t> (1, maxAge - minAge);
        for (auto& v : voices)
        {
            if (! v.active() || v.state == Voice::State::Dying) continue;
            float score = (v.releasing() ? 0.0f : 1000.0f) + v.loudness() * 100.0f + (float) (v.age - minAge) / span * 60.0f;
            if (v.part && v.part->isDrum()) score += 40.0f;
            if (score < best) { best = score; victim = &v; }
        }
        if (victim) victim->kill ((float) sampleRate);
    }
    if (freeV) return freeV;
    // every slot is busy (many fading voices): reuse the most faded one
    Voice* v0 = &voices[0];
    for (auto& v : voices) if (v.state == Voice::State::Dying && v.loudness() < v0->loudness()) v0 = &v;
    return v0;
}

void Synth::noteOn (Part& p, int key, int vel)
{
    if (! p.rx[RX_NoteMessage] || p.mute) return;
    if (key < p.keyLo || key > p.keyHi) return;
    p.keyDown[key] = 1;

    // GS velocity sense depth / offset
    int v = (vel * p.velDepth) / 64 + (p.velOffset - 64);
    v = std::clamp (v, 1, 127);

    partMeter[p.index] = std::max (partMeter[p.index], (float) v / 127.0f * (float) p.cc[7] / 127.0f * (float) p.cc[11] / 127.0f);
    if (! sf || ! p.preset) return;

    NoteStart ns;
    ns.bank = sf;
    ns.part = &p;
    ns.key = key;
    ns.noteKey = key;
    ns.vel = v;
    ns.outRate = (float) sampleRate;
    ns.drum = p.isDrum();

    if (ns.drum)
    {
        const DrumNote& dn = drumMaps[p.drumMap - 1].note[key];
        if (dn.rxNoteOn == 0) return;
        if (dn.pitch >= 0) ns.drumPitchSemis = (float) (dn.pitch - 64);
        if (dn.level >= 0) ns.drumLevel = std::pow ((float) dn.level / 127.0f, 2.0f);
        if (dn.pan >= 0) ns.drumPan = dn.pan == 0 ? rng.bipolar() * 500.0f : ((float) dn.pan - 64.0f) / 63.0f * 500.0f;
        if (dn.reverb >= 0) ns.drumRev = (float) dn.reverb / 127.0f;
        if (dn.chorus >= 0) ns.drumCho = (float) dn.chorus / 127.0f;
        if (dn.delay >= 0) ns.drumDly = (float) dn.delay / 127.0f;
    }
    else
    {
        // mono mode: one note at a time
        if (p.mono)
            for (auto& vc : voices) if (vc.active() && vc.part == &p && vc.state == Voice::State::On) vc.release();
        // re-striking a sounding key ends the previous one (limited multi assign)
        if (p.assignMode < 2)
            for (auto& vc : voices)
                if (vc.active() && vc.part == &p && vc.noteKey == key && vc.state == Voice::State::On) vc.release();
        // portamento
        int from = -1;
        if (p.cc[84] > 0 && p.cc[84] != key) { from = p.cc[84]; p.cc[84] = 0; }
        else if (p.cc[65] >= 64 && p.lastNote >= 0 && p.lastNote != key) from = p.lastNote;
        if (from >= 0)
        {
            ns.portaFromSemis = (float) (from - key);
            ns.portaTimeSec = portamentoSeconds (p.cc[5]);
        }
        p.lastNote = key;
    }

    // ---- realism: one draw per note (all layers of the note share it) ----
    if (const float depth = realismDepth (realism); depth > 0.0f)
    {
        const int prog = p.program;
        ns.seed = rng.next();
        if (ns.drum)
        {
            ns.humanCents = rng.bipolar() * 6.0f * depth;   // a stick never hits the same spot twice
            ns.humanDb = rng.bipolar() * 0.8f * depth;
            ns.velTimbre = std::min (1.0f, depth);
            ns.timbreRefHz = 220.0f;
        }
        else
        {
            const bool bowedOrBlown = (prog >= 40 && prog <= 54) || (prog >= 56 && prog <= 79) || prog == 109 || prog == 110 || prog == 111;
            ns.humanCents = rng.bipolar() * (bowedOrBlown ? 3.0f : 1.2f) * depth;
            ns.humanDb = rng.bipolar() * 0.5f * depth;
            ns.driftCents = bowedOrBlown ? 1.8f * depth : 0.0f;
            ns.velTimbre = prog >= 120 ? 0.0f : std::min (1.0f, depth);
        }
    }

    SoundBank::Region regions[32];
    const int n = sf->collect (*p.preset, key, v, regions, 32);
    if (n <= 0) return;

    // exclusive classes (hi-hat choke etc.) end earlier notes of the same part first
    for (int i = 0; i < n; ++i)
    {
        int ex = regions[i].gen[G_ExclusiveClass];
        if (ns.drum)
        {
            const DrumNote& dn = drumMaps[p.drumMap - 1].note[key];
            if (dn.group > 0) ex = 1000 + dn.group;
        }
        if (ex == 0) continue;
        for (auto& vc : voices)
            if (vc.active() && vc.part == &p && vc.exclusive == ex && vc.state != Voice::State::Dying) vc.kill ((float) sampleRate);
    }

    for (int i = 0; i < n; ++i)
    {
        Voice* vc = allocateVoice();
        ns.region = &regions[i];
        ns.age = ++ageCounter;
        // GS rhythm parts ignore note-off by default; looped drum samples still release so they cannot hang
        ns.ignoreNoteOff = false;
        if (ns.drum)
        {
            const DrumNote& dn = drumMaps[p.drumMap - 1].note[key];
            const bool looped = (regions[i].gen[G_SampleModes] & 1) != 0;
            ns.ignoreNoteOff = dn.rxNoteOff >= 0 ? dn.rxNoteOff == 0 : ! looped;
        }
        vc->start (ns);
        if (ns.drum)
        {
            const DrumNote& dn = drumMaps[p.drumMap - 1].note[key];
            if (dn.group > 0) vc->exclusive = 1000 + dn.group;
        }
        if (p.cc[66] >= 64 && p.sostenutoKeys[key]) vc->sostenutoHeld = true;
    }
}

void Synth::noteOff (Part& p, int key)
{
    if (! p.rx[RX_NoteMessage]) return;
    p.keyDown[key] = 0;
    const bool hold = p.cc[64] >= 64;
    for (auto& v : voices)
    {
        if (! v.active() || v.part != &p || v.noteKey != key || ! v.held) continue;
        v.held = false;
        if (v.ignoreNoteOff) continue;
        if (hold) { v.sustained = true; continue; }
        if (v.sostenutoHeld) continue;
        v.release();
    }
}

void Synth::releasePart (Part& p, bool kill)
{
    for (auto& v : voices)
        if (v.active() && v.part == &p) { if (kill) v.kill ((float) sampleRate); else { v.held = false; v.release(); } }
}

void Synth::resetControllers (Part& p)
{
    p.pitchBend = 0;
    p.chanPressure = 0;
    std::memset (p.polyPressure, 0, sizeof (p.polyPressure));
    p.cc[1] = 0; p.cc[11] = 127; p.cc[64] = 0; p.cc[65] = 0; p.cc[66] = 0; p.cc[67] = 0;
    p.rpnMSB = p.rpnLSB = p.nrpnMSB = p.nrpnLSB = 127;
    p.nrpnSelected = false;
    for (auto& v : voices)
        if (v.active() && v.part == &p && (v.sustained || v.sostenutoHeld) && ! v.held) { v.sustained = false; v.sostenutoHeld = false; v.release(); }
}

void Synth::controlChange (Part& p, int cc, int v)
{
    switch (cc)
    {
        case 0: if (mode != SystemMode::GM) p.ccBankMSB = v; return;
        case 32: if (mode != SystemMode::GM) p.ccBankLSB = v; return;
        case 1: if (! p.rx[RX_Modulation]) return; break;
        case 7: if (! p.rx[RX_Volume]) return; break;
        case 10: if (! p.rx[RX_Panpot]) return; break;
        case 11: if (! p.rx[RX_Expression]) return; break;
        case 6: if (p.rpnMSB != 127 || p.nrpnSelected) dataEntry (p, v, true); return;
        case 38: dataEntry (p, v, false); return;
        case 96: case 97: return;
        case 98: p.nrpnLSB = v; p.nrpnSelected = true; return;
        case 99: p.nrpnMSB = v; p.nrpnSelected = true; return;
        case 100: p.rpnLSB = v; p.nrpnSelected = false; return;
        case 101: p.rpnMSB = v; p.nrpnSelected = false; return;
        case 120: for (auto& vc : voices) if (vc.active() && vc.part == &p) vc.kill ((float) sampleRate); return;
        case 121: resetControllers (p); return;
        case 123: case 124: case 125:
            for (auto& vc : voices)
                if (vc.active() && vc.part == &p && vc.held && ! vc.ignoreNoteOff)
                { vc.held = false; if (p.cc[64] >= 64) vc.sustained = true; else vc.release(); }
            return;
        case 126: p.mono = true; releasePart (p, false); return;
        case 127: p.mono = false; releasePart (p, false); return;
        case 64:
            if (! p.rx[RX_Hold1]) return;
            p.cc[64] = (uint8_t) v;
            if (v < 64)
                for (auto& vc : voices)
                    if (vc.active() && vc.part == &p && vc.sustained && ! vc.held)
                    { vc.sustained = false; if (! vc.sostenutoHeld) vc.release(); }
            return;
        case 65: if (! p.rx[RX_Portamento]) return; break;
        case 66:
        {
            if (! p.rx[RX_Sostenuto]) return;
            const bool was = p.cc[66] >= 64, now = v >= 64;
            p.cc[66] = (uint8_t) v;
            if (now && ! was)
            {
                for (int k = 0; k < 128; ++k) p.sostenutoKeys[k] = p.keyDown[k] != 0;
                for (auto& vc : voices) if (vc.active() && vc.part == &p && vc.held) vc.sostenutoHeld = true;
            }
            else if (! now && was)
            {
                std::memset (p.sostenutoKeys, 0, sizeof (p.sostenutoKeys));
                for (auto& vc : voices)
                    if (vc.active() && vc.part == &p && vc.sostenutoHeld)
                    {
                        vc.sostenutoHeld = false;
                        if (! vc.held && ! vc.sustained) vc.release();
                    }
            }
            return;
        }
        case 67: if (! p.rx[RX_Soft]) return; break;
        default: break;
    }
    p.cc[cc] = (uint8_t) v;
}

void Synth::dataEntry (Part& p, int value, bool isMsb)
{
    if (p.nrpnSelected)
    {
        if (! p.rx[RX_NRPN] || mode == SystemMode::GM) return;
        if (! isMsb) return;
        const int m = p.nrpnMSB, l = p.nrpnLSB;
        if (m == 0x01)
        {
            switch (l)
            {
                case 0x08: p.cc[76] = (uint8_t) value; break;
                case 0x09: p.cc[77] = (uint8_t) value; break;
                case 0x0A: p.cc[78] = (uint8_t) value; break;
                case 0x20: p.cc[74] = (uint8_t) value; break;
                case 0x21: p.cc[71] = (uint8_t) value; break;
                case 0x63: p.cc[73] = (uint8_t) value; break;
                case 0x64: p.cc[75] = (uint8_t) value; break;
                case 0x66: p.cc[72] = (uint8_t) value; break;
                default: break;
            }
        }
        else if (p.isDrum() && l < 128)
        {
            DrumNote& dn = drumMaps[p.drumMap - 1].note[l];
            switch (m)
            {
                case 0x18: dn.pitch = (int8_t) value; break;
                case 0x1A: dn.level = (int8_t) value; break;
                case 0x1C: dn.pan = (int8_t) value; break;
                case 0x1D: dn.reverb = (int8_t) value; break;
                case 0x1E: dn.chorus = (int8_t) value; break;
                case 0x1F: dn.delay = (int8_t) value; break;
                default: break;
            }
        }
        return;
    }

    if (! p.rx[RX_RPN]) return;
    const int m = p.rpnMSB, l = p.rpnLSB;
    if (m != 0) return;
    switch (l)
    {
        case 0: // pitch bend sensitivity
            if (isMsb) { p.ctrl[CS_BEND].raw[0] = (uint8_t) (64 + std::clamp (value, 0, 24)); p.ctrl[CS_BEND].decode(); }
            else p.bendRangeCents = std::clamp (value, 0, 99);
            break;
        case 1: // fine tuning
        {
            if (isMsb) p.dataMsb = value;
            p.fineTuneCents = ((float) (p.dataMsb * 128 + (isMsb ? 0 : value)) - 8192.0f) / 8192.0f * 100.0f;
            break;
        }
        case 2: if (isMsb) p.coarseTune = std::clamp (value - 64, -24, 24); break;
        case 5: // GM2 modulation depth range
            if (isMsb) p.ctrl[CS_MOD].lfoPitchCents = (float) value * 100.0f;
            else p.ctrl[CS_MOD].lfoPitchCents = std::floor (p.ctrl[CS_MOD].lfoPitchCents / 100.0f) * 100.0f + (float) value * 100.0f / 128.0f;
            break;
        default: break;
    }
}

// ---------------------------------------------------------------------------------------------------
//  Rendering
// ---------------------------------------------------------------------------------------------------
void Synth::computeRT (const Part& p, PartRT& r) const
{
    const float mod = (float) p.cc[1] / 127.0f, caf = (float) p.chanPressure / 127.0f;
    const float c1 = (float) p.cc[std::clamp (p.cc1Number, 0, 127)] / 127.0f, c2 = (float) p.cc[std::clamp (p.cc2Number, 0, 127)] / 127.0f;
    const float bend = (float) p.pitchBend / 8192.0f;
    const CtrlDest* c = p.ctrl;

    const float bendRange = c[CS_BEND].pitchSemis + (float) p.bendRangeCents / 100.0f;
    float semis = bend * bendRange + mod * c[CS_MOD].pitchSemis + caf * c[CS_CAF].pitchSemis + c1 * c[CS_CC1].pitchSemis + c2 * c[CS_CC2].pitchSemis;
    float cents = semis * 100.0f + p.fineTuneCents + (float) p.coarseTune * 100.0f + masterTuneCents;
    if (! p.isDrum()) cents += (float) (p.keyShift + masterKeyShift) * 100.0f;
    r.pitchCents = cents;

    r.tvfCents = mod * c[CS_MOD].tvfCents + bend * c[CS_BEND].tvfCents + caf * c[CS_CAF].tvfCents + c1 * c[CS_CC1].tvfCents
               + c2 * c[CS_CC2].tvfCents + ((float) p.tvfCutoff() - 64.0f) * 60.0f;
    r.qCb = ((float) p.tvfReso() - 64.0f) * 4.0f;
    r.ampMul = std::max (0.0f, (1.0f + mod * c[CS_MOD].ampFrac) * (1.0f + caf * c[CS_CAF].ampFrac) * (1.0f + c1 * c[CS_CC1].ampFrac)
                                   * (1.0f + c2 * c[CS_CC2].ampFrac) * (1.0f + std::abs (bend) * c[CS_BEND].ampFrac));
    r.lfoRateMul = 1.0f;
    r.lfoRateAdd = mod * c[CS_MOD].lfoRateHz + caf * c[CS_CAF].lfoRateHz + c1 * c[CS_CC1].lfoRateHz + c2 * c[CS_CC2].lfoRateHz;
    r.lfoPitchCents = mod * c[CS_MOD].lfoPitchCents + caf * c[CS_CAF].lfoPitchCents + c1 * c[CS_CC1].lfoPitchCents + c2 * c[CS_CC2].lfoPitchCents;
    r.lfoTvfCents = mod * c[CS_MOD].lfoTvfCents + caf * c[CS_CAF].lfoTvfCents + c1 * c[CS_CC1].lfoTvfCents + c2 * c[CS_CC2].lfoTvfCents;
    r.lfoAmpFrac = std::min (1.0f, mod * c[CS_MOD].lfoAmpFrac + caf * c[CS_CAF].lfoAmpFrac + c1 * c[CS_CC1].lfoAmpFrac + c2 * c[CS_CC2].lfoAmpFrac);
    r.vibDepthCents = ((float) p.vibDepth() - 64.0f) / 64.0f * 50.0f;

    const float vol = (float) p.cc[7] / 127.0f, expr = (float) p.cc[11] / 127.0f;
    r.gain = vol * vol * expr * expr;
    float pan = ((float) p.cc[10] - 64.0f) / 64.0f * 500.0f;
    pan += ((float) masterPan - 64.0f) / 64.0f * 500.0f;
    r.pan = pan;
    r.rev = (float) p.cc[91] / 127.0f;
    r.cho = (float) p.cc[93] / 127.0f;
    r.dly = (float) p.cc[94] / 127.0f;
    r.soft = p.cc[67] >= 64;
    r.resSend = realism > 0 && hasDamperResonance (p) ? 1.0f : 0.0f;
}

void Synth::render (float* L, float* R, int n)
{
    int off = 0;
    while (off < n)
    {
        const int m = std::min (kBlock, n - off);
        std::memset (bDryL, 0, sizeof (float) * (size_t) m); std::memset (bDryR, 0, sizeof (float) * (size_t) m);
        std::memset (bRevL, 0, sizeof (float) * (size_t) m); std::memset (bRevR, 0, sizeof (float) * (size_t) m);
        std::memset (bChoL, 0, sizeof (float) * (size_t) m); std::memset (bChoR, 0, sizeof (float) * (size_t) m);
        std::memset (bDlyL, 0, sizeof (float) * (size_t) m); std::memset (bDlyR, 0, sizeof (float) * (size_t) m);
        std::memset (bEfxL, 0, sizeof (float) * (size_t) m); std::memset (bEfxR, 0, sizeof (float) * (size_t) m);

        std::memset (partActive, 0, sizeof (partActive));
        bool anyEfx = false;
        for (auto& v : voices)
            if (v.active() && v.partIndex >= 0)
            {
                partActive[v.partIndex] = true;
                if (v.part->efx) anyEfx = true;
            }
        for (int i = 0; i < kNumParts; ++i) if (partActive[i]) computeRT (parts[i], rt[i]);

        // ---- damper resonance inputs: pedal and held keys of the piano parts ----
        float pedal = 0.0f;
        bool anyPiano = false;
        if (realism > 0)
        {
            std::memset (resKeys, 0, sizeof (resKeys));
            for (int i = 0; i < kNumParts; ++i)
                if (partActive[i] && hasDamperResonance (parts[i]))
                {
                    anyPiano = true;
                    pedal = std::max (pedal, (float) parts[i].cc[64] / 127.0f);
                    for (int k = 0; k < 128; ++k) resKeys[k] = resKeys[k] || parts[i].keyDown[k] != 0;
                }
        }
        const bool runRes = realism > 0 && (anyPiano || ! resonance.isIdle());
        if (runRes) std::memset (bRes, 0, sizeof (float) * (size_t) m);

        const Buses buses { bDryL, bDryR, bRevL, bRevR, bChoL, bChoR, bDlyL, bDlyR, anyEfx || ! efx.isThru() ? bEfxL : nullptr,
                            anyEfx || ! efx.isThru() ? bEfxR : nullptr, runRes ? bRes : nullptr };
        for (auto& v : voices)
            if (v.active() && v.partIndex >= 0) v.render (m, buses, rt[v.partIndex]);

        // ---- insertion EFX: the EFX-assigned parts, then EFX output sends ----
        if (anyEfx || ! efx.isThru())
        {
            efx.process (bEfxL, bEfxR, m);
            const auto& ep = efx.params();
            const float tr = (float) ep.toReverb / 127.0f, tc = (float) ep.toChorus / 127.0f, td = (float) ep.toDelay / 127.0f;
            for (int i = 0; i < m; ++i)
            {
                bDryL[i] += bEfxL[i]; bDryR[i] += bEfxR[i];
                bRevL[i] += bEfxL[i] * tr; bRevR[i] += bEfxR[i] * tr;
                bChoL[i] += bEfxL[i] * tc; bChoR[i] += bEfxR[i] * tc;
                bDlyL[i] += bEfxL[i] * td; bDlyR[i] += bEfxR[i] * td;
            }
        }

        if (runRes)
        {
            static const float lv[] = { 0.0f, 0.6f, 1.0f, 1.5f };
            resonance.process (bRes, bDryL, bDryR, m, pedal, resKeys, lv[realism]);
        }

        // ---- system effects: chorus -> (reverb, delay), delay -> reverb, reverb ----
        for (int i = 0; i < m; ++i) bMono[i] = 0.5f * (bChoL[i] + bChoR[i]);
        std::memset (bMono2, 0, sizeof (float) * (size_t) m);
        chorus.process (bMono, bDryL, bDryR, bMono2, bDlyL, bDlyR, m); // bMono2 collects chorus -> reverb
        float revMono[kBlock];
        for (int i = 0; i < m; ++i) revMono[i] = 0.5f * (bRevL[i] + bRevR[i]) + bMono2[i];
        std::memset (bMono2, 0, sizeof (float) * (size_t) m);
        delay.process (bDlyL, bDlyR, bDryL, bDryR, bMono2, m);
        for (int i = 0; i < m; ++i) revMono[i] += bMono2[i];
        reverb.process (revMono, bDryL, bDryR, m);

        eq.process (bDryL, bDryR, m);

        masterGain.setTarget (kOutputTrim * std::pow ((float) masterVolume / 127.0f, 2.0f), (int) (0.02 * sampleRate));
        for (int i = 0; i < m; ++i)
        {
            const float g = masterGain.next();
            L[off + i] = bDryL[i] * g;
            R[off + i] = bDryR[i] * g;
        }
        off += m;
        sampleClock += (uint64_t) m;
    }
    limiter.process (L, R, n);
}
} // namespace sc
