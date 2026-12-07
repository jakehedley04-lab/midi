#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/SampleScribeLookAndFeel.h"

//==============================================================================
/**
    SampleScribeEditor — the plugin window.

    Phase 1: a resizable dark window with a title bar, an (empty) main area
    and a status bar showing what the host has told us (sample rate, block
    size, tempo). Later phases add the drop zone, waveform, piano roll,
    controls and transport into the main area.
*/
class SampleScribeEditor final : public juce::AudioProcessorEditor,
                                 private juce::Timer
{
public:
    explicit SampleScribeEditor (SampleScribeProcessor&);
    ~SampleScribeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;   // refreshes the status bar a few times a second
    void updateStatusText();

    SampleScribeProcessor& processor;

    // Declared first so it outlives every child component that uses it.
    SampleScribeLookAndFeel lookAndFeel;

    juce::Label titleLabel;
    juce::Label versionLabel;
    juce::Label statusLabel;

    juce::Rectangle<int> headerArea, mainArea, statusArea;

    static constexpr int headerHeight = 44;
    static constexpr int statusHeight = 26;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleScribeEditor)
};
