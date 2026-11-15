// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Engine/BuiltinBank.h"

using namespace sc;

// ---------------------------------------------------------------------------------------------------
class BankLoader final : public juce::Thread
{
public:
    BankLoader (SoundCompasProcessor& p, juce::File f) : juce::Thread ("SoundCompas bank loader"), owner (p), file (std::move (f)) {}
    void run() override
    {
        juce::String err;
        auto b = SoundBank::loadSF2 (file, err);
        // overlays (e.g. a dedicated piano bank) take over their bank / program slots
        if (b && owner.overlaysOn.load())
        {
            auto files = SoundCompasProcessor::overlayFolder().findChildFiles (juce::File::findFiles, false, "*.sf2");
            files.sort();
            for (const auto& f : files)
            {
                if (threadShouldExit()) break;
                juce::String e2;
                if (auto ov = SoundBank::loadSF2 (f, e2); ov && b->addOverlay (*ov) > 0)
                    b->overlayNames.back() = f.getFileNameWithoutExtension().toStdString();
            }
        }
        {
            const juce::ScopedLock sl (owner.bankLock);
            owner.loadedBank = std::move (b);
            owner.loadedFile = file;
            owner.loadedError = err;
        }
        owner.triggerAsyncUpdate();
    }
private:
    SoundCompasProcessor& owner;
    juce::File file;
};

// ---------------------------------------------------------------------------------------------------
SoundCompasProcessor::SoundCompasProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    addParameter (volume = new juce::AudioParameterFloat (juce::ParameterID { "volume", 1 }, "Volume",
                                                          juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), 8.0f));
    slots.resize ((size_t) kFifoSlots);
    blockEvents.reserve (8192);
    smfBlock.reserve (4096);
    for (auto& m : meters) m.store (0.0f);
    builtin = makeBuiltinBank();
    installBank (builtin, {});
    synth.systemReset (SystemMode::GS);
    autoLoadBank();
}

SoundCompasProcessor::~SoundCompasProcessor()
{
    if (loader) loader->stopThread (20000);
    cancelPendingUpdate();
}

juce::File SoundCompasProcessor::userSoundFontFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
        .getChildFile ("Application Support")
#endif
        .getChildFile ("SoundCompas").getChildFile ("SoundFonts");
}

void SoundCompasProcessor::autoLoadBank()
{
    // 1) ~/Library/Application Support/SoundCompas/SoundFonts (Windows: %APPDATA%\SoundCompas\SoundFonts)
    // 2) the bank shipped inside the plug-in / app bundle (Contents/Resources/SoundFonts, or next to the .exe)
    // 3) the RSE-VST / Tablarion SoundFont folder
    // Within a folder, a GS-voiced bank (GeneralUser GS, a Sound Canvas style bank) wins over a plain GM one.
    juce::Array<juce::File> dirs { userSoundFontFolder() };
    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    dirs.add (exe.getParentDirectory().getSiblingFile ("Resources").getChildFile ("SoundFonts"));                       // macOS bundle
    dirs.add (exe.getParentDirectory().getParentDirectory().getSiblingFile ("Resources").getChildFile ("SoundFonts")); // Windows .vst3
    dirs.add (exe.getParentDirectory().getChildFile ("SoundFonts"));                                                   // Windows .exe
    dirs.add (userSoundFontFolder().getParentDirectory().getSiblingFile ("Tablarion").getChildFile ("SoundFonts"));
    auto rank = [] (const juce::File& f)
    {
        const auto n = f.getFileName().toLowerCase();
        if (n.contains ("generaluser")) return 0;
        if (n.contains ("gs") || n.contains ("sc-88") || n.contains ("sc88")) return 1;
        return 2;
    };
    for (const auto& d : dirs)
    {
        auto files = d.findChildFiles (juce::File::findFiles, false, "*.sf2");
        if (files.isEmpty()) continue;
        std::sort (files.begin(), files.end(), [&] (const juce::File& a, const juce::File& b)
                   { return rank (a) != rank (b) ? rank (a) < rank (b) : a.getFileName().compareNatural (b.getFileName()) < 0; });
        loadBank (files.getFirst());
        return;
    }
}

// ---------------------------------------------------------------------------------------------------
void SoundCompasProcessor::loadBank (const juce::File& f)
{
    if (f == juce::File())
    {
        installBank (builtin, {});
        bankStatus = {};
        return;
    }
    if (loader) loader->stopThread (20000);
    bankLoading = true;
    {
        const juce::ScopedLock sl (bankLock);
        bankStatus = "LOADING " + f.getFileNameWithoutExtension().toUpperCase();
    }
    loader = std::make_unique<BankLoader> (*this, f);
    loader->startThread();
}

