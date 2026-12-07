#pragma once

#include <juce_events/juce_events.h>
#include <atomic>
#include <functional>
#include <memory>

#include "Engine/LoadedSample.h"
#include "Engine/Transcriber.h"

//==============================================================================
/**
    Runs transcriptions on a background thread, one at a time.

    * start() begins analysing a sample region; any analysis already running is
      cancelled (it notices within a fraction of a second).
    * cancel() stops the current analysis.
    * When an analysis finishes, `onFinished` is called on the MESSAGE thread
      with the result (never for a cancelled or superseded analysis).

    The model is loaded once, on the analysis thread, the first time it's needed.

    Threading: start(), cancel(), getStatus() may be called from any non-audio
    thread. Never call anything here from the audio thread.
*/
class AnalysisRunner : private juce::AsyncUpdater
{
public:
    AnalysisRunner();
    ~AnalysisRunner() override;

    enum class State { idle, running, finished, cancelled, failed };

    struct Status
    {
        State  state = State::idle;
        double progress = 0.0;          // 0..1 while running
        double analysisSeconds = 0.0;   // when finished
        juce::String errorMessage;      // when failed
    };
    Status getStatus() const;

    void start (std::shared_ptr<const LoadedSample> sample, double regionStartSeconds, double regionEndSeconds);
    void cancel();

    /** Message thread. Called when an analysis completes successfully. */
    std::function<void (std::shared_ptr<const Analysis>)> onFinished;
    /** Message thread. Called whenever the status changes state (not on every progress step). */
    std::function<void()> onStatusChanged;

private:
    void handleAsyncUpdate() override;
    void setState (int generation, State newState, const juce::String& error = {});

    std::atomic<int>    generation { 0 };
    std::atomic<double> progress   { 0.0 };
    std::atomic<bool>   shuttingDown { false };

    mutable juce::CriticalSection lock;               // guards the members below (never on the audio thread)
    Status status;
    std::shared_ptr<const Analysis> pendingResult;    // finished, waiting for the message thread
    int pendingGeneration = -1;

    std::unique_ptr<Transcriber> transcriber;         // used only on the analysis thread

    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("SampleScribe analysis")
                                                     .withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE (AnalysisRunner)
};
