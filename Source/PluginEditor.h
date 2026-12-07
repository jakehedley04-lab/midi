#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/SampleScribeLookAndFeel.h"
#include "UI/WaveformView.h"

//==============================================================================
/**
    SampleScribeEditor — the plugin window.

    Layout (top to bottom):
      * Header: title, version, "Browse..." button.
      * Waveform of the loaded sample (drop audio files anywhere on the window).
      * Transport row: Play/Stop, Loop, information about the sample.
      * Status bar: host, sample rate, tempo.
*/
class SampleScribeEditor final : public juce::AudioProcessorEditor,
                                 public juce::FileDragAndDropTarget,
                                 private juce::ChangeListener,
                                 private juce::Timer
{
public:
    explicit SampleScribeEditor (SampleScribeProcessor&);
    ~SampleScribeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Drag-and-drop of audio files from Explorer / the DAW's browser
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;  // sample status changed
    void timerCallback() override;    // playhead, buttons and status bar

    void browseForSample();
    void refreshSampleDisplay();
    void updateTransportButtons();
    void updateStatusText();

    void syncRegionFromProcessor();

    static juce::String describeSample (const LoadedSample&, SampleScribeProcessor::Region);

    SampleScribeProcessor& processor;

    // Declared first so it outlives every child component that uses it.
    SampleScribeLookAndFeel lookAndFeel;

    juce::Label      titleLabel, versionLabel, statusLabel, sampleInfoLabel;
    juce::TextButton browseButton { "Browse..." };
    juce::TextButton playButton   { "Play" };
    juce::TextButton loopButton   { "Loop" };
    WaveformView     waveform;

    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::TooltipWindow tooltipWindow { this, 700 };   // shows hover help for the controls

    juce::Rectangle<int> headerArea, statusArea;
    bool isFullyConstructed = false;   // don't save the window size until set up

    static constexpr int headerHeight    = 44;
    static constexpr int statusHeight    = 26;
    static constexpr int transportHeight = 36;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleScribeEditor)
};
