#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

//==============================================================================
/**
    SampleScribeProcessor — the part of the plugin the DAW talks to.

    Phase 1 responsibilities:
      * Declare the plugin as an instrument with a stereo output and no audio input.
      * Output silence (nothing to play yet) without ever allocating or locking
        on the audio thread.
      * Read the host's tempo and transport state so the UI (and, later, the
        MIDI exporter) can use it.
      * Save/restore plugin state with the DAW project.

    THREADING RULES (apply to every phase):
      * processBlock() runs on the real-time audio thread. It must never
        allocate memory, take locks, touch files or run analysis.
      * Values shared between threads are std::atomic so no locks are needed.
*/
class SampleScribeProcessor final : public juce::AudioProcessor
{
public:
    SampleScribeProcessor();
    ~SampleScribeProcessor() override = default;

    //==============================================================================
    // Audio lifecycle
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;  // keeps the double-precision overload visible

    //==============================================================================
    // Editor (the plugin window)
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    // Plugin description
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // We don't use the host's "program/preset" system; one default program.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    //==============================================================================
    // Saving / loading with the DAW project
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Information the UI reads (safe to call from any thread).

    /** Snapshot of what we know about the host's playback, for display. */
    struct HostInfo
    {
        double sampleRate   = 0.0;   // 0 = audio not running yet
        int    blockSize    = 0;
        double bpm          = 120.0;
        bool   bpmFromHost  = false; // false = host didn't tell us, using 120
        bool   isPlaying    = false;
    };
    HostInfo getHostInfo() const noexcept;

    // The editor window size is remembered with the project.
    static constexpr int defaultEditorWidth  = 960;
    static constexpr int defaultEditorHeight = 600;
    static constexpr int minEditorWidth      = 720;
    static constexpr int minEditorHeight     = 480;
    static constexpr int maxEditorWidth      = 3840;
    static constexpr int maxEditorHeight     = 2160;

    int  getEditorWidth()  const noexcept { return editorWidth.load(); }
    int  getEditorHeight() const noexcept { return editorHeight.load(); }
    void setEditorSize (int width, int height) noexcept;

    /** Bumped whenever the saved-state format changes, so newer versions of
        the plugin can still read projects saved by older versions. */
    static constexpr int stateVersion = 1;

private:
    // Written by the audio thread, read by the UI thread.
    std::atomic<double> currentSampleRate { 0.0 };
    std::atomic<int>    currentBlockSize  { 0 };
    std::atomic<double> hostBpm           { 120.0 };
    std::atomic<bool>   hostBpmValid      { false };
    std::atomic<bool>   hostIsPlaying     { false };

    // Persisted with the project.
    std::atomic<int> editorWidth  { defaultEditorWidth };
    std::atomic<int> editorHeight { defaultEditorHeight };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleScribeProcessor)
};
