#pragma once

#include <functional>
#include <memory>

#include "LoadedSample.h"
#include "NoteEvent.h"
#include "BasicPitch/BasicPitchModel.h"
#include "BasicPitch/NoteCreation.h"

//==============================================================================
/** The user-facing knobs that turn model output into notes.
    Changing these does not need the model to run again. */
struct TranscriptionSettings
{
    /** 0..1. Higher finds more (and quieter) notes. = 1 - frame threshold. Basic Pitch default 0.7. */
    double noteSensitivity  = 0.7;
    /** 0..1. Higher splits repeated notes more readily. = 1 - onset threshold. Default 0.5. */
    double splitSensitivity = 0.5;
    /** Notes shorter than this are dropped. Basic Pitch default 127.7 ms. */
    double minNoteLengthMs  = 127.7;

    static constexpr double minNoteLengthMinMs = 10.0;
    static constexpr double minNoteLengthMaxMs = 500.0;

    bool operator== (const TranscriptionSettings& o) const noexcept
    {
        return juce::exactlyEqual (noteSensitivity, o.noteSensitivity)
               && juce::exactlyEqual (splitSensitivity, o.splitSensitivity)
               && juce::exactlyEqual (minNoteLengthMs, o.minNoteLengthMs);
    }
    bool operator!= (const TranscriptionSettings& o) const noexcept { return ! (*this == o); }
};

//==============================================================================
/** The expensive part of a transcription: the model's output for one region of
    one sample. Kept so the settings can be changed instantly afterwards. */
struct Analysis
{
    BasicPitch::Posteriorgrams posteriorgrams;
    double regionStartSeconds = 0.0;   // where the analysed audio starts in the file
    double regionEndSeconds   = 0.0;   // where it ends
    double analysisSeconds    = 0.0;   // how long the analysis took (for display)
};

//==============================================================================
/**
    Sample -> notes. Not tied to the plugin: Phase 4's command-line evaluation
    tool uses this same class.

    Usage (on a background thread):
        Transcriber t (assets);
        Analysis a;
        if (t.analyse (sample, regionStart, regionEnd, a, progress))
            NoteList notes = Transcriber::makeNotes (a, settings);
*/
class Transcriber
{
public:
    /** Throws std::exception if the model data is invalid. */
    explicit Transcriber (const BasicPitch::ModelAssets& assets);

    /** Progress 0..1; return false to cancel. */
    using ProgressCallback = std::function<bool (double)>;

    /** Runs the model over [regionStartSeconds, regionEndSeconds) of the sample
        (regionEndSeconds < 0 = to the end). Returns false if cancelled. */
    bool analyse (const LoadedSample& sample, double regionStartSeconds, double regionEndSeconds,
                  Analysis& out, const ProgressCallback& progress);

    /** Same, for mono audio already at any sample rate (used by tests and tools).
        Times in the result are relative to the start of `audio`. */
    bool analyseMono (const float* audio, int numSamples, double sampleRate,
                      Analysis& out, const ProgressCallback& progress);

    /** Turns an analysis into notes (fast; call again whenever the settings change).
        Notes are sorted by start time, then pitch. */
    static NoteList makeNotes (const Analysis& analysis, const TranscriptionSettings& settings);

    /** The note-creation parameters basic-pitch would use for these settings. */
    static BasicPitch::NoteCreationParams toParams (const TranscriptionSettings& settings) noexcept;

private:
    BasicPitch::BasicPitchModel model;
};
