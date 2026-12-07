#pragma once

/*
    Basic Pitch's convolutional network, run frame by frame with RTNeural.

    Adapted from NeuralNote v1.1.0 (Lib/Model/BasicPitchCNN.h/.cpp),
    Copyright (c) 2023 Damien Ronssin and contributors, Apache License 2.0.
    The weights (Resources/Model/cnn_*.json) are Spotify's Basic Pitch model
    (Apache-2.0) as converted by NeuralNote. See THIRD_PARTY_LICENSES.md.

    Changes from the original: weights are passed in by the caller instead of
    read from JUCE BinaryData, so this file has no JUCE dependency; renamed
    members; added comments.
*/

#include <array>
#include <cstddef>
#include <memory>

#include <RTNeural/RTNeural.h>

#include "BasicPitchConstants.h"

namespace BasicPitch
{

/** The four RTNeural model files (JSON text) that make up the CNN. */
struct CNNWeights
{
    struct Blob { const void* data = nullptr; size_t size = 0; };
    Blob contour, note, onsetInput, onsetOutput;
};

//==============================================================================
/**
    Runs the CNN one frame at a time.

    The original TensorFlow model pads ("same" padding) in time; here every
    layer is causal, so the outputs lag the inputs by getNumFramesLookahead()
    frames. BasicPitchModel takes care of that alignment.

    Not thread-safe (it keeps per-stream state); use one instance per thread.
*/
class BasicPitchCNN
{
public:
    /** Loads the weights. Throws std::exception if the data is not valid. */
    explicit BasicPitchCNN (const CNNWeights& weights);

    /** Clears all internal state, ready for a new stream of frames. */
    void reset();

    /** Number of frames the outputs lag behind the inputs. */
    static constexpr int getNumFramesLookahead() noexcept { return totalLookahead; }

    /** Processes one frame of features (numContourBins * numHarmonics values,
        harmonic fastest) and writes the outputs that become available:
        contours [264], notes [88], onsets [88] for the frame
        getNumFramesLookahead() frames ago. */
    void processFrame (const float* features, float* outContours, float* outNotes, float* outOnsets);

private:
    void runModels();
    void concat();

    static constexpr int wrap (int index, int size) noexcept
    {
        const int w = index % size;
        return w < 0 ? w + size : w;
    }

    static constexpr int numIn  = numContourBins;   // 264
    static constexpr int numOut = numNotes;         // 88

    // How many frames each sub-network looks into the future.
    static constexpr int lookaheadContour     = 3;
    static constexpr int lookaheadNote        = 6;
    static constexpr int lookaheadOnsetInput  = 2;
    static constexpr int lookaheadOnsetOutput = 1;
    static constexpr int totalLookahead = lookaheadContour + lookaheadNote + lookaheadOnsetOutput;   // 10

    // Circular buffers that delay intermediate results so every branch lines up.
    static constexpr int numContourStored = totalLookahead - lookaheadContour + 1;
    static constexpr int numNoteStored    = totalLookahead - (lookaheadContour + lookaheadNote) + 1;
    static constexpr int numConcatStored  = lookaheadContour + lookaheadNote - lookaheadOnsetInput + 1;

    alignas (RTNEURAL_DEFAULT_ALIGNMENT) std::array<float, numIn * numHarmonics> inputArray {};
    alignas (RTNEURAL_DEFAULT_ALIGNMENT) std::array<float, 33 * numOut> concatArray {};

    std::array<std::array<float, numIn>, numContourStored> contourBuffer {};
    std::array<std::array<float, numOut>, numNoteStored> noteBuffer {};
    std::array<std::array<float, 32 * numOut>, numConcatStored> onsetFeatureBuffer {};

    int contourIndex = 0, noteIndex = 0, onsetFeatureIndex = 0;

    // Contour branch: harmonic CQT -> 264-bin pitch salience
    RTNeural::ModelT<float, numIn * numHarmonics, numIn,
                     RTNeural::Conv2DT<float, numHarmonics, 8, numIn, 3, 39, 1, 1, false>,
                     RTNeural::ReLuActivationT<float, 8 * numIn>,
                     RTNeural::Conv2DT<float, 8, 1, numIn, 5, 5, 1, 1, false>,
                     RTNeural::SigmoidActivationT<float, numIn>> cnnContour;

    // Note branch: salience -> 88 note probabilities
    RTNeural::ModelT<float, numIn, numOut,
                     RTNeural::Conv2DT<float, 1, 32, numIn, 7, 7, 1, 3, false>,
                     RTNeural::ReLuActivationT<float, 32 * numOut>,
                     RTNeural::Conv2DT<float, 32, 1, numOut, 7, 3, 1, 1, false>,
                     RTNeural::SigmoidActivationT<float, numOut>> cnnNote;

    // Onset branch, part 1: harmonic CQT -> 32 features per note
    RTNeural::ModelT<float, numIn * numHarmonics, 32 * numOut,
                     RTNeural::Conv2DT<float, numHarmonics, 32, numIn, 5, 5, 1, 3, false>,
                     RTNeural::ReLuActivationT<float, 32 * numOut>> cnnOnsetInput;

    // Onset branch, part 2: (note probability + 32 features) -> 88 onset probabilities
    RTNeural::ModelT<float, 33 * numOut, numOut,
                     RTNeural::Conv2DT<float, 33, 1, numOut, 3, 3, 1, 1, false>,
                     RTNeural::SigmoidActivationT<float, numOut>> cnnOnsetOutput;
};

} // namespace BasicPitch
