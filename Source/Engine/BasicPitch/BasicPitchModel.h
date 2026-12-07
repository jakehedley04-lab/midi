#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "BasicPitchCNN.h"
#include "FrontEnd.h"

namespace BasicPitch
{

//==============================================================================
/** The raw output of the model for a whole piece of audio. Row-major, one row per frame. */
struct Posteriorgrams
{
    int numFrames = 0;
    std::vector<float> notes;      // [numFrames][88]   probability that a note is sounding
    std::vector<float> onsets;     // [numFrames][88]   probability that a note starts
    std::vector<float> contours;   // [numFrames][264]  pitch salience, 3 bins per semitone

    float note  (int frame, int key) const noexcept { return notes [(size_t) frame * numNotes + (size_t) key]; }
    float onset (int frame, int key) const noexcept { return onsets[(size_t) frame * numNotes + (size_t) key]; }
};

/** Everything the model needs, as raw bytes (embedded in the plugin binary). */
struct ModelAssets
{
    CNNWeights cnn;
    const void* frontEndData = nullptr;
    size_t frontEndSize = 0;
};

//==============================================================================
/**
    Runs Basic Pitch over audio of any length, exactly the way the official
    basic-pitch Python package does (basic_pitch/inference.py):

      * 3840 zeros (half the overlap) are put in front of the audio
      * the audio is cut into windows of 43844 samples, 36164 apart
        (the last window is padded with zeros)
      * every window goes through the front end and the CNN separately
      * the 15 frames at each edge of every window are thrown away and the
        rest are joined up, then trimmed to floor(length * 86 / 22050) frames

    Following the reference exactly means our results can be checked against
    it (see tools/ and the Phase 4 evaluation).
*/
class BasicPitchModel
{
public:
    /** Throws std::exception if the assets are invalid. */
    explicit BasicPitchModel (const ModelAssets& assets);

    /** Called with progress 0..1. Return false to cancel. */
    using ProgressCallback = std::function<bool (double progress)>;

    /** Runs the model on mono audio at 22050 Hz.
        The windows are independent, so up to `maxThreads` CPU cores work on
        them at once (the results are identical however many are used).
        `progress` is only ever called on the calling thread.
        Returns false if cancelled (the output is then incomplete). */
    bool run (const float* audio, int numSamples, Posteriorgrams& out, const ProgressCallback& progress,
              int maxThreads = 1);

    /** A sensible number of analysis threads for this computer: about half the
        cores (leaving the rest for the DAW), at most 6. */
    static int getDefaultNumThreads();

    /** Runs a single window (exactly samplesPerWindow samples) and returns all
        172 frames, without discarding the edges. Used by the tests. */
    void runWindow (const float* window, Posteriorgrams& out);

    /** Time in seconds of a frame, as basic-pitch's model_frames_to_time()
        computes it (it corrects for windows being slightly longer than the
        frames they keep). */
    static double frameToSeconds (int frame) noexcept;

    /** Number of frames run() returns for numSamples of 22050 Hz audio. */
    static int getNumOutputFrames (int numSamples) noexcept;

private:
    /** Everything one thread needs to process windows (the CNN keeps state). */
    struct Worker
    {
        std::unique_ptr<BasicPitchCNN> cnn;
        std::vector<float> features, window;
        Posteriorgrams result;
    };

    void runWindow (Worker& worker, const float* window, Posteriorgrams& out);
    void processWindow (Worker& worker, int windowIndex, const float* audio, int numSamples, Posteriorgrams& out);

    CNNWeights weights;
    FrontEnd frontEnd;
    std::vector<std::unique_ptr<Worker>> workers;   // workers[0] always exists
    std::vector<float> zeros;
};

} // namespace BasicPitch
