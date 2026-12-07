#include "BasicPitchModel.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <thread>

namespace BasicPitch
{

namespace
{
    constexpr int edgeFrames    = overlapFrames / 2;                    // 15 frames dropped each side
    constexpr int keptPerWindow = framesPerWindow - 2 * edgeFrames;     // 142
    constexpr int prependZeros  = overlapSamples / 2;                   // 3840
}

BasicPitchModel::BasicPitchModel (const ModelAssets& assets)
    : weights (assets.cnn)
{
    if (! frontEnd.loadConstants (assets.frontEndData, assets.frontEndSize))
        throw std::runtime_error ("invalid front-end constants");

    zeros.assign ((size_t) numContourBins * numHarmonics, 0.0f);

    auto first = std::make_unique<Worker>();
    first->cnn = std::make_unique<BasicPitchCNN> (weights);   // throws if the weights are bad
    workers.push_back (std::move (first));
}

int BasicPitchModel::getDefaultNumThreads()
{
    const int cores = (int) std::thread::hardware_concurrency();
    return std::clamp (cores / 2, 1, 6);
}

int BasicPitchModel::getNumOutputFrames (int numSamples) noexcept
{
    // basic-pitch: int(np.floor(audio_original_length * (ANNOTATIONS_FPS / AUDIO_SAMPLE_RATE)))
    return (int) std::floor ((double) numSamples * ((double) framesPerSecondInt / sampleRate));
}

double BasicPitchModel::frameToSeconds (int frame) noexcept
{
    // basic-pitch: model_frames_to_time()
    const double hopSeconds   = (double) hopSize / sampleRate;
    const double windowOffset = hopSeconds * ((double) framesPerWindow - (double) samplesPerWindow / (double) hopSize)
                              + 0.0018;
    const double windowNumber = std::floor ((double) frame / (double) framesPerWindow);
    return (double) frame * hopSeconds - windowOffset * windowNumber;
}

//==============================================================================
void BasicPitchModel::runWindow (const float* window, Posteriorgrams& out)
{
    runWindow (*workers.front(), window, out);
}

void BasicPitchModel::runWindow (Worker& worker, const float* window, Posteriorgrams& out)
{
    const int numFrames = FrontEnd::getNumFrames (samplesPerWindow);   // 172
    frontEnd.compute (window, samplesPerWindow, worker.features);

    out.numFrames = numFrames;
    out.notes.assign    ((size_t) numFrames * numNotes, 0.0f);
    out.onsets.assign   ((size_t) numFrames * numNotes, 0.0f);
    out.contours.assign ((size_t) numFrames * numContourBins, 0.0f);

    // The CNN is causal with a delay of `lookahead` frames. Like NeuralNote,
    // prime it with `lookahead` frames of zeros, then feed the real frames,
    // then `lookahead` zero frames to flush out the last results.
    // (The frames near the window edges this affects are thrown away by run().)
    const int lookahead = BasicPitchCNN::getNumFramesLookahead();
    const size_t frameSize = (size_t) numContourBins * numHarmonics;

    float scratchContours[numContourBins], scratchNotes[numNotes], scratchOnsets[numNotes];

    auto& cnn = *worker.cnn;
    cnn.reset();
    const int totalSteps = lookahead + numFrames + lookahead;
    for (int step = 0; step < totalSteps; ++step)
    {
        const int inFrame = step - lookahead;                  // frame being fed in
        const float* input = (inFrame >= 0 && inFrame < numFrames)
                               ? worker.features.data() + (size_t) inFrame * frameSize
                               : zeros.data();

        const int outFrame = step - 2 * lookahead;             // frame whose results come out
        if (outFrame >= 0)
            cnn.processFrame (input,
                              out.contours.data() + (size_t) outFrame * numContourBins,
                              out.notes.data()    + (size_t) outFrame * numNotes,
                              out.onsets.data()   + (size_t) outFrame * numNotes);
        else
            cnn.processFrame (input, scratchContours, scratchNotes, scratchOnsets);
    }
}

void BasicPitchModel::processWindow (Worker& worker, int w, const float* audio, int numSamples, Posteriorgrams& out)
{
    const int firstOutFrame = w * keptPerWindow;
    if (firstOutFrame >= out.numFrames)
        return;

    // Copy this window out of the (virtually) zero-padded audio.
    worker.window.resize ((size_t) samplesPerWindow);
    const int windowStart = w * windowHopSamples - prependZeros;   // in original samples
    for (int i = 0; i < samplesPerWindow; ++i)
    {
        const int src = windowStart + i;
        worker.window[(size_t) i] = (src >= 0 && src < numSamples) ? audio[src] : 0.0f;
    }

    runWindow (worker, worker.window.data(), worker.result);

    // Keep the middle 142 frames. Each window writes its own frames, so
    // windows running in parallel never touch the same memory.
    const auto& r = worker.result;
    const int framesToCopy = std::min (keptPerWindow, out.numFrames - firstOutFrame);
    for (int f = 0; f < framesToCopy; ++f)
    {
        const size_t src = (size_t) (edgeFrames + f);
        const size_t dst = (size_t) (firstOutFrame + f);
        std::copy_n (r.notes.begin()    + (std::ptrdiff_t) (src * numNotes), numNotes,
                     out.notes.begin()  + (std::ptrdiff_t) (dst * numNotes));
        std::copy_n (r.onsets.begin()   + (std::ptrdiff_t) (src * numNotes), numNotes,
                     out.onsets.begin() + (std::ptrdiff_t) (dst * numNotes));
        std::copy_n (r.contours.begin() + (std::ptrdiff_t) (src * numContourBins), numContourBins,
                     out.contours.begin() + (std::ptrdiff_t) (dst * numContourBins));
    }
}

//==============================================================================
bool BasicPitchModel::run (const float* audio, int numSamples, Posteriorgrams& out,
                           const ProgressCallback& progress, int maxThreads)
{
    const int paddedLength = numSamples + prependZeros;
    const int numOutputFrames = getNumOutputFrames (numSamples);
    // Only windows that contribute frames to the output are needed.
    const int numWindows = std::min ((paddedLength + windowHopSamples - 1) / windowHopSamples,
                                     (numOutputFrames + keptPerWindow - 1) / keptPerWindow);

    out.numFrames = numOutputFrames;
    out.notes.assign    ((size_t) numOutputFrames * numNotes, 0.0f);
    out.onsets.assign   ((size_t) numOutputFrames * numNotes, 0.0f);
    out.contours.assign ((size_t) numOutputFrames * numContourBins, 0.0f);

    if (numWindows <= 0)
    {
        if (progress) progress (1.0);
        return true;
    }

    // Create extra workers (each with its own copy of the CNN) if needed.
    const int numThreads = std::clamp (maxThreads, 1, numWindows);
    while ((int) workers.size() < numThreads)
    {
        auto worker = std::make_unique<Worker>();
        worker->cnn = std::make_unique<BasicPitchCNN> (weights);
        workers.push_back (std::move (worker));
    }

    std::atomic<int>  nextWindow { 0 };
    std::atomic<int>  windowsDone { 0 };
    std::atomic<bool> cancelled { false };

    auto work = [&] (Worker& worker)
    {
        for (;;)
        {
            if (cancelled.load())
                return;
            const int w = nextWindow.fetch_add (1);
            if (w >= numWindows)
                return;
            processWindow (worker, w, audio, numSamples, out);
            windowsDone.fetch_add (1);
        }
    };

    // Helper threads take windows from the shared counter...
    std::vector<std::thread> helpers;
    for (int t = 1; t < numThreads; ++t)
        helpers.emplace_back ([&, t] { work (*workers[(size_t) t]); });

    // ...and so does this thread, which also reports progress and checks for
    // cancellation between windows.
    auto& mine = *workers.front();
    for (;;)
    {
        if (progress && ! progress ((double) windowsDone.load() / (double) numWindows))
        {
            cancelled.store (true);
            break;
        }

        const int w = nextWindow.fetch_add (1);
        if (w >= numWindows)
            break;
        processWindow (mine, w, audio, numSamples, out);
        windowsDone.fetch_add (1);
    }

    // Wait for the helpers, still reporting progress (and allowing cancel).
    while (windowsDone.load() < numWindows && ! cancelled.load())
    {
        if (progress && ! progress ((double) windowsDone.load() / (double) numWindows))
            cancelled.store (true);
        else
            std::this_thread::sleep_for (std::chrono::milliseconds (20));
    }

    for (auto& h : helpers)
        h.join();

    if (cancelled.load())
        return false;

    if (progress)
        progress (1.0);
    return true;
}

} // namespace BasicPitch
