#include "SampleLoader.h"
#include <cmath>

namespace SampleLoader
{

namespace
{
    /** One manager per call: AudioFormatManager isn't designed to be shared
        across threads, and creating one is cheap. */
    void registerFormats (juce::AudioFormatManager& fm)
    {
        fm.registerBasicFormats();   // WAV, AIFF, FLAC, Ogg Vorbis, MP3 (see CMake flags)
    }

    Result failure (const juce::String& message)
    {
        Result r;
        r.errorMessage = message;
        return r;
    }

    Result cancelled()
    {
        Result r;
        r.wasCancelled = true;
        return r;
    }
}

//==============================================================================
juce::String getSupportedWildcard()
{
    juce::AudioFormatManager fm;
    registerFormats (fm);
    return fm.getWildcardForAllFormats();
}

bool isSupportedFile (const juce::File& file)
{
    juce::AudioFormatManager fm;
    registerFormats (fm);
    return fm.findFormatForFileExtension (file.getFileExtension()) != nullptr;
}

//==============================================================================
Result loadFile (const juce::File& file, const std::function<bool()>& shouldCancel)
{
    if (! file.existsAsFile())
        return failure ("File not found:\n" + file.getFullPathName());

    juce::AudioFormatManager fm;
    registerFormats (fm);

    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr)
        return failure ("Couldn't read \"" + file.getFileName()
                        + "\".\nIt may be damaged, or not a WAV/AIFF/FLAC/MP3/OGG file.");

    if (reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0 || reader->numChannels == 0)
        return failure ("\"" + file.getFileName() + "\" contains no audio.");

    const double lengthSeconds = (double) reader->lengthInSamples / reader->sampleRate;
    if (lengthSeconds > maxLengthSeconds)
        return failure ("\"" + file.getFileName() + "\" is too long ("
                        + juce::String (lengthSeconds / 60.0, 1) + " min). The maximum is "
                        + juce::String ((int) (maxLengthSeconds / 60.0)) + " minutes.");

    auto sample = std::make_shared<LoadedSample>();
    sample->file            = file;
    sample->formatName      = reader->getFormatName();
    sample->sampleRate      = reader->sampleRate;
    sample->numFileChannels = (int) reader->numChannels;

    // Keep mono as mono, otherwise keep the first two channels (stereo).
    const int numChannels = juce::jmin (2, (int) reader->numChannels);
    const int numFrames   = (int) reader->lengthInSamples;
    sample->audio.setSize (numChannels, numFrames);
    sample->audio.clear();

    // Decode in chunks so a cancel request is noticed quickly.
    constexpr int chunkSize = 1 << 16;
    for (int pos = 0; pos < numFrames; pos += chunkSize)
    {
        if (shouldCancel && shouldCancel())
            return cancelled();

        const int num = juce::jmin (chunkSize, numFrames - pos);
        float* dest[2] = { sample->audio.getWritePointer (0, pos),
                           numChannels > 1 ? sample->audio.getWritePointer (1, pos) : nullptr };

        if (! reader->read (dest, numChannels, (juce::int64) pos, num))
            return failure ("Error while decoding \"" + file.getFileName() + "\".");
    }

    // Guard against corrupt files producing NaN/inf, which would blow up
    // playback and analysis alike.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* data = sample->audio.getWritePointer (ch);
        for (int i = 0; i < numFrames; ++i)
            if (! std::isfinite (data[i]))
                data[i] = 0.0f;
    }

    if (shouldCancel && shouldCancel())
        return cancelled();

    sample->peakLevel = sample->audio.getMagnitude (0, numFrames);
    findNonSilentRange (sample->audio, sample->sampleRate,
                        sample->trimStart, sample->trimEnd, sample->isSilent);
    buildOverview (*sample);

    Result r;
    r.sample = std::move (sample);
    return r;
}

//==============================================================================
void findNonSilentRange (const juce::AudioBuffer<float>& audio, double sampleRate,
                         int& startFrame, int& endFrame, bool& isSilent,
                         float thresholdDb, double padSeconds)
{
    const int numFrames   = audio.getNumSamples();
    const int numChannels = audio.getNumChannels();

    startFrame = 0;
    endFrame   = numFrames;
    isSilent   = true;

    if (numFrames == 0 || numChannels == 0 || sampleRate <= 0.0)
        return;

    // RMS of each 10 ms window (all channels together).
    const int windowSize = juce::jmax (1, (int) std::round (sampleRate * 0.010));
    const int numWindows = (numFrames + windowSize - 1) / windowSize;
    std::vector<float> windowRms ((size_t) numWindows, 0.0f);

    float loudest = 0.0f;
    for (int w = 0; w < numWindows; ++w)
    {
        const int start = w * windowSize;
        const int len   = juce::jmin (windowSize, numFrames - start);

        double sumSquares = 0.0;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float* data = audio.getReadPointer (ch, start);
            for (int i = 0; i < len; ++i)
                sumSquares += (double) data[i] * data[i];
        }

        windowRms[(size_t) w] = (float) std::sqrt (sumSquares / (double) (len * numChannels));
        loudest = juce::jmax (loudest, windowRms[(size_t) w]);
    }

    // Anything quieter than -100 dBFS overall is treated as digital silence.
    // (Written as a plain number: JUCE's decibelsToGain() treats -100 dB as
    // "minus infinity" and would return 0.)
    constexpr float silenceFloor = 1.0e-5f;   // = -100 dBFS
    if (loudest < silenceFloor)
        return;

    isSilent = false;
    const float threshold = loudest * juce::Decibels::decibelsToGain (thresholdDb);

    int firstLoud = 0;
    while (firstLoud < numWindows && windowRms[(size_t) firstLoud] < threshold)
        ++firstLoud;

    int lastLoud = numWindows - 1;
    while (lastLoud > firstLoud && windowRms[(size_t) lastLoud] < threshold)
        --lastLoud;

    const int pad = (int) std::round (padSeconds * sampleRate);
    startFrame = juce::jmax (0, firstLoud * windowSize - pad);
    endFrame   = juce::jmin (numFrames, (lastLoud + 1) * windowSize + pad);
}

//==============================================================================
void buildOverview (LoadedSample& sample)
{
    const int numFrames   = sample.getNumFrames();
    const int numChannels = sample.audio.getNumChannels();
    const int bucket      = LoadedSample::overviewBucketSize;
    const int numBuckets  = (numFrames + bucket - 1) / bucket;

    sample.overviewMin.assign ((size_t) numBuckets, 0.0f);
    sample.overviewMax.assign ((size_t) numBuckets, 0.0f);

    for (int b = 0; b < numBuckets; ++b)
    {
        const int start = b * bucket;
        const int len   = juce::jmin (bucket, numFrames - start);

        float lo = 0.0f, hi = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto range = juce::FloatVectorOperations::findMinAndMax (
                                   sample.audio.getReadPointer (ch, start), len);
            lo = juce::jmin (lo, range.getStart());
            hi = juce::jmax (hi, range.getEnd());
        }

        sample.overviewMin[(size_t) b] = lo;
        sample.overviewMax[(size_t) b] = hi;
    }
}

} // namespace SampleLoader