void SoundCompasProcessor::handleAsyncUpdate()
{
    std::shared_ptr<const SoundBank> b;
    juce::File f;
    juce::String err;
    {
        const juce::ScopedLock sl (bankLock);
        b = std::move (loadedBank);
        f = loadedFile;
        err = loadedError;
        loadedBank.reset();
    }
    bankLoading = false;
    if (b) { installBank (b, f); const juce::ScopedLock sl (bankLock); bankStatus = {}; }
    else { const juce::ScopedLock sl (bankLock); bankStatus = "ERROR: " + err.toUpperCase(); }
}

void SoundCompasProcessor::installBank (std::shared_ptr<const SoundBank> b, const juce::File& f)
{
    std::shared_ptr<const SoundBank> old;
    {
        // the callback lock keeps the audio thread out while voices switch to the new bank
        const juce::ScopedLock cl (getCallbackLock());
        synth.setBank (b.get());
        const juce::ScopedLock sl (bankLock);
        old = std::move (bank);
        bank = std::move (b);
        bankFile = f;
    }
    old.reset(); // freed here, on the message thread
}

std::shared_ptr<const SoundBank> SoundCompasProcessor::getBank() const
{
    const juce::ScopedLock sl (bankLock);
    return bank;
}

juce::File SoundCompasProcessor::overlayFolder() { return userSoundFontFolder().getChildFile ("Overlays"); }

juce::String SoundCompasProcessor::getOverlayName() const
{
    if (! overlaysOn.load()) return "OFF";
    const juce::ScopedLock sl (bankLock);
    if (! bank || bank->overlayNames.empty()) return "NONE";
    juce::StringArray n;
    for (const auto& s : bank->overlayNames) n.add (juce::String (s));
    return n.joinIntoString ("+");
}

void SoundCompasProcessor::setOverlays (bool on)
{
    if (overlaysOn.exchange (on) == on) return;
    juce::File f;
    { const juce::ScopedLock sl (bankLock); f = bankFile; }
    if (f.existsAsFile()) loadBank (f);
}

juce::String SoundCompasProcessor::getBankName() const
{
    const juce::ScopedLock sl (bankLock);
    return bank ? juce::String (bank->name) : juce::String ("NO BANK");
}

juce::String SoundCompasProcessor::getBankStatus() const
{
    const juce::ScopedLock sl (bankLock);
    return bankStatus;
}

// ---------------------------------------------------------------------------------------------------
void SoundCompasProcessor::sendMidi (const std::vector<uint8_t>& m, int port)
{
    if (m.empty() || m.size() > (size_t) kSlotBytes) return;
    const juce::ScopedLock sl (fifoWriteLock);
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 + n2 < 1) return;
    auto& slot = slots[(size_t) (n1 > 0 ? s1 : s2)];
    slot.len = (uint8_t) m.size();
    slot.port = (uint8_t) port;
    std::memcpy (slot.data, m.data(), m.size());
    fifo.finishedWrite (1);
}

void SoundCompasProcessor::setPower (bool on)
{
    if (power.load() == on) return;
    power = on;
    if (on) powerOnReset = true;
}

// ---------------------------------------------------------------------------------------------------
bool SoundCompasProcessor::loadMidiFile (const juce::File& f, juce::String& error)
{
    juce::FileInputStream in (f);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in)) { error = "cannot read " + f.getFileName(); return false; }
    mf.convertTimestampTicksToSeconds();

    std::vector<SmfEvent> evs;
    std::vector<std::vector<uint8_t>> sx;
    for (int tr = 0; tr < mf.getNumTracks(); ++tr)
    {
        int port = 0;
        for (const auto* e : *mf.getTrack (tr))
        {
            const auto& m = e->message;
            if (m.isMetaEvent())
            {
                if (m.getMetaEventType() == 0x21 && m.getMetaEventLength() >= 1) port = m.getMetaEventData()[0] & 3;
                continue;
            }
            SmfEvent ev {};
            ev.t = m.getTimeStamp();
            ev.port = (uint8_t) port;
            ev.sysex = -1;
            if (m.isSysEx())
            {
                const auto* d = m.getRawData();
                if (m.getRawDataSize() > kSlotBytes * 8) continue;
                sx.emplace_back (d, d + m.getRawDataSize());
                ev.sysex = (int) sx.size() - 1;
                ev.len = 0;
            }
            else
            {
                const int len = std::min (3, m.getRawDataSize());
                ev.len = (uint8_t) len;
                std::memcpy (ev.data, m.getRawData(), (size_t) len);
            }
            evs.push_back (ev);
        }
    }
    std::stable_sort (evs.begin(), evs.end(), [] (const SmfEvent& a, const SmfEvent& b) { return a.t < b.t; });

    stopMidiFile();
    {
        const juce::SpinLock::ScopedLockType sl (smfLock);
        std::swap (smfEvents, evs);
        std::swap (smfSysex, sx);
        smfIndex = 0;
        smfPosition = 0.0;
        smfLength = smfEvents.empty() ? 0.0 : smfEvents.back().t;
        smfName = f.getFileNameWithoutExtension();
    }
    return true; // the old event lists are freed here, on the message thread
}

