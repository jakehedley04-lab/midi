#include "SamplePlayer.h"
#include <cmath>

void SamplePlayer::prepare (double hostSampleRate) noexcept
{
    hostRate = hostSampleRate > 0.0 ? hostSampleRate : 44100.0;
}

//==============================================================================
void SamplePlayer::handleCommands (const LoadedSample* sample, int regionStartFrame) noexcept
{
    // A different sample was loaded: stop at once and rewind. (We can't fade
    // the old one out - it may be freed as soon as we stop referencing it.)
    if (sample != currentSample)
    {
        currentSample = sample;
        playing       = false;
        readPosition  = 0.0;
        gain = gainTarget = gainStep = 0.0f;
    }

    auto command = pendingCommand.load();

    if (command == Command::play && currentSample != nullptr && currentSample->getNumFrames() > 0)
    {
        playing      = true;
        startedThisBlock = true;
        readPosition = (double) regionStartFrame;   // play from the start of the selection
        gain         = 0.0f;
        gainTarget   = 1.0f;
        gainStep     = (float) (1.0 / (fadeInSeconds * hostRate));
    }
    else if (command == Command::stop && playing)
    {
        gainTarget = 0.0f;
        gainStep   = (float) (1.0 / (fadeOutSeconds * hostRate));
    }

    if (command != Command::none)
    {
        // Publish the new state for the UI first, then clear the command -
        // unless the UI sent another command meanwhile (handled next block).
        playingForUi.store (playing && gainTarget > 0.0f);
        pendingCommand.compare_exchange_strong (command, Command::none);
    }
}

//==============================================================================
float SamplePlayer::readInterpolated (const float* data, int numFrames, double position) noexcept
{
    // Catmull-Rom cubic interpolation between the 4 samples around `position`.
    const int   i1 = (int) position;
    const float t  = (float) (position - (double) i1);

    auto at = [data, numFrames] (int i) noexcept
    {
        return (i >= 0 && i < numFrames) ? data[i] : 0.0f;
    };

    const float y0 = at (i1 - 1), y1 = at (i1), y2 = at (i1 + 1), y3 = at (i1 + 2);

    const float a = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
    const float b =         y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c = -0.5f * y0             + 0.5f * y2;
    return ((a * t + b) * t + c) * t + y1;
}

void SamplePlayer::render (const LoadedSample* sample, double regionStartSeconds, double regionEndSeconds,
                           juce::AudioBuffer<float>& output, int startSample, int numSamples) noexcept
{
    numSegments = 0;
    segmentOpen = false;
    startedThisBlock = false;

    const auto region = sample != nullptr ? sample->getRegionFrames (regionStartSeconds, regionEndSeconds)
                                          : LoadedSample::FrameRange{};
    handleCommands (sample, region.start);

    // Volume changes are ramped across the block (no clicks when switching modes).
    const float targetVolume = juce::jlimit (0.0f, 1.0f, volumeTarget.load());
    const float volumeStart  = volume;
    const float volumeStep   = numSamples > 0 ? (targetVolume - volumeStart) / (float) numSamples : 0.0f;
    volume = targetVolume;

    if (! playing || currentSample == nullptr)
    {
        playingForUi.store (false);
        return;
    }

    const int    numFrames      = currentSample->getNumFrames();
    const double regionStart    = (double) region.start;
    const double regionEnd      = (double) region.end;
    const int    srcChannels    = currentSample->audio.getNumChannels();
    const int    outChannels    = output.getNumChannels();
    const double step           = currentSample->sampleRate / hostRate;  // resampling ratio
    const bool   shouldLoop     = looping.load();
    const float* src[2]         = { currentSample->audio.getReadPointer (0),
                                    currentSample->audio.getReadPointer (srcChannels > 1 ? 1 : 0) };
    currentStep = step;

    beginSegment (0, startedThisBlock);

    int i = 0;
    for (; i < numSamples; ++i)
    {
        // The user may drag the selection while it plays: if the start moved
        // past the playhead, jump to the new start.
        if (readPosition < regionStart)
        {
            readPosition = regionStart;
            beginSegment (i, true);
        }

        if (readPosition >= regionEnd)
        {
            if (shouldLoop)
            {
                readPosition = regionStart + std::fmod (readPosition - regionStart, regionEnd - regionStart);
                beginSegment (i, true);
            }
            else
            {
                playing = false;
                break;
            }
        }

        // Fade in/out
        if (! juce::exactlyEqual (gain, gainTarget))
        {
            gain = gain < gainTarget ? juce::jmin (gainTarget, gain + gainStep)
                                     : juce::jmax (gainTarget, gain - gainStep);
            if (gain <= 0.0f && gainTarget <= 0.0f)
            {
                playing = false;
                break;
            }
        }

        const float g     = gain * (volumeStart + volumeStep * (float) i);
        const float left  = readInterpolated (src[0], numFrames, readPosition) * g;
        const float right = readInterpolated (src[1], numFrames, readPosition) * g;

        if (outChannels == 1)
            output.addSample (0, startSample + i, 0.5f * (left + right));
        else
        {
            output.addSample (0, startSample + i, left);
            output.addSample (1, startSample + i, right);
        }

        readPosition += step;
    }

    endSegment (i);
    playingForUi.store (playing);
    positionForUi.store (readPosition);
}

//==============================================================================
void SamplePlayer::beginSegment (int outputIndex, bool newPass) noexcept
{
    if (segmentOpen)
    {
        auto& open = segments[(size_t) numSegments];
        if (open.startSample == outputIndex)
        {
            // Nothing was played in the open segment yet: just move it.
            open.startFrame = readPosition;
            open.isNewPass  = open.isNewPass || newPass;
            return;
        }
        endSegment (outputIndex);
    }

    if (numSegments >= maxSegments)
        return;   // (only possible with a tiny looped region and a huge block)

    auto& seg = segments[(size_t) numSegments];
    seg.startSample = outputIndex;
    seg.numSamples  = 0;
    seg.startFrame  = readPosition;
    seg.isNewPass   = newPass;
    segmentOpen = true;
}

void SamplePlayer::endSegment (int outputIndex) noexcept
{
    if (! segmentOpen)
        return;

    segmentOpen = false;
    auto& seg = segments[(size_t) numSegments];
    seg.numSamples = outputIndex - seg.startSample;
    if (seg.numSamples > 0)
        ++numSegments;
}
