#pragma once

#include <functional>
#include <vector>

/**
    High-quality offline sample-rate converter (Kaiser-windowed sinc).

    Used to convert a sample to the rate an analysis model expects
    (22050 Hz for Basic Pitch). When converting down, the filter removes
    everything above the new Nyquist frequency so nothing aliases.

    Quality: 32 zero crossings, Kaiser beta 9 (about -90 dB stop band),
    pass band up to 95% of the lower Nyquist frequency. Not for real-time use.
*/
namespace Resampler
{
    /** Called with progress 0..1; return false to cancel. */
    using ProgressCallback = std::function<bool (double)>;

    /** Resamples `numSamples` of `input` from `inputRate` to `outputRate`.
        The output has round(numSamples * outputRate / inputRate) samples.
        Returns false (and leaves `output` incomplete) if cancelled. */
    bool resample (const float* input, int numSamples, double inputRate, double outputRate,
                   std::vector<float>& output, const ProgressCallback& progress = {});
}
