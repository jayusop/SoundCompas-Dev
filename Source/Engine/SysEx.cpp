// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - system exclusive: universal (GM / GM2), Roland GS (model 42H), SC display (model 45H)
#include "Synth.h"

#include <cstdio>
#include <cstring>

namespace sc
{
namespace
{
/** GS part block nibble -> part (0..15): 0 = part 10, 1..9 = parts 1..9, A..F = parts 11..16 */
int blockToPart (int x) { return x == 0 ? 9 : (x < 10 ? x - 1 : x); }
int partToBlock (int p) { return p == 9 ? 0 : (p < 9 ? p + 1 : p); }

uint8_t rolandChecksum (const uint8_t* d, int n)
{
    int sum = 0;
    for (int i = 0; i < n; ++i) sum += d[i];
    return (uint8_t) ((128 - (sum & 127)) & 127);
}
} // namespace

void Synth::sysEx (const uint8_t* d, int n, int port)
{
    if (n < 4 || d[n - 1] != 0xF7) return;
    ++portActivity[port];
    const uint8_t man = d[1];

    // ---- universal non-real-time: GM / GM2 system on / off ----
    if (man == 0x7E && n >= 6 && d[3] == 0x09)
    {
        if (d[4] == 0x01) systemReset (SystemMode::GM);
        else if (d[4] == 0x03) systemReset (SystemMode::GM2);
        else if (d[4] == 0x02) systemReset (SystemMode::GS);
        return;
    }
    // ---- universal real-time: master volume / tuning / GM2 global parameters ----
    if (man == 0x7F && n >= 7 && d[3] == 0x04)
    {
        const int lsb = d[5] & 0x7F, msb = n > 6 ? d[6] & 0x7F : 0;
        switch (d[4])
        {
            case 0x01: masterVolume = std::clamp ((msb * 128 + lsb) * 127 / 16383, 0, 127); break;
            case 0x02: masterPan = msb; break;
            case 0x03: masterTuneCents = ((float) (msb * 128 + lsb) - 8192.0f) / 8192.0f * 100.0f; break;
            case 0x04: masterKeyShift = std::clamp (msb - 64, -24, 24); break;
            case 0x05:
            {
                // F0 7F dev 04 05 sw pw vw [slot path] pp vv F7 - reverb (01 01) / chorus (01 02)
                if (n < 11) break;
                const int sw = d[5], pw = d[6], vw = d[7];
                if (sw != 1 || pw != 1 || vw != 1) break;
                const int slot = d[8] * 128 + d[9];
                for (int i = 10; i + 1 < n - 1; i += 2)
                {
                    const int pp = d[i], vv = d[i + 1];
                    if (slot == 0x0101)
                    {
                        if (pp == 0)
                        {
                            static const int map[9] = { 0, 1, 2, 3, 4, 4, 4, 4, 5 }; // small/med/large room, med/large hall, plate
                            reverbP = GSReverb::macro (map[std::clamp (vv, 0, 8)]);
                        }
                        else if (pp == 1) reverbP.time = vv;
                    }
                    else if (slot == 0x0102)
                    {
                        if (pp == 0) chorusP = GSChorus::macro (std::clamp (vv, 0, 5));
                        else if (pp == 1) chorusP.rate = vv;
                        else if (pp == 2) chorusP.depth = vv;
                        else if (pp == 3) chorusP.feedback = vv;
                        else if (pp == 4) chorusP.toReverb = vv;
                    }
                }
                applyEffectParams();
                break;
            }
            default: break;
        }
        return;
    }
    // ---- SoundCompas internal commands (non-commercial ID 7D) ----
    if (man == 0x7D) { internalCommand (d, n); return; }

    // ---- Roland ----
    if (man != 0x41 || n < 10) return;
    const int dev = d[2];
    const int model = d[3];
    const int cmd = d[4];
    if (cmd != 0x12) return; // only DT1 (data set 1) is acted upon
    const int payload = n - 5 - 2; // address + data
    if (payload < 4) return;
    if (rolandChecksum (d + 5, payload) != d[n - 2]) { setEvent ("SYSEX CHECKSUM ERR"); return; }
    const uint32_t addr = ((uint32_t) d[5] << 16) | ((uint32_t) d[6] << 8) | d[7];
    const uint8_t* data = d + 8;
    const int len = payload - 3;

    if (model == 0x42)
    {
        // device 10H (or broadcast 7FH): ports A/B, or C/D when the message arrived on port C/D; 11H: ports C/D
        int pair = (port >= 2) ? 1 : 0;
        if (dev == 0x11 || dev == 0x13) pair = 1;
        else if (dev != 0x10 && dev != 0x7F && dev != 0x12) return;
        gsWrite (pair, addr, data, len);
    }
    else if (model == 0x45)
    {
        scDisplayWrite (addr, data, len);
    }
}

void Synth::internalCommand (const uint8_t* d, int n)
{
    if (n < 8 || d[2] != 'S' || d[3] != 'C') return;
    const int cmd = d[4], a = d[5], b = d[6];
    switch (cmd)
    {
        case msg::IC_Mute: setPartMute (a, b != 0); break;
        case msg::IC_Tone:
            if (n >= 10 && a < kNumParts) setPartTone (a, b, d[7], d[8]);
            break;
        case msg::IC_Polyphony: setPolyphony ((a << 7) | b); break;
        case msg::IC_InputPort: inputPort = std::clamp (a, 0, kNumPorts - 1); break;
        case msg::IC_AllSoundOff: allSoundOff(); break;
        case msg::IC_Realism: setRealism (a); break;
        default: break;
    }
}

void Synth::gsWrite (int pair, uint32_t addr, const uint8_t* data, int len)
{
    const int hi = (int) (addr >> 16), mid = (int) ((addr >> 8) & 0x7F), lo = (int) (addr & 0x7F);

    // GS reset / system mode set
    if ((addr == 0x40007F || addr == 0x00007F) && len >= 1) { systemReset (SystemMode::GS); return; }

    // ---- part parameters: 40 1x yy / 40 2x yy / 40 4x yy (50 .. for the second port of the pair) ----
    if ((hi == 0x40 || hi == 0x50) && ((mid >= 0x10 && mid <= 0x2F) || (mid >= 0x40 && mid <= 0x4F)))
    {
        const int port = pair * 2 + (hi == 0x50 ? 1 : 0);
        Part& p = parts[port * kPartsPerPort + blockToPart (mid & 0x0F)];
        gsPartWrite (p, mid >> 4, lo, data, len);
        return;
    }

    if (hi == 0x40 && mid == 0x00)
    {
        if (lo == 0x00 && len >= 4)
        {
            const int v = ((data[0] & 15) << 12) | ((data[1] & 15) << 8) | ((data[2] & 15) << 4) | (data[3] & 15);
            masterTuneCents = std::clamp ((float) (v - 0x400) / 10.0f, -100.0f, 100.0f);
            return;
        }
        for (int i = 0; i < len; ++i)
        {
            const int a = lo + i, v = data[i];
            if (a == 0x04) masterVolume = v;
            else if (a == 0x05) masterKeyShift = std::clamp (v - 64, -24, 24);
            else if (a == 0x06) masterPan = std::clamp (v, 1, 127);
        }
        return;
    }

    if (hi == 0x40 && mid == 0x01)
    {
        for (int i = 0; i < len; ++i)
        {
            const int a = lo + i, v = data[i];
            switch (a)
            {
                case 0x30: reverbP = GSReverb::macro (v); break;
                case 0x31: reverbP.character = std::clamp (v, 0, 7); break;
                case 0x32: reverbP.preLpf = std::clamp (v, 0, 7); break;
                case 0x33: reverbP.level = v; break;
                case 0x34: reverbP.time = v; break;
                case 0x35: reverbP.delayFeedback = v; break;
                case 0x37: reverbP.preDelay = v; break;
                case 0x38: chorusP = GSChorus::macro (v); break;
                case 0x39: chorusP.preLpf = std::clamp (v, 0, 7); break;
                case 0x3A: chorusP.level = v; break;
                case 0x3B: chorusP.feedback = v; break;
                case 0x3C: chorusP.delay = v; break;
                case 0x3D: chorusP.rate = v; break;
                case 0x3E: chorusP.depth = v; break;
                case 0x3F: chorusP.toReverb = v; break;
                case 0x40: chorusP.toDelay = v; break;
                case 0x50: delayP = GSDelay::macro (v); break;
                case 0x51: delayP.preLpf = std::clamp (v, 0, 7); break;
                case 0x52: delayP.timeCenter = v; break;
                case 0x53: delayP.ratioLeft = v; break;
                case 0x54: delayP.ratioRight = v; break;
                case 0x55: delayP.levelCenter = v; break;
                case 0x56: delayP.levelLeft = v; break;
                case 0x57: delayP.levelRight = v; break;
                case 0x58: delayP.level = v; break;
                case 0x59: delayP.feedback = v; break;
                case 0x5A: delayP.toReverb = v; break;
                default: break;
            }
        }
        applyEffectParams();
        return;
    }

    if (hi == 0x40 && mid == 0x02)
    {
        for (int i = 0; i < len; ++i)
        {
            const int a = lo + i, v = data[i];
            if (a == 0) eqP.lowFreq = v ? 1 : 0;
            else if (a == 1) eqP.lowGain = std::clamp (v, 0x34, 0x4C);
            else if (a == 2) eqP.highFreq = v ? 1 : 0;
            else if (a == 3) eqP.highGain = std::clamp (v, 0x34, 0x4C);
        }
        applyEffectParams();
        return;
    }

    if (hi == 0x40 && mid == 0x03)
    {
        // insertion EFX
        EfxParams ep = efx.params();
        int i = 0;
        if (lo == 0x00 && len >= 2)
        {
            efx.setType ((data[0] << 8) | data[1]);
            ep = efx.params();
            i = 2;
        }
        for (; i < len; ++i)
        {
            const int a = lo + i, v = data[i];
            if (a >= 0x03 && a <= 0x16) ep.param[a - 0x03] = (uint8_t) v;
            else if (a == 0x17) ep.toReverb = v;
            else if (a == 0x18) ep.toChorus = v;
            else if (a == 0x19) ep.toDelay = v;
            else if (a == 0x1B) ep.ctrlSrc1 = v;
            else if (a == 0x1C) ep.ctrlDepth1 = v;
            else if (a == 0x1D) ep.ctrlSrc2 = v;
            else if (a == 0x1E) ep.ctrlDepth2 = v;
            else if (a == 0x1F) ep.sendEq = v != 0;
        }
        efx.setParams (ep);
        return;
    }

    // ---- drum setup: 41 mp rr (m = map 0/1, p = parameter) ----
    if (hi == 0x41)
    {
        const int map = (mid >> 4) & 1, prm = mid & 0x0F;
        if (prm == 0) return; // map name
        for (int i = 0; i < len; ++i)
        {
            const int note = lo + i;
            if (note > 127) break;
            DrumNote& dn = drumMaps[map].note[note];
            const int8_t v = (int8_t) data[i];
            switch (prm)
            {
                case 1: dn.pitch = (int8_t) std::clamp (64 + ((int) v - note), 0, 127); break; // play note number
                case 2: dn.level = v; break;
                case 3: dn.group = v; break;
                case 4: dn.pan = v; break;
                case 5: dn.reverb = v; break;
                case 6: dn.chorus = v; break;
                case 7: dn.rxNoteOff = v; break;
                case 8: dn.rxNoteOn = v; break;
                case 9: dn.delay = v; break;
                default: break;
            }
        }
    }
}

void Synth::gsPartWrite (Part& p, int block, int offset, const uint8_t* data, int len)
{
    if (block == 2)
    {
        // controller destinations: 40 2x yy, yy = source * 16 + index
        for (int i = 0; i < len; ++i)
        {
            const int a = offset + i, src = a >> 4, idx = a & 15;
            if (src < kNumCtrlSrc && idx < 11) { p.ctrl[src].raw[idx] = data[i]; p.ctrl[src].decode(); }
        }
        return;
    }
    if (block == 4)
    {
        for (int i = 0; i < len; ++i)
        {
            const int a = offset + i, v = data[i];
            if (a == 0x00) p.ccBankLSB = p.bankLSB = v;         // tone map number
            else if (a == 0x20) p.eqOn = v != 0;
            else if (a == 0x22) p.efx = v != 0;
        }
        return;
    }

    bool toneChanged = false, routingChanged = false;
    for (int i = 0; i < len; ++i)
    {
        const int a = offset + i, v = data[i];
        if (a >= 0x40 && a <= 0x4B) { p.scaleTune[a - 0x40] = (float) (v - 64); continue; }
        if (a >= 0x03 && a <= 0x12) { p.rx[a - 0x03] = v != 0; continue; }
        switch (a)
        {
            case 0x00: p.bankMSB = p.ccBankMSB = v; toneChanged = true; break;
            case 0x01: p.program = v; toneChanged = true; break;
            case 0x02: p.rxChannel = std::clamp (v, 0, 16); routingChanged = true; break;
            case 0x13: p.mono = v == 0; break;
            case 0x14: p.assignMode = std::clamp (v, 0, 2); break;
            case 0x15:
                releasePart (p, false);
                p.drumMap = std::clamp (v, 0, 2);
                toneChanged = true;
                break;
            case 0x16: p.keyShift = std::clamp (v - 64, -24, 24); break;
            case 0x19: p.cc[7] = (uint8_t) v; break;
            case 0x1A: p.velDepth = v; break;
            case 0x1B: p.velOffset = v; break;
            case 0x1C: p.cc[10] = (uint8_t) v; break;
            case 0x1D: p.keyLo = v; break;
            case 0x1E: p.keyHi = v; break;
            case 0x1F: p.cc1Number = v; break;
            case 0x20: p.cc2Number = v; break;
            case 0x21: p.cc[93] = (uint8_t) v; break;
            case 0x22: p.cc[91] = (uint8_t) v; break;
            case 0x2C: p.cc[94] = (uint8_t) v; break;
            case 0x30: p.cc[76] = (uint8_t) v; break;
            case 0x31: p.cc[77] = (uint8_t) v; break;
            case 0x32: p.cc[74] = (uint8_t) v; break;
            case 0x33: p.cc[71] = (uint8_t) v; break;
            case 0x34: p.cc[73] = (uint8_t) v; break;
            case 0x35: p.cc[75] = (uint8_t) v; break;
            case 0x36: p.cc[72] = (uint8_t) v; break;
            case 0x37: p.cc[78] = (uint8_t) v; break;
            default: break;
        }
    }
    if (routingChanged) rebuildRouting();
    if (toneChanged) applyTone (p);
}

void Synth::scDisplayWrite (uint32_t addr, const uint8_t* data, int len)
{
    if ((addr >> 8) == 0x1000)
    {
        // 10 00 00: up to 32 characters of text
        const int start = (int) (addr & 0x7F);
        for (int i = 0; i < len && start + i < 32; ++i)
        {
            const char c = (char) data[i];
            displayText[start + i] = (c >= 32 && c < 127) ? c : ' ';
        }
        displayText[32] = 0;
        int last = 31;
        while (last >= 0 && (displayText[last] == 0 || displayText[last] == ' ')) displayText[last--] = 0;
        for (int i = 0; i <= last; ++i) if (displayText[i] == 0) displayText[i] = ' ';
        displayTextStamp = sampleClock + 1;
        return;
    }
    if ((addr >> 8) == 0x1001)
    {
        // 10 01 00..3F: 16 x 16 dot image. Bytes 0-15 hold columns 0-4 of rows 0-15 (bit 4 = left),
        // 16-31 columns 5-9, 32-47 columns 10-14, 48-63 column 15.
        const int start = (int) (addr & 0x7F);
        for (int i = 0; i < len; ++i)
        {
            const int idx = start + i;
            if (idx >= 64) break;
            const int group = idx / 16, row = idx % 16;
            for (int b = 0; b < 5; ++b)
            {
                const int col = group * 5 + b;
                if (col > 15) break;
                dotBitmap[row][col] = (data[i] >> (4 - b)) & 1;
            }
        }
        dotStamp = sampleClock + 1;
    }
}

// ---------------------------------------------------------------------------------------------------
namespace msg
{
std::vector<uint8_t> gsReset() { return gs (0x10, 0x40007F, { 0x00 }); }
std::vector<uint8_t> gmOn() { return { 0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7 }; }
std::vector<uint8_t> gm2On() { return { 0xF0, 0x7E, 0x7F, 0x09, 0x03, 0xF7 }; }

std::vector<uint8_t> gs (int dev, uint32_t addr, std::initializer_list<uint8_t> data)
{
    std::vector<uint8_t> m { 0xF0, 0x41, (uint8_t) dev, 0x42, 0x12,
                             (uint8_t) ((addr >> 16) & 0x7F), (uint8_t) ((addr >> 8) & 0x7F), (uint8_t) (addr & 0x7F) };
    for (auto b : data) m.push_back ((uint8_t) (b & 0x7F));
    m.push_back (rolandChecksum (m.data() + 5, (int) m.size() - 5));
    m.push_back (0xF7);
    return m;
}

static std::vector<uint8_t> partBlock (int part, int blockHi, int offset, std::initializer_list<uint8_t> data)
{
    const int port = std::clamp (part, 0, kNumParts - 1) / kPartsPerPort;
    const int dev = port >= 2 ? 0x11 : 0x10;
    const uint32_t hi = (port & 1) ? 0x50 : 0x40;
    const uint32_t mid = (uint32_t) ((blockHi << 4) | partToBlock (part % kPartsPerPort));
    return gs (dev, (hi << 16) | (mid << 8) | (uint32_t) (offset & 0x7F), data);
}

std::vector<uint8_t> gsPart (int part, int offset, std::initializer_list<uint8_t> data) { return partBlock (part, 1, offset, data); }
std::vector<uint8_t> gsPartCtrl (int part, int offset, int value) { return partBlock (part, 2, offset, { (uint8_t) value }); }
std::vector<uint8_t> gsPart4x (int part, int offset, int value) { return partBlock (part, 4, offset, { (uint8_t) value }); }

std::vector<uint8_t> internal (int cmd, int a, int b)
{
    return { 0xF0, 0x7D, 'S', 'C', (uint8_t) cmd, (uint8_t) (a & 0x7F), (uint8_t) (b & 0x7F), 0xF7 };
}

std::vector<uint8_t> internalTone (int part, int msb, int lsb, int program)
{
    return { 0xF0, 0x7D, 'S', 'C', (uint8_t) IC_Tone, (uint8_t) (part & 0x7F), (uint8_t) (msb & 0x7F),
             (uint8_t) (lsb & 0x7F), (uint8_t) (program & 0x7F), 0xF7 };
}
} // namespace msg
} // namespace sc