void SoundCompasProcessor::playMidiFile()
{
    {
        const juce::SpinLock::ScopedLockType sl (smfLock);
        if (smfEvents.empty()) return;
        smfIndex = 0;
        smfPosition = 0.0;
    }
    smfPlaying = true;
}

void SoundCompasProcessor::stopMidiFile()
{
    if (smfPlaying.load()) smfStopRequest = true;
}

juce::String SoundCompasProcessor::getMidiFileName() const
{
    const juce::SpinLock::ScopedLockType sl (smfLock);
    return smfName;
}

void SoundCompasProcessor::stopAllNotes()
{
    for (int port = 0; port < kNumPorts; ++port)
        for (int ch = 0; ch < 16; ++ch)
        {
            const uint8_t off[3] = { (uint8_t) (0xB0 | ch), 123, 0 }, rst[3] = { (uint8_t) (0xB0 | ch), 121, 0 },
                          hold[3] = { (uint8_t) (0xB0 | ch), 64, 0 };
            synth.midi (hold, 3, port);
            synth.midi (off, 3, port);
            synth.midi (rst, 3, port);
        }
}

// ---------------------------------------------------------------------------------------------------
void SoundCompasProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    synth.prepare (sampleRate, samplesPerBlock);
    outGain.reset (sampleRate, 0.03);
    outGain.setCurrentAndTargetValue (std::pow (volume->get() / 8.0f, 2.0f));
    setLatencySamples (64); // master limiter look-ahead
    prepared = true;
}

void SoundCompasProcessor::releaseResources() { prepared = false; }

bool SoundCompasProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SoundCompasProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto t0 = juce::Time::getHighResolutionTicks();
    const int n = buffer.getNumSamples();
    buffer.clear();

    if (powerOnReset.exchange (false)) synth.systemReset (SystemMode::GS);

    // ---- messages from the front panel ----
    {
        const int ready = fifo.getNumReady();
        int s1, n1, s2, n2;
        fifo.prepareToRead (ready, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) { const auto& s = slots[(size_t) (s1 + i)]; synth.midi (s.data, s.len, s.port); }
        for (int i = 0; i < n2; ++i) { const auto& s = slots[(size_t) (s2 + i)]; synth.midi (s.data, s.len, s.port); }
        fifo.finishedRead (n1 + n2);
    }

    if (! power.load() || buffer.getNumChannels() < 2)
    {
        midi.clear();
        publishSnapshot();
        return;
    }

    // ---- SMF player events for this block ----
    smfBlock.clear();
    if (smfStopRequest.exchange (false)) { smfPlaying = false; stopAllNotes(); }
    if (smfPlaying.load())
    {
        const juce::SpinLock::ScopedTryLockType tl (smfLock);
        if (tl.isLocked())
        {
            const double pos = smfPosition.load(), t1 = pos + (double) n / sr;
            while (smfIndex < smfEvents.size() && smfEvents[smfIndex].t < t1 && smfBlock.size() < smfBlock.capacity())
            {
                const auto& e = smfEvents[smfIndex++];
                const int off = juce::jlimit (0, n - 1, (int) ((e.t - pos) * sr));
                if (e.sysex >= 0)
                {
                    const auto& v = smfSysex[(size_t) e.sysex];
                    smfBlock.push_back ({ off, e.port, v.data(), (int) v.size() });
                }
                else smfBlock.push_back ({ off, e.port, e.data, e.len });
            }
            smfPosition = t1;
            if (smfIndex >= smfEvents.size() && t1 > smfLength.load() + 0.5) smfPlaying = false;
        }
    }

    // ---- merge host MIDI (input port) and SMF events, both already time-ordered ----
    blockEvents.clear();
    {
        size_t si = 0;
        for (const auto meta : midi)
        {
            while (si < smfBlock.size() && smfBlock[si].offset <= meta.samplePosition && blockEvents.size() < blockEvents.capacity())
                blockEvents.push_back (smfBlock[si++]);
            if (blockEvents.size() < blockEvents.capacity())
                blockEvents.push_back ({ juce::jlimit (0, n - 1, meta.samplePosition), synth.inputPort, meta.data, meta.numBytes });
        }
        while (si < smfBlock.size() && blockEvents.size() < blockEvents.capacity()) blockEvents.push_back (smfBlock[si++]);
    }

    // ---- render between events ----
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    int pos = 0;
    for (const auto& e : blockEvents)
    {
        if (e.offset > pos) { synth.render (L + pos, R + pos, e.offset - pos); pos = e.offset; }
        synth.midi (e.data, e.len, e.port);
    }
    if (pos < n) synth.render (L + pos, R + pos, n - pos);

    // ---- VOLUME knob (analogue output level; 8 = unity) ----
    outGain.setTargetValue (std::pow (volume->get() / 8.0f, 2.0f));
    for (int i = 0; i < n; ++i)
    {
        const float g = outGain.getNextValue();
        L[i] *= g; R[i] *= g;
    }

    publishSnapshot();
    const double el = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
    cpuLoad += 0.05f * ((float) (el / ((double) n / sr)) - cpuLoad);
    midi.clear();
}

