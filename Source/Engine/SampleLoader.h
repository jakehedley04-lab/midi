#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <functional>
#include <memory>
#include "LoadedSample.h"

//==============================================================================
/**
    Decodes audio files into LoadedSample objects.

    Designed to run on a BACKGROUND thread (it reads files and allocates
    memory, which must never happen on the audio thread). Loading can be
    cancelled part-way through via the `shouldCancel` callback.

    Supported: WAV, AIFF, FLAC, Ogg Vorbis, MP3.
*/
namespace SampleLoader
{
    /** Longest sample we accept. Samples are meant to be short; this also
        protects against accidentally loading a whole album into memory. */
    constexpr double maxLengthSeconds = 5.0 * 60.0;

    struct Result
    {
        std::shared_ptr<const LoadedSample> sample;  // nullptr on failure/cancel
        juce::String errorMessage;                   // human-readable, empty on success
        bool wasCancelled = false;
    };

    /** Loads and prepares a sample. Thread-safe (each call uses its own decoder). */
    Result loadFile (const juce::File& file, const std::function<bool()>& shouldCancel);

    /** File patterns for the Browse dialog, e.g. "*.wav;*.aif;...". */
    juce::String getSupportedWildcard();

    /** True if the file's extension is one we can decode. */
    bool isSupportedFile (const juce::File& file);

    //==============================================================================
    // Helpers (public so the analysis code and tests can reuse them)

    /** Finds the non-silent region: from the first to the last 10 ms window
        whose RMS is within `thresholdDb` of the loudest point, padded by
        `padSeconds` on each side. */
    void findNonSilentRange (const juce::AudioBuffer<float>& audio, double sampleRate,
                             int& startFrame, int& endFrame, bool& isSilent,
                             float thresholdDb = -60.0f, double padSeconds = 0.010);

    /** Fills the min/max waveform overview of `sample`. */
    void buildOverview (LoadedSample& sample);
}
