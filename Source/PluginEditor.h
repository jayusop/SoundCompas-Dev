// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// SoundCompas - front panel editor
#pragma once

#include "PluginProcessor.h"
#include "UI/Lcd.h"
#include "UI/Panel.h"

class SoundCompasEditor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit SoundCompasEditor (SoundCompasProcessor&);
    ~SoundCompasEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    static constexpr int kBaseW = 1400, kBaseH = 440;

    /** Runs one UI refresh synchronously (used by the snapshot tool). */
    void refreshNow() { timerCallback(); }

private:
    class Content;
    std::unique_ptr<Content> content;
    ui::PanelLookAndFeel lnf;
    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoundCompasEditor)
};