// ---------------------------------------------------------------------------------------------------
void SoundCompasProcessor::publishSnapshot()
{
    for (int i = 0; i < kNumParts; ++i)
    {
        const float v = synth.partMeter[i];
        if (v > 0.0f)
        {
            if (v > meters[i].load (std::memory_order_relaxed)) meters[i].store (v, std::memory_order_relaxed);
            synth.partMeter[i] = 0.0f;
        }
    }

    snapSeq.fetch_add (1, std::memory_order_acq_rel); // odd: writing
    std::atomic_thread_fence (std::memory_order_release);
    auto& s = snap;
    for (int i = 0; i < kNumParts; ++i)
    {
        const auto& p = synth.parts[i];
        auto& d = s.part[i];
        std::memcpy (d.name, p.toneName, sizeof (d.name));
        d.msb = (uint8_t) p.bankMSB; d.lsb = (uint8_t) p.bankLSB; d.program = (uint8_t) p.program;
        d.level = p.cc[7]; d.pan = p.cc[10]; d.reverb = p.cc[91]; d.chorus = p.cc[93]; d.delay = p.cc[94]; d.expression = p.cc[11];
        d.rxChannel = (uint8_t) p.rxChannel; d.keyShift = (int8_t) p.keyShift;
        d.mute = p.mute; d.drum = p.isDrum(); d.efx = p.efx; d.fallback = p.toneFallback;
    }
    s.mode = synth.mode;
    s.masterVolume = synth.masterVolume; s.masterKeyShift = synth.masterKeyShift; s.masterPan = synth.masterPan;
    s.masterTune = synth.masterTuneCents;
    s.reverb = synth.reverbP; s.chorus = synth.chorusP; s.delay = synth.delayP; s.eq = synth.eqP; s.efx = synth.efx.params();
    s.voices = synth.activeVoices(); s.polyphony = synth.getPolyphony(); s.inputPort = synth.inputPort; s.realism = synth.getRealism();
    for (int i = 0; i < kNumPorts; ++i) s.portActivity[i] = synth.portActivity[i];
    const uint64_t clk = synth.sampleClock;
    const uint64_t textHold = (uint64_t) (sr * 6.0), dotHold = (uint64_t) (sr * 12.0), evHold = (uint64_t) (sr * 1.6);
    std::memcpy (s.displayText, synth.displayText, sizeof (s.displayText));
    s.showText = synth.displayTextStamp != 0 && clk - synth.displayTextStamp < textHold;
    std::memcpy (s.dot, synth.dotBitmap, sizeof (s.dot));
    s.showDot = synth.dotStamp != 0 && clk - synth.dotStamp < dotHold;
    std::memcpy (s.event, synth.eventText, sizeof (s.event));
    s.showEvent = synth.eventStamp != 0 && clk - synth.eventStamp < evHold;
    s.cpu = cpuLoad;
    s.limiterDb = 0.0f;
    s.sampleRate = sr;
    s.valid = true;
    std::atomic_thread_fence (std::memory_order_release);
    snapSeq.fetch_add (1, std::memory_order_release); // even: done
}

