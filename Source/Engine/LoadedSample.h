#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <vector>

//==============================================================================
/**
    A decoded audio sample plus a few things worked out once when it loads.

    It is IMMUTABLE after creation: once built by the loader nobody changes it,
    so the audio thread, the UI and (later) the analysis thread can all read it
    at the same time without locks.
*/
struct LoadedSample
{
    juce::File file;                 // where it was loaded from
    juce::String formatName;         // e.g. "WAV file"
    double sampleRate = 0.0;         // the file's own sample rate
    int    numFileChannels = 0;      // channels in the file (before we keep max 2)

    /** The audio: 1 (mono) or 2 (stereo) channels, at `sampleRate`. */
    juce::AudioBuffer<float> audio;

    /** The non-silent part of the sample, in sample frames [trimStart, trimEnd).
        Leading/trailing silence lies outside it. Analysis works on this range
        and reports times relative to the start of the file. */
    int  trimStart = 0;
    int  trimEnd   = 0;
    bool isSilent  = false;          // true if the whole file is (near) silent

    float peakLevel = 0.0f;          // highest absolute sample value

    /** Waveform overview for drawing: min/max of every `overviewBucketSize`
        frames (all channels combined). */
    static constexpr int overviewBucketSize = 64;
    std::vector<float> overviewMin, overviewMax;

    int    getNumFrames() const noexcept      { return audio.getNumSamples(); }
    double getLengthSeconds() const noexcept  { return sampleRate > 0.0 ? getNumFrames() / sampleRate : 0.0; }

    //==============================================================================
    /** The part of the sample the user selected (by dragging the waveform's
        edges), in sample frames [start, end). `endSeconds` < 0 means "to the
        end". Always returns a valid, non-empty range. Real-time safe. */
    struct FrameRange { int start = 0, end = 0; int length() const noexcept { return end - start; } };

    FrameRange getRegionFrames (double startSeconds, double endSeconds) const noexcept
    {
        const int n = getNumFrames();
        if (n <= 0)
            return {};

        int start = juce::jlimit (0, n - 1, (int) std::round (startSeconds * sampleRate));
        int end   = endSeconds < 0.0 ? n
                                     : juce::jlimit (0, n, (int) std::round (endSeconds * sampleRate));
        if (end <= start)
            end = juce::jmin (n, start + 1);
        return { start, end };
    }
};
