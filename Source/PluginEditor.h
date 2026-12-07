#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/DragMidiButton.h"
#include "UI/PianoRollView.h"
#include "UI/SampleScribeLookAndFeel.h"
#include "UI/WaveformView.h"

//==============================================================================
/**
    SampleScribeEditor — the plugin window.

    Layout (top to bottom):
      * Header: title, version, "Browse..." button.
      * Waveform of the loaded sample (drop audio files anywhere on the window).
      * Transport row: Play/Stop, Loop, what to hear (Original / MIDI / Both),
        MIDI out, information about the sample.
      * Piano roll of the transcribed notes.
      * Settings + analysis row: sensitivity sliders, analysis progress/Cancel,
        Drag MIDI handle, Save MIDI.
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
    void changeListenerCallback (juce::ChangeBroadcaster*) override;  // sample or notes changed
    void timerCallback() override;    // playhead, buttons, progress and status bar

    void browseForSample();
    void refreshSampleDisplay();
    void refreshNotes();
    void updateTransportButtons();
    void updateAnalysisDisplay();
    void updateStatusText();
    void settingsChanged();
    void saveMidi();
    juce::File writeMidiForDrag();
    juce::String describeNotes() const;

    void syncRegionFromProcessor();

    static juce::String describeSample (const LoadedSample&, SampleScribeProcessor::Region);

    SampleScribeProcessor& processor;

    // Declared first so it outlives every child component that uses it.
    SampleScribeLookAndFeel lookAndFeel;

    juce::Label      titleLabel, versionLabel, statusLabel, sampleInfoLabel;
    juce::TextButton browseButton { "Browse..." };
    juce::TextButton playButton   { "Play" };
    juce::TextButton loopButton   { "Loop" };
    juce::TextButton originalModeButton { "Original" }, midiModeButton { "MIDI" }, bothModeButton { "Both" };
    juce::ToggleButton midiOutButton { "MIDI out" };
    WaveformView     waveform;
    PianoRollView    pianoRoll;

    // Settings
    juce::Label  noteSensLabel, splitSensLabel, minLengthLabel;
    juce::Slider noteSensSlider, splitSensSlider, minLengthSlider;

    // Analysis
    juce::Label      analysisLabel;
    double           analysisProgress = 0.0;            // read by the progress bar
    juce::ProgressBar progressBar { analysisProgress };
    juce::TextButton analyseButton { "Analyse" };       // becomes "Cancel" while analysing
    DragMidiButton   dragMidiButton;
    juce::TextButton saveMidiButton { "Save MIDI..." };

    std::shared_ptr<const NoteSet> shownNotes;          // what the piano roll shows
    bool analysisRunning = false;

    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::TooltipWindow tooltipWindow { this, 700 };   // shows hover help for the controls

    juce::Rectangle<int> headerArea, statusArea, controlsArea;
    bool isFullyConstructed = false;   // don't save the window size until set up

    static constexpr int headerHeight    = 44;
    static constexpr int statusHeight    = 26;
    static constexpr int transportHeight = 36;
    static constexpr int controlsHeight  = 64;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleScribeEditor)
};
