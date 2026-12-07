/*
    SampleScribeCLI — runs SampleScribe's transcription engine from a terminal.

    Not part of the plugin. Used to test the engine against the reference
    basic-pitch implementation and (Phase 4) for the evaluation harness.

    Usage:
      SampleScribeCLI transcribe <audio file> [--midi out.mid] [--csv notes.csv]
                       [--start seconds] [--end seconds]
                       [--note-sensitivity 0..1] [--split-sensitivity 0..1] [--min-note-ms ms]
          Loads the file the same way the plugin does and transcribes it.
          Prints the notes (start, end, pitch, velocity, confidence) as CSV.

      SampleScribeCLI raw <mono 22050 Hz float32 file> <posteriorgram output file> [threads]
          Runs only the model on raw audio, writes the posteriorgrams
          (int32 frames, float32 notes[f][88], onsets[f][88], contours[f][264]) and
          prints the frame-level notes basic-pitch's default settings produce:
          start_frame,end_frame,pitch,amplitude
*/

#include <cstdio>
#include <iostream>

#include <juce_audio_formats/juce_audio_formats.h>

#include "Engine/MidiExport.h"
#include "Engine/ModelAssets.h"
#include "Engine/SampleLoader.h"
#include "Engine/Transcriber.h"

namespace
{
    int fail (const juce::String& message)
    {
        std::cerr << "error: " << message << std::endl;
        return 1;
    }

    juce::String getOption (const juce::StringArray& args, const juce::String& name, const juce::String& fallback = {})
    {
        const int i = args.indexOf (name);
        return (i >= 0 && i + 1 < args.size()) ? args[i + 1] : fallback;
    }

    int runRaw (const juce::StringArray& args)
    {
        if (args.size() < 3)
            return fail ("usage: raw <input.f32> <output.pg>");

        juce::MemoryBlock data;
        if (! juce::File::getCurrentWorkingDirectory().getChildFile (args[1]).loadFileAsData (data))
            return fail ("cannot read " + args[1]);

        const auto* audio = static_cast<const float*> (data.getData());
        const int numSamples = (int) (data.getSize() / sizeof (float));

        BasicPitch::BasicPitchModel model (getEmbeddedModelAssets());
        BasicPitch::Posteriorgrams pg;
        const int threads = args.size() > 3 ? args[3].getIntValue() : BasicPitch::BasicPitchModel::getDefaultNumThreads();
        model.run (audio, numSamples, pg, {}, juce::jmax (1, threads));

        juce::FileOutputStream out (juce::File::getCurrentWorkingDirectory().getChildFile (args[2]));
        if (! out.openedOk())
            return fail ("cannot write " + args[2]);
        out.setPosition (0);
        out.truncate();
        out.writeInt (pg.numFrames);
        out.write (pg.notes.data(),    pg.notes.size() * sizeof (float));
        out.write (pg.onsets.data(),   pg.onsets.size() * sizeof (float));
        out.write (pg.contours.data(), pg.contours.size() * sizeof (float));

        for (const auto& n : BasicPitch::createNotes (pg, {}))
            std::printf ("%d,%d,%d,%.9f\n", n.startFrame, n.endFrame, n.pitch, n.amplitude);
        return 0;
    }

    int runTranscribe (const juce::StringArray& args)
    {
        if (args.size() < 2)
            return fail ("usage: transcribe <audio file> [options]");

        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (args[1]);
        auto loaded = SampleLoader::loadFile (file, [] { return false; });
        if (loaded.sample == nullptr)
            return fail (loaded.errorMessage);

        TranscriptionSettings settings;
        settings.noteSensitivity  = getOption (args, "--note-sensitivity", "0.7").getDoubleValue();
        settings.splitSensitivity = getOption (args, "--split-sensitivity", "0.5").getDoubleValue();
        settings.minNoteLengthMs  = getOption (args, "--min-note-ms", "127.7").getDoubleValue();
        const double start = getOption (args, "--start", "0").getDoubleValue();
        const double end   = getOption (args, "--end", "-1").getDoubleValue();

        Transcriber transcriber (getEmbeddedModelAssets());
        Analysis analysis;
        transcriber.analyse (*loaded.sample, start, end, analysis, {});
        const auto notes = Transcriber::makeNotes (analysis, settings);

        std::fprintf (stderr, "%d notes, analysis took %.2f s\n", (int) notes.size(), analysis.analysisSeconds);

        juce::String csv = "start_s,end_s,pitch,velocity,confidence\n";
        for (const auto& n : notes)
            csv << juce::String (n.startSeconds, 6) << "," << juce::String (n.endSeconds, 6) << ","
                << n.pitch << "," << n.getMidiVelocity() << "," << juce::String (n.confidence, 4) << "\n";

        const auto csvPath = getOption (args, "--csv");
        if (csvPath.isNotEmpty())
            juce::File::getCurrentWorkingDirectory().getChildFile (csvPath).replaceWithText (csv);
        else
            std::cout << csv;

        const auto midiPath = getOption (args, "--midi");
        if (midiPath.isNotEmpty())
        {
            const auto error = MidiExport::writeMidiFile (juce::File::getCurrentWorkingDirectory().getChildFile (midiPath),
                                                          notes, MidiExport::defaultBpm, analysis.regionStartSeconds,
                                                          file.getFileNameWithoutExtension());
            if (error.isNotEmpty())
                return fail (error);
        }
        return 0;
    }
}

int main (int argc, char* argv[])
{
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::String::fromUTF8 (argv[i]));

    try
    {
        if (args[0] == "raw")        return runRaw (args);
        if (args[0] == "transcribe") return runTranscribe (args);
    }
    catch (const std::exception& e)
    {
        return fail (e.what());
    }

    std::cerr << "usage: SampleScribeCLI transcribe <audio file> [options]\n"
                 "       SampleScribeCLI raw <input.f32> <output.pg>\n";
    return 1;
}
