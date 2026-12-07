#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include "Engine/LoadedSample.h"

//==============================================================================
/**
    Plays the original sample inside the plugin.

    * Real-time safe: render() never allocates, locks or touches files.
    * Plays the sample at the correct pitch whatever the host's sample rate,
      using cubic (Catmull-Rom) interpolation.
    * Short fades on start/stop so there are no clicks.

    Threading:
      * requestPlay(), requestStop(), setLooping() and the getters may be called
        from any thread (they only touch atomics).
      * prepare() and render() are called from the audio side only.
*/
class SamplePlayer
{
public:
    SamplePlayer() = default;

    /** Called from prepareToPlay(). */
    void prepare (double hostSampleRate) noexcept;

    //==============================================================================
    // Control (any thread)
    void requestPlay() noexcept  { pendingCommand.store (Command::play); }
    void requestStop() noexcept  { pendingCommand.store (Command::stop); }
    void setLooping (bool shouldLoop) noexcept { looping.store (shouldLoop); }

    bool isLooping() const noexcept { return looping.load(); }

    /** True while sound is being produced (or a play request is pending). */
    bool isPlaying() const noexcept
    {
        const auto cmd = pendingCommand.load();
        if (cmd == Command::play) return true;
        if (cmd == Command::stop) return false;
        return playingForUi.load();
    }

    /** Playback position in frames of the sample (for drawing the playhead). */
    double getPositionFrames() const noexcept { return positionForUi.load(); }

    /** Volume of the original sample, 0..1 (any thread). Changes are smoothed.
        The transport keeps running at volume 0, so the MIDI preview can follow it. */
    void setVolume (float newVolume) noexcept { volumeTarget.store (newVolume); }

    //==============================================================================
    /** Which part of the sample each stretch of the last rendered block played.
        Normally one segment per block; more when a loop wrapped around inside
        the block. The MIDI preview uses this to stay exactly in sync. */
    struct Segment
    {
        int    startSample = 0;      // offset in the output block
        int    numSamples  = 0;
        double startFrame  = 0.0;    // position in the sample at startSample (sample frames)
        bool   isNewPass   = false;  // playback (re)started here: from Play, or a loop wrap
    };
    static constexpr int maxSegments = 64;

    /** Audio thread, after render(): the segments of the last block. */
    int getNumSegments() const noexcept                 { return numSegments; }
    const Segment& getSegment (int index) const noexcept { return segments[(size_t) index]; }

    /** Audio thread, after render(): true if the transport is still running. */
    bool isActive() const noexcept { return playing; }

    /** Audio thread: sample frames advanced per output sample. */
    double getFramesPerOutputSample() const noexcept { return currentStep; }

    //==============================================================================
    /** Audio thread: ADDS the sample's sound into `output` for this block.
        `sample` is the currently published sample (may be nullptr).
        Only the selected region [regionStartSeconds, regionEndSeconds) is
        played (regionEndSeconds < 0 = to the end); looping repeats the region. */
    void render (const LoadedSample* sample, double regionStartSeconds, double regionEndSeconds,
                 juce::AudioBuffer<float>& output, int startSample, int numSamples) noexcept;

private:
    enum class Command { none, play, stop };

    void handleCommands (const LoadedSample* sample, int regionStartFrame) noexcept;
    void beginSegment (int outputIndex, bool newPass) noexcept;
    void endSegment (int outputIndex) noexcept;
    static float readInterpolated (const float* data, int numFrames, double position) noexcept;

    // Shared with other threads
    std::atomic<Command> pendingCommand { Command::none };
    std::atomic<bool>    looping        { false };
    std::atomic<bool>    playingForUi   { false };
    std::atomic<double>  positionForUi  { 0.0 };
    std::atomic<float>   volumeTarget   { 1.0f };

    // Audio-thread-only state
    double hostRate      = 44100.0;
    const LoadedSample* currentSample = nullptr;
    double readPosition  = 0.0;     // in sample frames, fractional
    bool   playing       = false;
    float  gain          = 0.0f;    // current fade gain
    float  gainTarget    = 0.0f;
    float  gainStep      = 0.0f;    // per-sample change during a fade
    float  volume        = 1.0f;    // smoothed user volume
    bool   startedThisBlock = false;
    double currentStep   = 1.0;

    std::array<Segment, maxSegments> segments {};
    int  numSegments = 0;
    bool segmentOpen = false;

    static constexpr double fadeInSeconds  = 0.002;
    static constexpr double fadeOutSeconds = 0.010;

    JUCE_DECLARE_NON_COPYABLE (SamplePlayer)
};
