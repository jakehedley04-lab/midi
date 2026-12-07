#pragma once

#include <cstddef>
#include <vector>
#include "BasicPitchConstants.h"

namespace BasicPitch
{

//==============================================================================
/**
    Basic Pitch's audio front end, reimplemented in plain C++:

      audio (22050 Hz)
        -> constant-Q transform (9 octaves x 36 bins, computed octave by octave
           with 2x anti-aliased downsampling in between, like nnAudio's CQT2010v2)
        -> magnitude, per-bin scaling
        -> log power (dB), normalised to 0..1 over the whole window
        -> folded batch-norm (x * scale + offset)
        -> harmonic stacking (8 shifted copies: 0.5, 1, 2 ... 7 x the frequency)

    Output: [numFrames][264 bins][8 harmonics], ready for the CNN.

    This replaces running the front end through ONNX Runtime. Its numbers match
    the ONNX model to float precision (see tools/model/ for the constant
    export, and the engine tests).

    The constants (CQT kernels, low-pass filter, scales) are loaded from
    Resources/Model/basic_pitch_frontend.bin.
*/
class FrontEnd
{
public:
    /** Loads the constants. Returns false if the data is not a valid file. */
    bool loadConstants (const void* data, size_t sizeInBytes);
    bool isLoaded() const noexcept { return loaded; }

    /** Number of frames produced for `numSamples` of audio. */
    static int getNumFrames (int numSamples) noexcept { return numSamples / hopSize + 1; }

    /** Smallest input the CQT can handle (the lowest octave must be longer
        than its reflection padding). Basic Pitch windows are always longer. */
    static constexpr int minNumSamples = 33024;

    /** Computes the features of `audio` (numSamples >= minNumSamples).
        `out` is resized to getNumFrames() * 264 * 8. Thread-safe (const). */
    void compute (const float* audio, int numSamples, std::vector<float>& out) const;

private:
    bool loaded = false;
    std::vector<float> kernelReal;   // [36][256]
    std::vector<float> kernelImag;   // [36][256]
    std::vector<float> lowpass;      // [256]
    std::vector<float> binScale;     // [309]
    float bnScale = 1.0f, bnOffset = 0.0f;
};

} // namespace BasicPitch
