#include "MidiExport.h"

namespace MidiExport
{

juce::MidiFile createMidiFile (const NoteList& notes, double bpm, double timeZeroSeconds,
                               const juce::String& trackName)
{
    if (! (bpm > 0.0) || ! std::isfinite (bpm))
        bpm = defaultBpm;

    const double ticksPerSecond = bpm / 60.0 * ticksPerQuarterNote;
    auto toTicks = [&] (double seconds)
    {
        return std::round (juce::jmax (0.0, seconds - timeZeroSeconds) * ticksPerSecond);
    };

    juce::MidiMessageSequence track;

    // Header events at tick 0.
    track.addEvent (juce::MidiMessage::textMetaEvent (3, trackName), 0.0);           // track name
    track.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60'000'000.0 / bpm)), 0.0);
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0.0);

    // Note-offs first: JUCE puts later-added events after earlier ones with the
    // same time, so a note ending exactly where the next one starts is released
    // before the new note begins.
    for (const auto& n : notes)
    {
        const double on  = toTicks (n.startSeconds);
        const double off = juce::jmax (on + 1.0, toTicks (n.endSeconds));
        track.addEvent (juce::MidiMessage::noteOff (1, n.pitch), off);
    }
    for (const auto& n : notes)
        track.addEvent (juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) n.getMidiVelocity()),
                        toTicks (n.startSeconds));

    const double lastTick = track.getEndTime();
    track.addEvent (juce::MidiMessage::endOfTrack(), lastTick);

    juce::MidiFile file;
    file.setTicksPerQuarterNote (ticksPerQuarterNote);
    file.addTrack (track);
    return file;
}

juce::String writeMidiFile (const juce::File& file, const NoteList& notes, double bpm,
                            double timeZeroSeconds, const juce::String& trackName)
{
    const auto midi = createMidiFile (notes, bpm, timeZeroSeconds, trackName);

    juce::TemporaryFile temp (file);   // write to a temp file first, then swap in
    {
        juce::FileOutputStream out (temp.getFile());
        if (! out.openedOk())
            return "Could not write to " + file.getFullPathName();
        if (! midi.writeTo (out, 1))
            return "Could not write the MIDI data.";
        out.flush();
        if (out.getStatus().failed())
            return out.getStatus().getErrorMessage();
    }

    if (! temp.overwriteTargetFileWithTemporary())
        return "Could not replace " + file.getFullPathName() + " (is it open in another program?)";

    return {};
}

juce::String suggestedFileName (const juce::File& sampleFile)
{
    auto name = sampleFile.getFileNameWithoutExtension();
    if (name.isEmpty())
        name = "SampleScribe";
    return juce::File::createLegalFileName (name + " (SampleScribe).mid");
}

} // namespace MidiExport
