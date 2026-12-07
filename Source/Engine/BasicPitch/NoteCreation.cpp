#include "NoteCreation.h"

#include <algorithm>
#include <cmath>

namespace BasicPitch
{

int millisecondsToFrames (double ms) noexcept
{
    // basic-pitch: int(np.round(minimum_note_length / 1000 * (AUDIO_SAMPLE_RATE / FFT_HOP)))
    // (np.round rounds halves to even; std::nearbyint does the same by default)
    return (int) std::nearbyint (ms / 1000.0 * (sampleRate / (double) hopSize));
}

namespace
{
    constexpr int maxKey = numNotes - 1;   // MAX_FREQ_IDX

    /** basic-pitch get_infered_onsets(): add onsets where the note probability jumps up. */
    std::vector<double> inferOnsets (const Posteriorgrams& pg, int nDiff = 2)
    {
        const int n = pg.numFrames;
        std::vector<double> frameDiff ((size_t) n * numNotes, 0.0);

        double maxDiff = 0.0, maxOnset = 0.0;
        for (int t = 0; t < n; ++t)
            for (int f = 0; f < numNotes; ++f)
            {
                maxOnset = std::max (maxOnset, (double) pg.onset (t, f));

                if (t < nDiff)
                    continue;   // frame_diff[:n_diff, :] = 0

                // min over the differences to 1 and 2 frames back (zeros before the start)
                double d = 0.0;
                for (int k = 1; k <= nDiff; ++k)
                {
                    const double prev = (t - k >= 0) ? (double) pg.note (t - k, f) : 0.0;
                    const double diff = (double) pg.note (t, f) - prev;
                    d = (k == 1) ? diff : std::min (d, diff);
                }
                d = std::max (d, 0.0);
                frameDiff[(size_t) t * numNotes + (size_t) f] = d;
                maxDiff = std::max (maxDiff, d);
            }

        // Rescale to the same maximum as the onsets, then take the larger of the two.
        // (Python divides by zero here when nothing rises; we keep the onsets as they are.)
        std::vector<double> result ((size_t) n * numNotes);
        for (size_t i = 0; i < result.size(); ++i)
        {
            const double scaled = maxDiff > 0.0 ? maxOnset * frameDiff[i] / maxDiff : 0.0;
            result[i] = std::max ((double) pg.onsets[i], scaled);
        }
        return result;
    }

    /** Keeps track of the largest value per frame so the "melodia trick" can
        find the global maximum quickly (np.argmax semantics: first in row-major order). */
    struct RowMaxima
    {
        const std::vector<double>& energy;
        std::vector<double> rowMax;

        explicit RowMaxima (const std::vector<double>& e, int numFrames) : energy (e), rowMax ((size_t) numFrames)
        {
            for (int t = 0; t < numFrames; ++t)
                update (t);
        }

        void update (int t)
        {
            const double* row = energy.data() + (size_t) t * numNotes;
            rowMax[(size_t) t] = *std::max_element (row, row + numNotes);
        }

        double globalMax() const { return *std::max_element (rowMax.begin(), rowMax.end()); }

        void argmax (int& frame, int& key) const
        {
            frame = (int) (std::max_element (rowMax.begin(), rowMax.end()) - rowMax.begin());   // first max
            const double* row = energy.data() + (size_t) frame * numNotes;
            key = (int) (std::max_element (row, row + numNotes) - row);                         // first max
        }
    };

