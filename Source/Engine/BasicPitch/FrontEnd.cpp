#include "FrontEnd.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace BasicPitch
{

namespace
{
    /** Reads little-endian float32 values from the constants file. */
    struct Reader
    {
        const unsigned char* data;
        size_t size, pos = 0;

        bool read (void* dest, size_t numBytes)
        {
            if (pos + numBytes > size)
                return false;
            std::memcpy (dest, data + pos, numBytes);
            pos += numBytes;
            return true;
        }

        bool readFloats (std::vector<float>& dest, size_t count)
        {
            dest.resize (count);
            return read (dest.data(), count * sizeof (float));
        }
    };

    /** numpy/ONNX "reflect" padding index (the edge sample is not repeated). */
    inline int reflectIndex (int i, int n) noexcept
    {
        if (i < 0)  return -i;
        if (i >= n) return 2 * n - 2 - i;
        return i;
    }

    /** One octave's worth of complex CQT values for every frame: re/im [frames][36]. */
    void cqtOctave (const std::vector<float>& signal, int hop, int numFrames,
                    const std::vector<float>& kernelRe, const std::vector<float>& kernelIm,
                    std::vector<float>& outRe, std::vector<float>& outIm)
    {
        const int n   = (int) signal.size();
        const int pad = cqtKernelLength / 2;   // 128, reflection padded on both sides

        // Build the reflection-padded signal once.
        std::vector<float> padded ((size_t) (n + 2 * pad));
        for (int i = 0; i < (int) padded.size(); ++i)
            padded[(size_t) i] = signal[(size_t) reflectIndex (i - pad, n)];

        outRe.assign ((size_t) numFrames * cqtBinsPerOctave, 0.0f);
        outIm.assign ((size_t) numFrames * cqtBinsPerOctave, 0.0f);

        for (int t = 0; t < numFrames; ++t)
        {
            const float* x = padded.data() + (size_t) t * (size_t) hop;
            for (int b = 0; b < cqtBinsPerOctave; ++b)
            {
                const float* kr = kernelRe.data() + (size_t) b * cqtKernelLength;
                const float* ki = kernelIm.data() + (size_t) b * cqtKernelLength;
                float re = 0.0f, im = 0.0f;
                for (int j = 0; j < cqtKernelLength; ++j)
                {
                    re += kr[j] * x[j];
                    im += ki[j] * x[j];
                }
                outRe[(size_t) t * cqtBinsPerOctave + (size_t) b] = re;
                outIm[(size_t) t * cqtBinsPerOctave + (size_t) b] = im;
            }
        }
    }

    /** Anti-aliased 2x downsampling: zero-pad 127 each side, 256-tap filter, stride 2. */
    std::vector<float> downsample (const std::vector<float>& signal, const std::vector<float>& lowpass)
    {
        const int n      = (int) signal.size();
        const int pad    = 127;
        const int outLen = (n + 2 * pad - cqtKernelLength) / 2 + 1;

        std::vector<float> out ((size_t) std::max (0, outLen));
        for (int o = 0; o < outLen; ++o)
        {
            const int start = o * 2 - pad;   // first input index under the filter
            float acc = 0.0f;
            const int j0 = std::max (0, -start);
            const int j1 = std::min (cqtKernelLength, n - start);
            for (int j = j0; j < j1; ++j)
                acc += lowpass[(size_t) j] * signal[(size_t) (start + j)];
            out[(size_t) o] = acc;
        }
        return out;
    }
}

//==============================================================================
bool FrontEnd::loadConstants (const void* data, size_t sizeInBytes)
{
    loaded = false;
    if (data == nullptr)
        return false;

    Reader r { static_cast<const unsigned char*> (data), sizeInBytes };

    char magic[4];
    std::uint32_t version = 0;
    if (! r.read (magic, 4) || std::memcmp (magic, "SSFE", 4) != 0
        || ! r.read (&version, 4) || version != 1)
        return false;

    const size_t kernelSize = (size_t) cqtBinsPerOctave * cqtKernelLength;
    if (! r.readFloats (kernelReal, kernelSize)
        || ! r.readFloats (kernelImag, kernelSize)
        || ! r.readFloats (lowpass, (size_t) cqtKernelLength)
        || ! r.readFloats (binScale, (size_t) cqtNumBinsKept)
        || ! r.read (&bnScale, 4)
        || ! r.read (&bnOffset, 4))
        return false;

    loaded = (r.pos == r.size);
    return loaded;
}

//==============================================================================
void FrontEnd::compute (const float* audio, int numSamples, std::vector<float>& out) const
{
    assert (loaded && numSamples >= minNumSamples);

    const int numFrames  = getNumFrames (numSamples);
    const int totalBins  = cqtOctaves * cqtBinsPerOctave;          // 324
    const int firstKept  = totalBins - cqtNumBinsKept;             // 15 (lowest bins dropped)

    // 1. CQT power for every frame and every kept bin: [frames][309]
    std::vector<float> power ((size_t) numFrames * cqtNumBinsKept, 0.0f);

    std::vector<float> signal (audio, audio + numSamples);
    std::vector<float> re, im;

    for (int octave = 0; octave < cqtOctaves; ++octave)
    {
        if (octave > 0)
            signal = downsample (signal, lowpass);

        const int hop = hopSize >> octave;    // 256, 128, ... 1 at the octave's own rate
        assert (signal.size() / (size_t) hop + 1 == (size_t) numFrames);

        cqtOctave (signal, hop, numFrames, kernelReal, kernelImag, re, im);

        // Octave 0 is the highest; bins are stored lowest-first.
        const int octaveBase = (cqtOctaves - 1 - octave) * cqtBinsPerOctave;
        for (int b = 0; b < cqtBinsPerOctave; ++b)
        {
            const int bin = octaveBase + b - firstKept;
            if (bin < 0)
                continue;

            const float scale = binScale[(size_t) bin];
            for (int t = 0; t < numFrames; ++t)
            {
                const float r = re[(size_t) t * cqtBinsPerOctave + (size_t) b] * scale;
                const float i = im[(size_t) t * cqtBinsPerOctave + (size_t) b] * scale;
                power[(size_t) t * cqtNumBinsKept + (size_t) bin] = r * r + i * i;
            }
        }
    }

    // 2. Log power in dB, normalised to 0..1 over the whole window, then batch-norm.
    float minDb = std::numeric_limits<float>::max();
    for (auto& p : power)
    {
        p = 10.0f * std::log10 (p + 1.0e-10f);
        minDb = std::min (minDb, p);
    }

    float maxDb = 0.0f;
    for (auto& p : power)
    {
        p -= minDb;
        maxDb = std::max (maxDb, p);
    }

    for (auto& p : power)
        p = (maxDb > 0.0f ? p / maxDb : 0.0f) * bnScale + bnOffset;

    // 3. Harmonic stacking: out[t][bin][h] = power[t][bin + shift[h]] (0 outside the range).
    out.assign ((size_t) numFrames * numContourBins * numHarmonics, 0.0f);
    for (int t = 0; t < numFrames; ++t)
    {
        const float* src = power.data() + (size_t) t * cqtNumBinsKept;
        float* dst = out.data() + (size_t) t * numContourBins * numHarmonics;

        for (int bin = 0; bin < numContourBins; ++bin)
            for (int h = 0; h < numHarmonics; ++h)
            {
                const int s = bin + harmonicShifts[h];
                if (s >= 0 && s < cqtNumBinsKept)
                    dst[bin * numHarmonics + h] = src[s];
            }
    }
}

} // namespace BasicPitch
