// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// Renders the editor to a PNG:  UISnapshot <out.png> [bank.sf2] [page 0-6] [midi file]
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    auto proc = std::make_unique<SoundCompasProcessor>();
    proc->prepareToPlay (48000.0, 512);
    if (argc > 2 && juce::String (argv[2]).isNotEmpty())
    {
        proc->loadBank (juce::File (juce::String::fromUTF8 (argv[2])));
        for (int i = 0; i < 400 && proc->isBankLoading(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
    if (argc > 4)
    {
        juce::String err;
        if (proc->loadMidiFile (juce::File (juce::String::fromUTF8 (argv[4])), err)) proc->playMidiFile();
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
    ed->setSize (SoundCompasEditor::kBaseW, SoundCompasEditor::kBaseH);

    // some activity: a GS setup, a few notes on several parts, an SC display message
    auto send = [&] (std::vector<uint8_t> m) { proc->sendMidi (m, 0); };
    send (sc::msg::gsReset());
    send (sc::msg::gsPart (0, 0x01, { 0 }));
    send (sc::msg::gsPart4x (2, 0x22, 1));
    send (sc::msg::gs (0x10, 0x400300, { 0x01, 0x10 }));
    send ({ 0xC1, 48 }); send ({ 0xC2, 30 }); send ({ 0xC3, 33 }); send ({ 0xC4, 61 }); send ({ 0xC5, 73 }); send ({ 0xC6, 5 });
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    proc->processBlock (buf, midi);
    for (int b = 0; b < 160; ++b)
    {
        if (b % 40 == 0)
            for (int ch : { 0, 1, 2, 3, 4, 5, 6, 9, 11 })
                for (int k : { 48, 55, 60, 64 }) send ({ (uint8_t) (0x90 | ch), (uint8_t) (k + ch), (uint8_t) (60 + ch * 6) });
        proc->processBlock (buf, midi);
    }
    auto* sce = dynamic_cast<SoundCompasEditor*> (ed.get());
    const int page = argc > 3 ? juce::String (argv[3]).getIntValue() : 0;
    juce::MessageManager::getInstance()->runDispatchLoopUntil (2100); // boot animation
    for (int i = 0; i < 3; ++i) { proc->processBlock (buf, midi); if (sce) sce->refreshNow(); }
    if (page > 0)
    {
        // press MENU page times
        for (auto* c : sce->getChildren()) (void) c;
        juce::Component* content = sce->getChildComponent (0);
        juce::Array<juce::Button*> btns;
        for (auto* c : content->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (c)) if (b->getName() == "MENU") btns.add (b);
        for (int i = 0; i < page && ! btns.isEmpty(); ++i) btns[0]->triggerClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        for (int i = 0; i < 3; ++i) { proc->processBlock (buf, midi); if (sce) sce->refreshNow(); }
    }
    // fresh notes right before the capture so the level bars are lit
    for (int ch : { 0, 1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 13 })
        for (int k : { 48, 55, 60 }) send ({ (uint8_t) (0x90 | ch), (uint8_t) (k + ch), (uint8_t) (50 + ch * 6) });
    for (int i = 0; i < 6; ++i) { proc->processBlock (buf, midi); if (sce) sce->refreshNow(); }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out (juce::String::fromUTF8 (argc > 1 ? argv[1] : "ui.png"));
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat png;
    png.writeImageToStream (img, os);
    std::printf ("wrote %s (%dx%d), bank: %s\n", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight(), proc->getBankName().toRawUTF8());
    ed.reset();
    return 0;
}