    double meanNote (const Posteriorgrams& pg, int start, int end, int key)
    {
        double sum = 0.0;
        for (int t = start; t < end; ++t)
            sum += (double) pg.note (t, key);
        return sum / (double) (end - start);
    }
}

std::vector<FrameNote> createNotes (const Posteriorgrams& pg, const NoteCreationParams& params)
{
    std::vector<FrameNote> notes;
    const int n = pg.numFrames;
    if (n <= 0)
        return notes;

    const double frameThresh = params.frameThreshold;
    const int    minLen      = std::max (0, params.minNoteLengthFrames);
    const int    tolerance   = params.energyTolerance;

    // Onset strengths (optionally boosted by inferred onsets).
    std::vector<double> onsets;
    if (params.inferOnsets)
        onsets = inferOnsets (pg);
    else
        onsets.assign (pg.onsets.begin(), pg.onsets.end());

    auto onsetAt = [&] (int t, int f) { return onsets[(size_t) t * numNotes + (size_t) f]; };

    // Energy not yet used up by a note.
    std::vector<double> remaining (pg.notes.begin(), pg.notes.end());
    auto energy = [&] (int t, int f) -> double& { return remaining[(size_t) t * numNotes + (size_t) f]; };

    // 1. Onset-driven notes. Onset peaks (strict local maxima in time, like
    //    scipy.signal.argrelmax) above the threshold, latest first, highest pitch first.
    for (int t = n - 1; t >= 0; --t)
    {
        for (int f = numNotes - 1; f >= 0; --f)
        {
            const bool isPeak = t > 0 && t < n - 1
                                && onsetAt (t, f) > onsetAt (t - 1, f)
                                && onsetAt (t, f) > onsetAt (t + 1, f);
            const double peakValue = isPeak ? onsetAt (t, f) : 0.0;
            if (! (peakValue >= params.onsetThreshold))
                continue;

            const int start = t;
            if (start >= n - 1)
                continue;   // too close to the end

            // Walk forward until the energy has stayed below the threshold for `tolerance` frames.
            int i = start + 1, k = 0;
            while (i < n - 1 && k < tolerance)
            {
                k = (energy (i, f) < frameThresh) ? k + 1 : 0;
                ++i;
            }
            i -= k;   // back to the last frame above the threshold

            if (i - start <= minLen || i <= start)
                continue;   // too short

            for (int j = start; j < i; ++j)
            {
                energy (j, f) = 0.0;
                if (f < maxKey) energy (j, f + 1) = 0.0;
                if (f > 0)      energy (j, f - 1) = 0.0;
            }

            notes.push_back ({ start, i, f + midiOffset, meanNote (pg, start, i, f) });
        }
    }

    // 2. "Melodia trick": pick up sustained energy that had no detected onset,
    //    starting from the strongest remaining point and growing in both directions.
    if (params.melodiaTrick)
    {
        RowMaxima maxima (remaining, n);

        while (maxima.globalMax() > frameThresh)
        {
            int mid = 0, f = 0;
            maxima.argmax (mid, f);
            energy (mid, f) = 0.0;

            auto clearAround = [&] (int i)
            {
                energy (i, f) = 0.0;
                if (f < maxKey) energy (i, f + 1) = 0.0;
                if (f > 0)      energy (i, f - 1) = 0.0;
            };

            // forward pass
            int i = mid + 1, k = 0;
            while (i < n - 1 && k < tolerance)
            {
                k = (energy (i, f) < frameThresh) ? k + 1 : 0;
                clearAround (i);
                ++i;
            }
            const int forwardStop = i;
            const int end = i - 1 - k;

            // backward pass
            i = mid - 1;
            k = 0;
            while (i > 0 && k < tolerance)
            {
                k = (energy (i, f) < frameThresh) ? k + 1 : 0;
                clearAround (i);
                --i;
            }
            const int backwardStop = i;
            const int start = i + 1 + k;

            // Refresh the per-frame maxima of every frame we touched.
            for (int t = std::max (0, backwardStop + 1); t <= std::min (n - 1, std::max (mid, forwardStop - 1)); ++t)
                maxima.update (t);

            if (end - start <= minLen || end <= start)
                continue;   // too short

            notes.push_back ({ start, end, f + midiOffset, meanNote (pg, start, end, f) });
        }
    }

    return notes;
}

} // namespace BasicPitch
