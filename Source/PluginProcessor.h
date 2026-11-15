// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - plug-in processor
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine/Synth.h"
#include <atomic>
#include <memory>

/** Everything the front panel shows, published by the audio thread once per block (seqlock). */
struct PanelSnapshot
{
    struct PartInfo
    {
        char name[24];
        uint8_t msb, lsb, program, level, pan, reverb, chorus, delay, rxChannel, expression;
        int8_t keyShift;
        bool mute, drum, efx, fallback;
    };
    PartInfo part[sc::kNumParts];
    sc::SystemMode mode;
    int masterVolume, masterKeyShift, masterPan;
    float masterTune;
    sc::ReverbParams reverb;
    sc::ChorusParams chorus;
    sc::DelayParams delay;
    sc::EqParams eq;
    sc::EfxParams efx;
    int voices, polyphony, inputPort, realism;
    uint32_t portActivity[sc::kNumPorts];
    char displayText[33];
    bool showText;
    uint8_t dot[16][16];
    bool showDot;
    char event[24];
    bool showEvent;
    float cpu;
    float limiterDb;
    double sampleRate;
    bool valid;
};

class SoundCompasProcessor final : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    SoundCompasProcessor();
    ~SoundCompasProcessor() override;

    // ---- AudioProcessor ----
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SoundCompas"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- front panel API (message thread) ----
    /** Queues a MIDI / SysEx message for the synth (applied at the next audio block). */
    void sendMidi (const std::vector<uint8_t>& m, int port = 0);
    bool fetchSnapshot (PanelSnapshot& out) const;
    /** Peak note level of each part since the last call (SC-style level meter). */
    void fetchMeters (float* out64);

    void loadBank (const juce::File& f);           // asynchronous; empty file = built-in bank
    std::shared_ptr<const sc::SoundBank> getBank() const;
    juce::String getBankName() const;
    juce::String getBankStatus() const;            // "" or an error / "loading..."
    bool isBankLoading() const { return bankLoading.load(); }

    bool loadMidiFile (const juce::File& f, juce::String& error);
    void playMidiFile();
    void stopMidiFile();
    bool isMidiFilePlaying() const { return smfPlaying.load(); }
    juce::String getMidiFileName() const;
    double getMidiFilePosition() const { return smfPosition.load(); }
    double getMidiFileLength() const { return smfLength.load(); }

    void setPower (bool on);
    bool isPowered() const { return power.load(); }

    int lcdColour = 0;           // front-panel preference, saved with the state
    int selectedPart = 0;
    juce::AudioParameterFloat* volume = nullptr;

    static juce::File userSoundFontFolder();
    /** <SoundFont folder>/Overlays: banks whose presets replace the same slots of the loaded bank. */
    static juce::File overlayFolder();
    void setOverlays (bool on);                    // reloads the current bank
    bool overlaysEnabled() const { return overlaysOn.load(); }
    juce::String getOverlayName() const;           // "OFF", "NONE" or the overlay bank names

private:
    sc::Synth synth;
    std::shared_ptr<const sc::SoundBank> bank;      // message thread owner
    std::shared_ptr<const sc::SoundBank> builtin;
    juce::File bankFile;
    juce::String bankStatus;
    std::atomic<bool> bankLoading { false };
    std::atomic<bool> overlaysOn { true };
    mutable juce::CriticalSection bankLock;
    std::unique_ptr<juce::Thread> loader;
    std::shared_ptr<const sc::SoundBank> loadedBank;  // finished by the loader thread (bankLock)
    juce::File loadedFile;
    juce::String loadedError;
    void handleAsyncUpdate() override;
    friend class BankLoader;

    std::atomic<bool> power { true };
    std::atomic<bool> powerOnReset { false };
    double sr = 48000.0;
    bool prepared = false;

    // UI -> audio FIFO of messages (fixed slots, no allocation on the audio thread)
    static constexpr int kFifoSlots = 512, kSlotBytes = 96;
    struct Slot { uint8_t len; uint8_t port; uint8_t data[kSlotBytes]; };
    juce::AbstractFifo fifo { kFifoSlots };
    std::vector<Slot> slots;
    juce::CriticalSection fifoWriteLock;

    // audio -> UI snapshot (seqlock)
    mutable std::atomic<uint32_t> snapSeq { 0 };
    PanelSnapshot snap {};
    std::atomic<float> meters[sc::kNumParts];
    void publishSnapshot();

    // SMF player
    struct SmfEvent { double t; uint8_t port; uint8_t len; uint8_t data[3]; int sysex; };
    std::vector<SmfEvent> smfEvents;
    std::vector<std::vector<uint8_t>> smfSysex;
    juce::SpinLock smfLock;
    std::atomic<bool> smfPlaying { false }, smfStopRequest { false };
    std::atomic<double> smfPosition { 0.0 }, smfLength { 0.0 };
    size_t smfIndex = 0;
    juce::String smfName;

    // merged block events (pre-allocated)
    struct BlockEvent { int offset; int port; const uint8_t* data; int len; };
    std::vector<BlockEvent> blockEvents;
    std::vector<BlockEvent> smfBlock;

    juce::SmoothedValue<float> outGain;
    float cpuLoad = 0.0f;

    void installBank (std::shared_ptr<const sc::SoundBank> b, const juce::File& f);
    void autoLoadBank();
    void stopAllNotes();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoundCompasProcessor)
};