bool SoundCompasProcessor::fetchSnapshot (PanelSnapshot& out) const
{
    for (int attempt = 0; attempt < 8; ++attempt)
    {
        const uint32_t a = snapSeq.load (std::memory_order_acquire);
        if (a & 1u) continue;
        std::memcpy (&out, &snap, sizeof (PanelSnapshot));
        std::atomic_thread_fence (std::memory_order_acquire);
        if (snapSeq.load (std::memory_order_relaxed) == a) return out.valid;
    }
    return false;
}

void SoundCompasProcessor::fetchMeters (float* out)
{
    for (int i = 0; i < kNumParts; ++i) out[i] = meters[i].exchange (0.0f, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------------------------------
void SoundCompasProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement x ("SoundCompas");
    x.setAttribute ("version", 1);
    {
        const juce::ScopedLock sl (bankLock);
        x.setAttribute ("bank", bankFile.getFullPathName());
    }
    x.setAttribute ("volume", (double) volume->get());
    x.setAttribute ("lcd", lcdColour);
    x.setAttribute ("part", selectedPart);
    x.setAttribute ("power", power.load() ? 1 : 0);

    const juce::ScopedLock cl (getCallbackLock());
    x.setAttribute ("mode", (int) synth.mode);
    x.setAttribute ("masterVolume", synth.masterVolume);
    x.setAttribute ("masterKeyShift", synth.masterKeyShift);
    x.setAttribute ("masterPan", synth.masterPan);
    x.setAttribute ("masterTune", synth.masterTuneCents);
    x.setAttribute ("inputPort", synth.inputPort);
    x.setAttribute ("polyphony", synth.getPolyphony());
    x.setAttribute ("realism", synth.getRealism());
    x.setAttribute ("overlays", overlaysOn.load());
    for (const auto& p : synth.parts)
    {
        auto* e = x.createNewChildElement ("Part");
        e->setAttribute ("i", p.index);
        e->setAttribute ("msb", p.bankMSB); e->setAttribute ("lsb", p.bankLSB); e->setAttribute ("prog", p.program);
        e->setAttribute ("drum", p.drumMap); e->setAttribute ("rx", p.rxChannel); e->setAttribute ("mute", p.mute ? 1 : 0);
        e->setAttribute ("efx", p.efx ? 1 : 0); e->setAttribute ("ks", p.keyShift);
        juce::String cc;
        for (int k : { 7, 10, 11, 91, 93, 94, 71, 72, 73, 74, 75, 76, 77, 78 }) cc << k << ":" << (int) p.cc[k] << " ";
        e->setAttribute ("cc", cc.trim());
    }
    auto* fx = x.createNewChildElement ("Effects");
    const auto& r = synth.reverbP; const auto& c = synth.chorusP; const auto& d = synth.delayP; const auto& q = synth.eqP;
    fx->setAttribute ("reverb", juce::String::formatted ("%d %d %d %d %d %d %d", r.macro, r.character, r.preLpf, r.level, r.time, r.delayFeedback, r.preDelay));
    fx->setAttribute ("chorus", juce::String::formatted ("%d %d %d %d %d %d %d %d %d", c.macro, c.preLpf, c.level, c.feedback, c.delay, c.rate, c.depth, c.toReverb, c.toDelay));
    fx->setAttribute ("delay", juce::String::formatted ("%d %d %d %d %d %d %d %d %d %d %d", d.macro, d.preLpf, d.timeCenter, d.ratioLeft, d.ratioRight,
                                                        d.levelCenter, d.levelLeft, d.levelRight, d.level, d.feedback, d.toReverb));
    fx->setAttribute ("eq", juce::String::formatted ("%d %d %d %d", q.lowFreq, q.lowGain, q.highFreq, q.highGain));
    const auto& ep = synth.efx.params();
    juce::String efxs;
    efxs << ep.type << " " << ep.toReverb << " " << ep.toChorus << " " << ep.toDelay;
    for (auto v : ep.param) efxs << " " << (int) v;
    fx->setAttribute ("efx", efxs);
    copyXmlToBinary (x, dest);
}

void SoundCompasProcessor::setStateInformation (const void* data, int size)
{
    auto x = getXmlFromBinary (data, size);
    if (! x || ! x->hasTagName ("SoundCompas")) return;
    volume->setValueNotifyingHost (volume->convertTo0to1 ((float) x->getDoubleAttribute ("volume", 8.0)));
    lcdColour = x->getIntAttribute ("lcd", 0);
    selectedPart = juce::jlimit (0, kNumParts - 1, x->getIntAttribute ("part", 0));
    power = x->getIntAttribute ("power", 1) != 0;

    auto ints = [] (const juce::String& s) { juce::Array<int> a; for (auto& t : juce::StringArray::fromTokens (s, " ", "")) a.add (t.getIntValue()); return a; };
    {
        const juce::ScopedLock cl (getCallbackLock());
        synth.allSoundOff();
        synth.mode = (SystemMode) juce::jlimit (0, 2, x->getIntAttribute ("mode", (int) SystemMode::GS));
        synth.masterVolume = x->getIntAttribute ("masterVolume", 127);
        synth.masterKeyShift = x->getIntAttribute ("masterKeyShift", 0);
        synth.masterPan = x->getIntAttribute ("masterPan", 64);
        synth.masterTuneCents = (float) x->getDoubleAttribute ("masterTune", 0.0);
        synth.inputPort = juce::jlimit (0, kNumPorts - 1, x->getIntAttribute ("inputPort", 0));
        synth.setPolyphony (x->getIntAttribute ("polyphony", 256));
        synth.setRealism (x->getIntAttribute ("realism", 2));
        for (auto* e : x->getChildWithTagNameIterator ("Part"))
        {
            const int i = e->getIntAttribute ("i", -1);
            if (i < 0 || i >= kNumParts) continue;
            auto& p = synth.parts[i];
            p.bankMSB = p.ccBankMSB = e->getIntAttribute ("msb"); p.bankLSB = p.ccBankLSB = e->getIntAttribute ("lsb");
            p.program = e->getIntAttribute ("prog"); p.drumMap = juce::jlimit (0, 2, e->getIntAttribute ("drum"));
            p.rxChannel = juce::jlimit (0, 16, e->getIntAttribute ("rx", i % 16)); p.mute = e->getIntAttribute ("mute") != 0;
            p.efx = e->getIntAttribute ("efx") != 0; p.keyShift = e->getIntAttribute ("ks");
            for (auto& kv : juce::StringArray::fromTokens (e->getStringAttribute ("cc"), " ", ""))
            {
                const int k = kv.upToFirstOccurrenceOf (":", false, false).getIntValue(), v = kv.fromFirstOccurrenceOf (":", false, false).getIntValue();
                if (k >= 0 && k < 128) p.cc[k] = (uint8_t) juce::jlimit (0, 127, v);
            }
        }
        if (auto* fx = x->getChildByName ("Effects"))
        {
            auto r = ints (fx->getStringAttribute ("reverb"));
            if (r.size() == 7) synth.reverbP = { r[0], r[1], r[2], r[3], r[4], r[5], r[6] };
            auto c = ints (fx->getStringAttribute ("chorus"));
            if (c.size() == 9) synth.chorusP = { c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8] };
            auto d = ints (fx->getStringAttribute ("delay"));
            if (d.size() == 11) synth.delayP = { d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7], d[8], d[9], d[10] };
            auto q = ints (fx->getStringAttribute ("eq"));
            if (q.size() == 4) synth.eqP = { q[0], q[1], q[2], q[3] };
            auto ef = ints (fx->getStringAttribute ("efx"));
            if (ef.size() == 24)
            {
                EfxParams ep;
                ep.type = ef[0]; ep.toReverb = ef[1]; ep.toChorus = ef[2]; ep.toDelay = ef[3];
                for (int k = 0; k < 20; ++k) ep.param[k] = (uint8_t) juce::jlimit (0, 127, ef[4 + k]);
                synth.efx.setParams (ep);
            }
        }
        synth.applyEffectParams();
        synth.rebuildRouting();
        synth.refreshTones();
    }

    const juce::File f (x->getStringAttribute ("bank"));
    juce::File current;
    { const juce::ScopedLock sl (bankLock); current = bankFile; }
    const bool ov = x->getBoolAttribute ("overlays", true);
    const bool ovChanged = overlaysOn.exchange (ov) != ov;
    if (f != current || (ovChanged && f.existsAsFile()))
    {
        if (f == juce::File()) loadBank ({});
        else if (f.existsAsFile()) loadBank (f);
    }
}

juce::AudioProcessorEditor* SoundCompasProcessor::createEditor() { return new SoundCompasEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SoundCompasProcessor(); }
