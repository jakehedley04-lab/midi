#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include "Engine/NoteEvent.h"

//==============================================================================
/**
    An immutable set of transcribed notes, prepared for real-time playback:
    besides the notes themselves it holds a time-sorted list of note-on/off
    events, so the audio thread can find "what happens in this block" with a
    binary search and no allocation.

    Built on the message thread, handed to the audio thread through a
    RealtimeHandoff and never modified afterwards.
*/
struct NoteSet
{
    struct Event
    {
        double seconds = 0.0;     // time in the sample file
        std::uint8_t pitch = 60;
        std::uint8_t velocity = 0; // 0 = note-off
    };

    NoteList notes;
    std::vector<Event> events;    // sorted by time; at equal times note-offs come first

    // The part of the sample these notes were transcribed from (seconds in the file).
    // MIDI files start at regionStartSeconds.
    double regionStartSeconds = 0.0;
    double regionEndSeconds   = 0.0;

    NoteSet (NoteList n, double regionStart, double regionEnd)
        : notes (std::move (n)), regionStartSeconds (regionStart), regionEndSeconds (regionEnd)
    {
        events.reserve (notes.size() * 2);
        for (const auto& note : notes)
        {
            events.push_back ({ note.startSeconds, (std::uint8_t) note.pitch, (std::uint8_t) note.getMidiVelocity() });
            events.push_back ({ note.endSeconds,   (std::uint8_t) note.pitch, 0 });
        }

        std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b)
        {
            if (a.seconds < b.seconds) return true;
            if (b.seconds < a.seconds) return false;
            return a.velocity == 0 && b.velocity != 0;   // offs before ons
        });
    }

    /** Index of the first event at or after `seconds`. Real-time safe. */
    size_t firstEventAtOrAfter (double seconds) const noexcept
    {
        return (size_t) (std::lower_bound (events.begin(), events.end(), seconds,
                                           [] (const Event& e, double t) { return e.seconds < t; })
                         - events.begin());
    }
};
