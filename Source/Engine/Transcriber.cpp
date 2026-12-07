#include "Transcriber.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "Resampler.h"

namespace
{
    constexpr double minimumNoteSeconds = 0.010;
}

Transcriber::Transcriber (const BasicPitch::ModelAssets& assets)
    : model (assets)
{
}

BasicPitch::NoteCreationParams Transcriber::toParams (const TranscriptionSettings& s) noexcept
{
    BasicPitch::NoteCreationParams p;
    p.frameThreshold      = 1.0 - std::clamp (s.noteSensitivity, 0.0, 1.0);
    p.onsetThreshold      = 1.0 - std::clamp (s.splitSensitivity, 0.0, 1.0);
    p.minNoteLengthFrames = BasicPitch::millisecondsToFrames (
        std::clamp (s.minNoteLengthMs, TranscriptionSettings::minNoteLengthMinMs, TranscriptionSettings::minNoteLengthMaxMs));
    return p;
}

bool Transcriber::analyse (const LoadedSample& sample, double regionStartSeconds, double regionEndSeconds,
                           Analysis& out, const ProgressCallback& progress)
{
    const auto range = sample.getRegionFrames (regionStartSeconds, regionEndSeconds);
    const int numChannels = sample.audio.getNumChannels();
    if (range.length() <= 0 || numChannels <= 0)
        return analyseMono (nullptr, 0, sample.sampleRate, out, progress);

    // Mix to mono the same way librosa does (average of the channels).
    std::vector<float> mono ((size_t) range.length(), 0.0f);
    const float gain = 1.0f / (float) numChannels;
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* src = sample.audio.getReadPointer (ch, range.start);
        for (int i = 0; i < range.length(); ++i)
            mono[(size_t) i] += src[i] * gain;
    }

    if (! analyseMono (mono.data(), range.length(), sample.sampleRate, out, progress))
        return false;

    out.regionStartSeconds = range.start / sample.sampleRate;
    out.regionEndSeconds   = range.end / sample.sampleRate;
    return true;
}

bool Transcriber::analyseMono (const float* audio, int numSamples, double sampleRate,
                               Analysis& out, const ProgressCallback& progress)
{
    const auto startTime = std::chrono::steady_clock::now();

    out = {};
    out.regionEndSeconds = sampleRate > 0.0 ? numSamples / sampleRate : 0.0;

    // 1. Convert to 22050 Hz (first 10% of the progress bar).
    std::vector<float> resampled;
    const bool resampledOk = Resampler::resample (audio, numSamples, sampleRate, BasicPitch::sampleRate, resampled,
                                                  [&] (double p) { return ! progress || progress (0.1 * p); });
    if (! resampledOk)
        return false;

    // 2. Run the model (the remaining 90%).
    const bool ranOk = model.run (resampled.data(), (int) resampled.size(), out.posteriorgrams,
                                  [&] (double p) { return ! progress || progress (0.1 + 0.9 * p); },
                                  BasicPitch::BasicPitchModel::getDefaultNumThreads());
    if (! ranOk)
        return false;

    out.analysisSeconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - startTime).count();
    return true;
}

NoteList Transcriber::makeNotes (const Analysis& analysis, const TranscriptionSettings& settings)
{
    const auto& pg = analysis.posteriorgrams;
    const auto frameNotes = BasicPitch::createNotes (pg, toParams (settings));

    NoteList notes;
    notes.reserve (frameNotes.size());

    for (const auto& fn : frameNotes)
    {
        NoteEvent e;
        e.startSeconds = analysis.regionStartSeconds + BasicPitch::BasicPitchModel::frameToSeconds (fn.startFrame);
        e.endSeconds   = analysis.regionStartSeconds + BasicPitch::BasicPitchModel::frameToSeconds (fn.endFrame);
        e.endSeconds   = std::min (e.endSeconds, analysis.regionEndSeconds);
        if (e.endSeconds <= e.startSeconds)
            continue;

        e.pitch    = fn.pitch;
        e.velocity = (float) std::clamp (fn.amplitude, 0.0, 1.0);   // basic-pitch: velocity = 127 * amplitude

        // Confidence: how strongly the model saw the note sounding (its mean
        // probability) and starting (the strongest onset near its start).
        const int key = fn.pitch - BasicPitch::midiOffset;
        float onsetPeak = 0.0f;
        for (int t = std::max (0, fn.startFrame - 1); t <= std::min (pg.numFrames - 1, fn.startFrame + 1); ++t)
            onsetPeak = std::max (onsetPeak, pg.onset (t, key));
        e.confidence = (float) std::clamp (0.5 * fn.amplitude + 0.5 * (double) onsetPeak, 0.0, 1.0);

        notes.push_back (e);
    }

    // MIDI can't hold two overlapping notes of the same pitch (the first
    // note-off would end both). Where that happens, end the earlier note where
    // the later one starts; if that leaves almost nothing, merge the two.
    std::sort (notes.begin(), notes.end(), [] (const NoteEvent& a, const NoteEvent& b)
    {
        if (a.pitch != b.pitch) return a.pitch < b.pitch;
        return a.startSeconds < b.startSeconds;
    });

    NoteList cleaned;
    cleaned.reserve (notes.size());
    for (const auto& n : notes)
    {
        if (! cleaned.empty() && cleaned.back().pitch == n.pitch && n.startSeconds < cleaned.back().endSeconds)
        {
            auto& prev = cleaned.back();
            if (n.startSeconds - prev.startSeconds < minimumNoteSeconds)
            {
                prev.endSeconds = std::max (prev.endSeconds, n.endSeconds);
                prev.velocity   = std::max (prev.velocity, n.velocity);
                prev.confidence = std::max (prev.confidence, n.confidence);
                continue;
            }
            prev.endSeconds = n.startSeconds;
        }
        cleaned.push_back (n);
    }
    notes.swap (cleaned);

    std::sort (notes.begin(), notes.end(), [] (const NoteEvent& a, const NoteEvent& b)
    {
        if (a.startSeconds < b.startSeconds) return true;
        if (b.startSeconds < a.startSeconds) return false;
        return a.pitch < b.pitch;
    });
    return notes;
}
