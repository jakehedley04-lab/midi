/*
    Adapted from NeuralNote v1.1.0 (Lib/Model/BasicPitchCNN.cpp),
    Copyright (c) 2023 Damien Ronssin and contributors, Apache License 2.0.
*/

#include "BasicPitchCNN.h"

#include <algorithm>
#include <stdexcept>

namespace BasicPitch
{

namespace
{
    template <typename Model>
    void loadModel (Model& model, const CNNWeights::Blob& blob, const char* name)
    {
        if (blob.data == nullptr || blob.size == 0)
            throw std::runtime_error (std::string ("missing model weights: ") + name);

        const auto* text = static_cast<const char*> (blob.data);
        const auto json = nlohmann::json::parse (text, text + blob.size);   // throws on bad JSON
        model.parseJson (json);
    }
}

BasicPitchCNN::BasicPitchCNN (const CNNWeights& weights)
{
    loadModel (cnnContour,     weights.contour,     "contour");
    loadModel (cnnNote,        weights.note,        "note");
    loadModel (cnnOnsetInput,  weights.onsetInput,  "onset input");
    loadModel (cnnOnsetOutput, weights.onsetOutput, "onset output");
    reset();
}

void BasicPitchCNN::reset()
{
    for (auto& a : contourBuffer)      a.fill (0.0f);
    for (auto& a : noteBuffer)         a.fill (0.0f);
    for (auto& a : onsetFeatureBuffer) a.fill (0.0f);

    cnnContour.reset();
    cnnNote.reset();
    cnnOnsetInput.reset();
    cnnOnsetOutput.reset();

    contourIndex = noteIndex = onsetFeatureIndex = 0;
    inputArray.fill (0.0f);
    concatArray.fill (0.0f);
}

void BasicPitchCNN::processFrame (const float* features, float* outContours, float* outNotes, float* outOnsets)
{
    std::copy (features, features + numIn * numHarmonics, inputArray.begin());

    runModels();

    // The onset output is the newest result; the note and contour outputs are
    // read from their delay lines so that all three describe the same frame.
    std::copy (cnnOnsetOutput.getOutputs(), cnnOnsetOutput.getOutputs() + numOut, outOnsets);

    const auto& notes = noteBuffer[(size_t) wrap (noteIndex + 1, numNoteStored)];
    std::copy (notes.begin(), notes.end(), outNotes);

    const auto& contours = contourBuffer[(size_t) wrap (contourIndex + 1, numContourStored)];
    std::copy (contours.begin(), contours.end(), outContours);

    contourIndex      = wrap (contourIndex + 1, numContourStored);
    noteIndex         = wrap (noteIndex + 1, numNoteStored);
    onsetFeatureIndex = wrap (onsetFeatureIndex + 1, numConcatStored);
}

void BasicPitchCNN::runModels()
{
    cnnOnsetInput.forward (inputArray.data());
    std::copy (cnnOnsetInput.getOutputs(), cnnOnsetInput.getOutputs() + 32 * numOut,
               onsetFeatureBuffer[(size_t) onsetFeatureIndex].begin());

    cnnContour.forward (inputArray.data());
    std::copy (cnnContour.getOutputs(), cnnContour.getOutputs() + numIn,
               contourBuffer[(size_t) contourIndex].begin());

    cnnNote.forward (cnnContour.getOutputs());
    std::copy (cnnNote.getOutputs(), cnnNote.getOutputs() + numOut,
               noteBuffer[(size_t) noteIndex].begin());

    concat();
    cnnOnsetOutput.forward (concatArray.data());
}

void BasicPitchCNN::concat()
{
    // For every note: [note probability, 32 onset features from the matching frame]
    const auto& features = onsetFeatureBuffer[(size_t) wrap (onsetFeatureIndex + 1, numConcatStored)];

    for (size_t i = 0; i < (size_t) numOut; ++i)
    {
        concatArray[i * 33] = cnnNote.getOutputs()[i];
        std::copy (features.begin() + (std::ptrdiff_t) (i * 32),
                   features.begin() + (std::ptrdiff_t) ((i + 1) * 32),
                   concatArray.begin() + (std::ptrdiff_t) (i * 33 + 1));
    }
}

} // namespace BasicPitch
