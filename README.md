# SampleScribe

An audio-to-MIDI VST3 instrument plugin for Windows (x64). The entire plugin
is one self-contained file, `SampleScribe.vst3` — nothing else to install. Drop in a sample,
get an accurate MIDI transcription you can preview, drag into your DAW or save.

> **Current status: Phase 3 (first transcription).** Load a sample and it is
> turned into MIDI automatically with Spotify's Basic Pitch AI model (built
> into the plugin). See the notes in a piano roll, hear them, compare them with
> the original, then drag the MIDI into your DAW or save it. Accuracy
> improvements come in the next phases — see [Roadmap](#roadmap).

---

## Getting the plugin

There are two ways. **Option A needs no programming tools at all.**

### Option A — download a ready-made build (easiest)

Every time code is pushed to GitHub, GitHub builds and tests the plugin on a
Windows machine automatically.

1. Open the repository on GitHub and click the **Actions** tab.
2. Click the newest run of **Build (Windows)** that has a green tick ✅.
3. Scroll to **Artifacts** at the bottom and download **SampleScribe-Windows-x64**.
4. Unzip it. Inside is `SampleScribe.vst3` — that's the whole plugin.
5. Copy `SampleScribe.vst3` into `C:\Program Files\Common Files\VST3\`
   (Windows will ask for administrator permission — click **Continue**).

### Option B — build it yourself

**One-time setup (install these):**

1. **Visual Studio 2022 Community** (free) — <https://visualstudio.microsoft.com/vs/>.
   In the installer, tick the workload **"Desktop development with C++"**.
   (This also installs CMake.)
2. **Git for Windows** — <https://git-scm.com/download/win>. Accept the defaults.

**Get the code** — put it in a short path such as `C:\dev\SampleScribe`
(very long folder paths can break Windows builds):

```bash
git clone https://github.com/jakehedley04-lab/midi.git C:\dev\SampleScribe
```

**Build:**

1. Press Start, type **"x64 Native Tools Command Prompt for VS 2022"** and open it.
2. Go to the code folder:

   ```bash
   cd /d C:\dev\SampleScribe
   ```

3. Run the build script:

   ```bash
   build.bat
   ```

   The first build downloads JUCE and RTNeural and takes roughly 5–10 minutes. Later
   builds are much quicker. When it finishes it prints where the plugin is:
   `build\Source\SampleScribe_artefacts\Release\VST3\SampleScribe.vst3`

4. Install it: copy `SampleScribe.vst3` into
   `C:\Program Files\Common Files\VST3\` — or, as a shortcut, right-click
   `install.bat` → **Run as administrator**, which does the copy for you.

---

## Testing Phase 3

Load SampleScribe on an **instrument track** in your DAW. A good first test is
a short piano or synth phrase (a few chords and a melody), 5–30 seconds long.

**Loading and analysis**

1. Drag a WAV/AIFF/FLAC/MP3/OGG file onto the plugin window (or click
   **Browse...**). The waveform appears and analysis starts by itself: a
   progress bar shows how far it is. Most samples take a few seconds; a
   5-minute file can take up to a minute. Your DAW keeps playing normally meanwhile.
2. When it finishes, the notes appear in the **piano roll** (the big panel
   in the middle). Brighter notes = the model is more sure about them.
   Hover over a note to see its name, timing, velocity and confidence.
3. **Cancel** — load a long file and click **Cancel** while it analyses. It
   should stop straight away. **Analyse** starts it again.

**Choosing the part to transcribe**

4. Drag the white handles at the edges of the waveform. About half a second
   after you let go, just the selected part is analysed again. Double-click
   the waveform to go back to the whole sample.

**Settings** (bottom left — the notes update instantly, no re-analysis)

5. **Note sensitivity** — higher finds more notes (including quiet ones and
   some wrong ones); lower keeps only the clearest. Default 70%.
6. **Split sensitivity** — higher splits a repeated note into separate notes
   more readily. Default 50%.
7. **Min note length** — shorter notes are left out. Default 128 ms.

**Listening**

8. Choose what **Play** plays: **Original** (the sample), **MIDI** (the notes,
   through a simple built-in piano-like sound) or **Both** (to compare).
   Loop works for all three.
9. **MIDI out** (on by default) — while playing, the notes are also sent out of
   the plugin as MIDI. To record them, set another instrument track's MIDI
   input to this track (how depends on the DAW; not all DAWs support plugin
   MIDI output).

**Getting the MIDI into your DAW**

10. **Drag MIDI** — press on the **Drag MIDI** handle and drag it onto a track
    in your DAW (or onto the desktop). A `.mid` file is dropped there. The
    MIDI starts at the beginning of the selected part of the sample.
11. **Save MIDI...** — saves a `.mid` file wherever you choose.
12. MIDI files use 960 ticks per beat and your project's tempo (shown in the
    status bar as "(host)"); if the DAW hasn't told the plugin its tempo yet
    (press play in the DAW once), 120 BPM is used. Either way the notes sit at
    the right times in seconds.

**Saving with the project**

13. Save the project, close and reopen it. The sample, the selection, the
    settings, the playback mode and the notes all come back — the notes appear
    immediately, without analysing again.

Things to know:
- Basic Pitch works best on **pitched, melodic material**: piano, guitar,
  synths, vocals, bass. Drums and heavy effects give poor results (dedicated
  drum and mode handling come in Phase 5).
- Notes are found between A0 and C8 (the piano range).
- The piano roll labels middle C (MIDI note 60) as **C3**, like Ableton,
  Cubase and Logic. (FL Studio calls the same note C5.)
- MP3 files start about 25 ms "late" because of how the MP3 format pads the
  start of every file, so their MIDI is about 25 ms late too. Use WAV, AIFF or
  FLAC for the tightest timing (a fix is planned for Phase 5).

### Still works from Phase 2

- Samples up to **5 minutes**; files with more than 2 channels use the first two.
- The sample is **linked, not copied** into your project: if you move the file,
  the plugin shows "File not found" — reload it with Browse.
- Loading samples or analysing never makes the DAW's audio stutter.

**Automated tests (optional, to re-check yourself)** — GitHub runs these
on every push (see Option A); the results are in the Actions log.

- The Windows build also checks that SampleScribe's engine finds **exactly the
  same notes** as Spotify's official Basic Pitch on a test recording
  (`tests/check_reference_notes.py`).
- [pluginval](https://github.com/Tracktion/pluginval/releases): download
  `pluginval_Windows.zip`, unzip, open it, click **Select plugin…**, choose
  `SampleScribe.vst3`, set *Strictness level* to **10** and click **Test**.
  It should end with `SUCCESS`.

---

## Project layout

```
CMakeLists.txt              top-level build script (downloads JUCE 8.0.15, RTNeural)
Resources/Model/            the Basic Pitch AI model (compiled into the plugin)
Source/
  CMakeLists.txt            plugin definition (VST3 instrument) + optional CLI tool
  PluginProcessor.h/.cpp    the audio engine the DAW talks to
  PluginEditor.h/.cpp       the plugin window
  Core/RealtimeHandoff.h    lock-free hand-over of data to the audio thread
  Core/AnalysisJob.*        runs transcriptions on a background thread
  Engine/                   non-UI analysis code (also used by the CLI tool)
    LoadedSample.h          a decoded sample + its silence-trimmed region
    SampleLoader.*          background file decoding, silence trimming
    Resampler.*             high-quality sample-rate conversion
    Transcriber.*           sample -> notes (the whole pipeline)
    BasicPitch/             Basic Pitch in C++: front end (CQT), CNN, note creation
    MidiExport.*            writing .mid files
  Playback/SamplePlayer.*   real-time playback of the original sample
  Playback/PreviewSynth.*   built-in synth + MIDI output, in sync with playback
  UI/                       theme, waveform, piano roll, Drag MIDI handle
tests/                      engine regression test (run by the Windows build)
tools/cli/                  SampleScribeCLI: transcribe from a terminal (developers)
tools/model/                exports the model's front-end constants (developers)
tools/validation/           compares the engine with the official Basic Pitch (developers)
build.bat                   one-click Windows build
install.bat                 optional: copies the built .vst3 into Common Files\VST3 (admin)
.github/workflows/          automatic Windows build + tests + pluginval + VST3 validator
THIRD_PARTY_LICENSES.md     licence of every third-party component
```

## Licences

See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md). **Important:** JUCE
is dual-licensed (AGPLv3 or a commercial JUCE licence). That's fine for
personal use, but read that file before distributing the plugin.

## Roadmap

1. ✅ **Skeleton** — builds, loads in a DAW, passes pluginval.
2. ✅ **Load and play** — drag-and-drop/Browse, waveform, playback, state saving.
3. ✅ **First transcription** — Basic Pitch, piano roll, preview synth, Drag/Save MIDI.
4. Evaluation harness — Python test set + scoring with `mir_eval`.
5. DSP front end + modes — tuning, onsets, HPSS, sample-type classifier, pYIN, drums.
6. Note repair — HMM smoothing, sub-frame timing, octave checks, confidence.
7. Max accuracy — test-time augmentation, analysis-by-synthesis.
8. (Optional) Fine-tuning.  9. (Optional) Evaluate alternative models.
