#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <memory>

#include "Core/AnalysisJob.h"
#include "Core/RealtimeHandoff.h"
#include "Engine/LoadedSample.h"
#include "Engine/SampleLoader.h"
#include "Engine/Transcriber.h"
#include "Playback/NoteSet.h"
#include "Playback/PreviewSynth.h"
#include "Playback/SamplePlayer.h"

//==============================================================================
/**
    SampleScribeProcessor — the part of the plugin the DAW talks to.

    Responsibilities:
      * Instrument with a stereo output and no audio input.
      * Loads samples on a background thread and hands them to the audio
        thread lock-free (RealtimeHandoff).
      * Transcribes the selected region to notes on another background thread
        (AnalysisRunner) and hands the finished notes to the audio thread as an
        immutable NoteSet (RealtimeHandoff).
      * Plays the original sample (SamplePlayer) and/or the notes through the
        preview synth (MidiPreview), and sends the notes to the host as MIDI.
      * Reads the host's tempo and transport.
      * Saves/restores the sample path, settings and notes with the DAW project.

    THREADING RULES (apply to every phase):
      * processBlock() runs on the real-time audio thread. It must never
        allocate memory, take locks, touch files or run analysis.
      * File loading runs on `loaderPool`, analysis on AnalysisRunner's thread;
        results are applied on the message thread and only then published to
        the audio thread.
*/
class SampleScribeProcessor final : public juce::AudioProcessor,
                                    private juce::AsyncUpdater,
                                    private juce::Timer
{
public:
    SampleScribeProcessor();
    ~SampleScribeProcessor() override;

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
    // Sample loading (callable from any thread)

    /** Starts loading `file` in the background. Cancels any load in progress. */
    void loadSample (const juce::File& file);

    /** Removes the current sample. */
    void clearSample();

    enum class LoadState { empty, loading, loaded, failed };

    struct SampleStatus
    {
        LoadState    state = LoadState::empty;
        juce::File   file;          // the file requested (even if loading failed)
        juce::String errorMessage;  // when state == failed
    };
    SampleStatus getSampleStatus() const;

    /** Message thread only: the sample currently loaded (nullptr if none). */
    std::shared_ptr<const LoadedSample> getCurrentSample() const { return sampleHandoff.getLatest(); }

    /** Broadcasts (on the message thread) whenever the sample status changes. */
    juce::ChangeBroadcaster& getSampleChangeBroadcaster() noexcept { return sampleChanged; }

    SamplePlayer& getSamplePlayer() noexcept { return samplePlayer; }

    //==============================================================================
    // The selected part of the sample (dragged on the waveform). Only this part
    // is played and analysed. Times in seconds from the start of the file;
    // an end < 0 means "to the end of the file". Callable from any thread.
    struct Region { double startSeconds = 0.0, endSeconds = -1.0; };
    void   setRegion (Region newRegion) noexcept;
    Region getRegion() const noexcept { return { regionStart.load(), regionEnd.load() }; }

    //==============================================================================
    // Transcription (message thread unless stated otherwise)

    /** Analyses the selected region again now. */
    void startAnalysis();
    /** Analyses the selected region again after a short pause (call while the
        user drags the region handles, so we don't restart on every pixel). */
    void startAnalysisSoon();
    void cancelAnalysis();

    struct AnalysisStatus
    {
        AnalysisRunner::State state = AnalysisRunner::State::idle;
        double progress = 0.0;
        double analysisSeconds = 0.0;
        juce::String errorMessage;
        bool  scheduled = false;   // a re-analysis is about to start
    };
    AnalysisStatus getAnalysisStatus() const;

    /** The current notes (nullptr if none). */
    std::shared_ptr<const NoteSet> getNotes() const { return noteHandoff.getLatest(); }

    /** Broadcasts (message thread) when the notes or the analysis state change. */
    juce::ChangeBroadcaster& getNotesChangeBroadcaster() noexcept { return notesChanged; }

    TranscriptionSettings getTranscriptionSettings() const;
    /** Applies new settings. Notes update almost instantly (no re-analysis needed). */
    void setTranscriptionSettings (const TranscriptionSettings& newSettings);

    //==============================================================================
    // Playback of the notes (any thread)
    enum class PlaybackMode { original = 0, midi = 1, both = 2 };
    void setPlaybackMode (PlaybackMode mode) noexcept;
    PlaybackMode getPlaybackMode() const noexcept { return (PlaybackMode) playbackMode.load(); }

    /** Send the notes to the host as MIDI while playing (VST3 MIDI output). */
    void setMidiOutputEnabled (bool shouldSend) noexcept { midiPreview.setSendToHost (shouldSend); }
    bool isMidiOutputEnabled() const noexcept            { return midiPreview.isSendingToHost(); }

    /** Tempo used for MIDI files: the host's if it told us, else 120 BPM. */
    double getExportBpm() const noexcept;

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
    static constexpr int defaultEditorWidth  = 1100;
    static constexpr int defaultEditorHeight = 720;
    static constexpr int minEditorWidth      = 860;
    static constexpr int minEditorHeight     = 580;
    static constexpr int maxEditorWidth      = 3840;
    static constexpr int maxEditorHeight     = 2160;

    int  getEditorWidth()  const noexcept { return editorWidth.load(); }
    int  getEditorHeight() const noexcept { return editorHeight.load(); }
    void setEditorSize (int width, int height) noexcept;

    /** Bumped whenever the saved-state format changes, so newer versions of
        the plugin can still read projects saved by older versions.
        v1: editor size.  v2: + sample path, loop setting.  v3: + region.
        v4: + transcription settings, playback mode, MIDI output, notes. */
    static constexpr int stateVersion = 4;

private:
    void handleAsyncUpdate() override;   // applies finished loads (message thread)
    void timerCallback() override;       // frees replaced data, starts scheduled work (message thread)

    void onSampleReady();                                        // message thread
    void onAnalysisFinished (std::shared_ptr<const Analysis>);   // message thread
    void rebuildNotes();                                         // message thread
    void publishNotes (std::shared_ptr<const NoteSet> notes);    // message thread

    //==============================================================================
    // Host info: written by the audio thread, read by the UI thread.
    std::atomic<double> currentSampleRate { 0.0 };
    std::atomic<int>    currentBlockSize  { 0 };
    std::atomic<double> hostBpm           { 120.0 };
    std::atomic<bool>   hostBpmValid      { false };
    std::atomic<bool>   hostIsPlaying     { false };

    // Persisted with the project.
    std::atomic<double> regionStart { 0.0 };
    std::atomic<double> regionEnd   { -1.0 };
    std::atomic<int> editorWidth  { defaultEditorWidth };
    std::atomic<int> editorHeight { defaultEditorHeight };

    //==============================================================================
    // Sample loading
    RealtimeHandoff<LoadedSample> sampleHandoff;
    SamplePlayer                  samplePlayer;
    juce::ChangeBroadcaster       sampleChanged;

    /** Every load/clear gets a new number; a load whose number is no longer
        the latest has been superseded and is cancelled. */
    std::atomic<int>  loadGeneration { 0 };
    std::atomic<bool> shuttingDown   { false };

    /** A finished load (or a clear) waiting to be applied on the message thread. */
    struct PendingUpdate
    {
        bool         valid = false;
        int          generation = 0;
        LoadState    state = LoadState::empty;
        juce::File   file;
        juce::String errorMessage;
        std::shared_ptr<const LoadedSample> sample;
    };

    mutable juce::CriticalSection statusLock;   // never taken on the audio thread
    SampleStatus  status;                       // guarded by statusLock
    PendingUpdate pendingUpdate;                // guarded by statusLock

    juce::ThreadPool loaderPool { juce::ThreadPoolOptions{}.withThreadName ("SampleScribe loader")
                                                           .withNumberOfThreads (1) };

    //==============================================================================
    // Transcription
    AnalysisRunner                  analysisRunner;
    std::shared_ptr<const Analysis> currentAnalysis;     // message thread only
    RealtimeHandoff<NoteSet>        noteHandoff;
    MidiPreview                     midiPreview;
    juce::ChangeBroadcaster         notesChanged;
    std::atomic<int>                playbackMode { (int) PlaybackMode::original };

    // Message thread only
    bool   settingsDirty = false;           // notes need rebuilding with new settings
    double analysisDueTime = 0.0;           // > 0: start an analysis at this time (ms counter)

    // Guarded by statusLock (also read by getStateInformation, which may run on any thread)
    TranscriptionSettings settings;
    std::shared_ptr<const NoteSet> notesForState;

    /** Notes read from a saved project, waiting for their sample to finish loading. */
    struct RestoredNotes
    {
        bool valid = false;
        juce::File file;
        std::shared_ptr<const NoteSet> notes;
    };
    RestoredNotes restoredNotes;   // guarded by statusLock

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleScribeProcessor)
};
