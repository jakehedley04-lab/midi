#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "NoteEvent.h"

/**
    Writing transcribed notes as Standard MIDI Files.

    * 960 ticks per quarter note
    * one tempo: the host's tempo if known, otherwise 120 BPM. Notes are placed
      at their real time positions, so they line up with the audio at that tempo.
    * time 0 of the MIDI file = `timeZeroSeconds` in the sample (the start of the
      selected region), so the MIDI lines up with the part you analysed.
*/
namespace MidiExport
{
    constexpr int ticksPerQuarterNote = 960;
    constexpr double defaultBpm = 120.0;

    juce::MidiFile createMidiFile (const NoteList& notes, double bpm, double timeZeroSeconds,
                                   const juce::String& trackName);

    /** Writes the file (replacing any existing one). Returns an error message, or empty on success. */
    juce::String writeMidiFile (const juce::File& file, const NoteList& notes, double bpm,
                                double timeZeroSeconds, const juce::String& trackName);

    /** A file name for the MIDI of a sample: "<sample name> (SampleScribe).mid". */
    juce::String suggestedFileName (const juce::File& sampleFile);
}
