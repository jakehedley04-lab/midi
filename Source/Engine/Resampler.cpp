#include "Resampler.h"

#include <algorithm>
#include <cmath>

namespace Resampler
{

namespace
{
    constexpr int    zeroCrossings  = 32;     // filter half-length, in zero crossings
    constexpr int    tableOversample = 512;   // table points per zero crossing
    constexpr double kaiserBeta     = 9.0;
    constexpr double passBand       = 0.95;   // fraction of the (lower) Nyquist frequency kept
    constexpr double pi             = 3.14159265358979323846;

    /** Zeroth-order modified Bessel function of the first kind (for the Kaiser window). */
    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        const double halfX = x * 0.5;
        for (int k = 1; k < 50; ++k)
        {
            term *= (halfX / k) * (halfX / k);
            sum += term;
            if (term < sum * 1.0e-12)
                break;
        }
        return sum;
    }

    /** The windowed sinc, sampled at tableOversample points per zero crossing (one side). */
    std::vector<float> buildTable()
    {
        const int size = zeroCrossings * tableOversample + 2;   // +2: guard points for interpolation
        std::vector<float> table ((size_t) size, 0.0f);
        const double i0Beta = besselI0 (kaiserBeta);

        for (int i = 0; i < size; ++i)
        {
            const double x = (double) i / tableOversample;      // in zero crossings
            if (x >= zeroCrossings)
                break;

            const double sinc   = (i == 0) ? 1.0 : std::sin (pi * x) / (pi * x);
            const double r      = x / zeroCrossings;
            const double window = besselI0 (kaiserBeta * std::sqrt (1.0 - r * r)) / i0Beta;
            table[(size_t) i] = (float) (sinc * window);
        }
        return table;
    }
}

bool resample (const float* input, int numSamples, double inputRate, double outputRate,
               std::vector<float>& output, const ProgressCallback& progress)
{
    output.clear();
    if (numSamples <= 0 || inputRate <= 0.0 || outputRate <= 0.0)
        return true;

    const double ratio = outputRate / inputRate;
    const int numOut = (int) std::llround ((double) numSamples * ratio);
    output.assign ((size_t) numOut, 0.0f);

    if (std::abs (ratio - 1.0) < 1.0e-12)
    {
        std::copy (input, input + std::min (numSamples, numOut), output.begin());
        return true;
    }

    static const std::vector<float> table = buildTable();

    // Cut-off, as a fraction of the input Nyquist frequency.
    const double cutoff = passBand * std::min (1.0, ratio);
    // The filter in input samples: h(t) = cutoff * windowedSinc(cutoff * t)
    const double halfWidth = zeroCrossings / cutoff;                  // in input samples
    const double tableStep = cutoff * tableOversample;                // table points per input sample

    const int progressInterval = 65536;

    for (int o = 0; o < numOut; ++o)
    {
        if (progress && (o % progressInterval) == 0 && ! progress ((double) o / numOut))
            return false;

        const double centre = (double) o / ratio;                     // position in the input
        const int first = std::max (0,              (int) std::ceil  (centre - halfWidth));
        const int last  = std::min (numSamples - 1, (int) std::floor (centre + halfWidth));

        double acc = 0.0;
        for (int i = first; i <= last; ++i)
        {
            const double pos  = std::abs ((double) i - centre) * tableStep;
            const int    idx  = (int) pos;
            const double frac = pos - idx;
            const double h    = table[(size_t) idx] + frac * (table[(size_t) idx + 1] - table[(size_t) idx]);
            acc += h * input[i];
        }
        output[(size_t) o] = (float) (acc * cutoff);
    }

    if (progress)
        progress (1.0);
    return true;
}

} // namespace Resampler
