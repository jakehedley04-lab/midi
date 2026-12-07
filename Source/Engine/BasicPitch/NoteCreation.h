#pragma once

#include <vector>

#include "BasicPitchModel.h"

namespace BasicPitch
{

/** Settings that turn the model's probabilities into notes. */
struct NoteCreationParams
{
    double onsetThreshold  = 0.5;   // basic-pitch default; lower = more notes get split/started
    double frameThreshold  = 0.3;   // basic-pitch default; lower = more/longer notes
    int    minNoteLengthFrames = 11; // round(127.7 ms * 22050 / 256)
    bool   inferOnsets     = true;
    bool   melodiaTrick    = true;
    int    energyTolerance = 11;
};

/** A note in model frames, before conversion to seconds. */
struct FrameNote
{
    int startFrame = 0, endFrame = 0;   // end is exclusive
    int pitch = 60;                     // MIDI note number
    double amplitude = 0.0;             // mean note probability over the note
};

/**
    Turns posteriorgrams into notes. This is a line-by-line port of
    basic-pitch 0.4.0's output_to_notes_polyphonic() (note_creation.py,
    Apache-2.0), including the order notes are found in, so that the results
    are identical to the reference implementation.

    Only `notes` and `onsets` of the posteriorgrams are used.
*/
std::vector<FrameNote> createNotes (const Posteriorgrams& pg, const NoteCreationParams& params);

/** Converts milliseconds to the nearest number of model frames. */
int millisecondsToFrames (double ms) noexcept;

} // namespace BasicPitch
