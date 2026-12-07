#pragma once

#include <vector>

/** One transcribed note. Times are in seconds from the start of the sample file. */
struct NoteEvent
{
    double startSeconds = 0.0;
    double endSeconds   = 0.0;
    int    pitch        = 60;     // MIDI note number
    float  velocity     = 0.8f;   // 0..1 (MIDI velocity = round(127 * velocity))
    float  confidence   = 1.0f;   // 0..1, how sure the model is about this note

    int getMidiVelocity() const noexcept
    {
        const int v = (int) (velocity * 127.0f + 0.5f);
        return v < 1 ? 1 : (v > 127 ? 127 : v);
    }
};

using NoteList = std::vector<NoteEvent>;
