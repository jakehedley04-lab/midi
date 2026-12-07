#include "AnalysisJob.h"
#include "Engine/ModelAssets.h"

AnalysisRunner::AnalysisRunner() = default;

AnalysisRunner::~AnalysisRunner()
{
    shuttingDown.store (true);
    ++generation;                      // makes a running analysis cancel itself
    pool.removeAllJobs (true, 20000);
    cancelPendingUpdate();
}

AnalysisRunner::Status AnalysisRunner::getStatus() const
{
    const juce::ScopedLock sl (lock);
    auto s = status;
    if (s.state == State::running)
        s.progress = progress.load();
    return s;
}

void AnalysisRunner::setState (int gen, State newState, const juce::String& error)
{
    {
        const juce::ScopedLock sl (lock);
        if (gen != generation.load())
            return;   // superseded: a newer analysis owns the status
        status.state = newState;
        status.errorMessage = error;
    }
    triggerAsyncUpdate();
}

void AnalysisRunner::start (std::shared_ptr<const LoadedSample> sample, double regionStartSeconds, double regionEndSeconds)
{
    const int gen = ++generation;      // cancels anything older
    progress.store (0.0);
    {
        const juce::ScopedLock sl (lock);
        status = {};
        status.state = State::running;
        pendingResult = nullptr;
    }
    triggerAsyncUpdate();

    if (sample == nullptr)
    {
        setState (gen, State::failed, "No sample loaded.");
        return;
    }

    pool.addJob ([this, gen, sample = std::move (sample), regionStartSeconds, regionEndSeconds]
    {
        auto shouldContinue = [this, gen] (double p)
        {
            if (generation.load() != gen || shuttingDown.load())
                return false;
            progress.store (p);
            return true;
        };

        if (! shouldContinue (0.0))
            return;

        try
        {
            if (transcriber == nullptr)
                transcriber = std::make_unique<Transcriber> (getEmbeddedModelAssets());

            auto result = std::make_shared<Analysis>();
            if (! transcriber->analyse (*sample, regionStartSeconds, regionEndSeconds, *result, shouldContinue))
                return;   // cancelled: whoever cancelled has set the status

            {
                const juce::ScopedLock sl (lock);
                if (gen != generation.load())
                    return;
                pendingResult      = std::move (result);
                pendingGeneration  = gen;
                status.state       = State::finished;
                status.analysisSeconds = pendingResult->analysisSeconds;
            }
            triggerAsyncUpdate();
        }
        catch (const std::exception& e)
        {
            setState (gen, State::failed, juce::String ("The analysis failed: ") + e.what());
        }
        catch (...)
        {
            setState (gen, State::failed, "The analysis failed.");
        }
    });
}

void AnalysisRunner::cancel()
{
    ++generation;   // the running job sees this and stops
    {
        const juce::ScopedLock sl (lock);
        if (status.state == State::running)
            status.state = State::cancelled;
        pendingResult = nullptr;
    }
    triggerAsyncUpdate();
}

void AnalysisRunner::handleAsyncUpdate()
{
    std::shared_ptr<const Analysis> result;
    {
        const juce::ScopedLock sl (lock);
        if (pendingResult != nullptr && pendingGeneration == generation.load())
            result = pendingResult;
        pendingResult = nullptr;
    }

    if (result != nullptr && onFinished)
        onFinished (result);

    if (onStatusChanged)
        onStatusChanged();
}
