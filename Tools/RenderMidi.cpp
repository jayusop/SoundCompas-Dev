// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// Offline renderer: RenderMidi <in.mid> <out.wav> [bank.sf2] [sampleRate] [realism 0-3] [overlay.sf2 ...]
// Renders a Standard MIDI File through the SoundCompas engine to a 24-bit WAV.
// Meta event FF 21 (MIDI port) routes a track to port A-D, as SC-8850 sequences do.
#include <juce_audio_formats/juce_audio_formats.h>
#include "Engine/BuiltinBank.h"
#include "Engine/Synth.h"

#include <chrono>
#include <cstdio>

using namespace sc;

int main (int argc, char** argv)
{
    if (argc < 3) { std::printf ("usage: RenderMidi <in.mid> <out.wav> [bank.sf2] [sampleRate]\n"); return 1; }
    const double sr = argc > 4 && std::atof (argv[4]) > 0 ? std::atof (argv[4]) : 48000.0;

    juce::File inFile (juce::String::fromUTF8 (argv[1]));
    juce::FileInputStream in (inFile);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in)) { std::printf ("cannot read %s\n", argv[1]); return 1; }
    mf.convertTimestampTicksToSeconds();

    struct Ev { double t; int port; juce::MidiMessage m; };
    std::vector<Ev> evs;
    for (int tr = 0; tr < mf.getNumTracks(); ++tr)
    {
        int port = 0;
        const auto* seq = mf.getTrack (tr);
        for (const auto* e : *seq)
        {
            const auto& m = e->message;
            if (m.isMetaEvent() && m.getMetaEventType() == 0x21 && m.getMetaEventLength() >= 1)
                port = m.getMetaEventData()[0] & 3;
            if (! m.isMetaEvent()) evs.push_back ({ m.getTimeStamp(), port, m });
        }
    }
    std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.t < b.t; });

    std::shared_ptr<SoundBank> bank;
    if (argc > 3 && juce::String (argv[3]) != "-") // "-" = the built-in bank
    {
        juce::String err;
        bank = SoundBank::loadSF2 (juce::File (juce::String::fromUTF8 (argv[3])), err);
        if (! bank) { std::printf ("bank error: %s\n", err.toRawUTF8()); return 1; }
    }
    else bank = makeBuiltinBank();
    for (int a = 6; a < argc; ++a)
    {
        juce::String err;
        auto ov = SoundBank::loadSF2 (juce::File (juce::String::fromUTF8 (argv[a])), err);
        if (! ov) { std::printf ("overlay error: %s\n", err.toRawUTF8()); return 1; }
        std::printf ("overlay '%s': %d preset(s)\n", argv[a], bank->addOverlay (*ov));
    }

    Synth syn;
    syn.prepare (sr, 512);
    syn.setBank (bank.get());
    if (argc > 5) syn.setRealism (std::atoi (argv[5]));
    const uint8_t reset[] = { 0xF0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7F, 0x00, 0x41, 0xF7 };
    syn.midi (reset, (int) sizeof (reset), 0);

    const double end = (evs.empty() ? 0.0 : evs.back().t) + 3.0;
    const int64_t total = (int64_t) (end * sr);
    juce::AudioBuffer<float> out (2, (int) total);
    size_t ei = 0;
    const auto t0 = std::chrono::steady_clock::now();
    int64_t pos = 0;
    while (pos < total)
    {
        while (ei < evs.size() && (int64_t) (evs[ei].t * sr) <= pos)
        {
            const auto& m = evs[ei].m;
            syn.midi (m.getRawData(), m.getRawDataSize(), evs[ei].port);
            ++ei;
        }
        int64_t next = total;
        if (ei < evs.size()) next = std::min (next, (int64_t) (evs[ei].t * sr));
        const int n = (int) std::max<int64_t> (1, std::min<int64_t> (next - pos, 512));
        syn.render (out.getWritePointer (0, (int) pos), out.getWritePointer (1, (int) pos), n);
        pos += n;
    }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();

    juce::File outFile (juce::String::fromUTF8 (argv[2]));
    outFile.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (outFile);
    auto w = wav.createWriterFor (os, juce::AudioFormatWriter::Options {}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    if (! w) { std::printf ("cannot write %s\n", argv[2]); return 1; }
    w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    std::printf ("rendered %.1f s in %.2f s (%.0fx realtime), peak %.3f, bank '%s'\n", end, secs, end / secs,
                 out.getMagnitude (0, out.getNumSamples()), bank->name.c_str());
    return 0;
}
