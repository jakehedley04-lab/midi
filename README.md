# SampleScribe

An audio-to-MIDI VST3 instrument plugin for Windows (x64). The entire plugin
is one self-contained file, `SampleScribe.vst3` — nothing else to install. Drop in a sample,
get an accurate MIDI transcription you can preview, drag into your DAW or save.

> **Current status: Phase 2 (load and play).** Load a sample by dragging it
> onto the window or clicking Browse, see its waveform, play it back, and have
> it reloaded with your project. Transcription to MIDI arrives in Phase 3 —
> see [Roadmap](#roadmap).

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

   The first build downloads JUCE and takes roughly 5–10 minutes. Later
   builds are much quicker. When it finishes it prints where the plugin is:
   `build\Source\SampleScribe_artefacts\Release\VST3\SampleScribe.vst3`

4. Install it: copy `SampleScribe.vst3` into
   `C:\Program Files\Common Files\VST3\` — or, as a shortcut, right-click
   `install.bat` → **Run as administrator**, which does the copy for you.

---

## Testing Phase 2

Load SampleScribe on an **instrument track** in your DAW, then:

1. **Drag and drop** — drag a WAV/AIFF/FLAC/MP3/OGG file from File Explorer
   (or your DAW's browser) onto the plugin window. While you drag, the panel
   lights up with "Drop to load". The waveform should appear.
2. **Browse** — click **Browse...** (top right) and pick a file. Same result.
3. **Waveform** — silent parts at the start and end are dimmed, with a thin
   line marking where the sound begins and ends. The line under the waveform
   shows the file name, length, sample rate, mono/stereo, and where the sound
   starts and ends.
4. **Choose the part to analyse** — drag the white handles at the left and
   right edges of the waveform inwards. The parts outside go dark; only the
   selected part is played and (from Phase 3) turned into MIDI. Double-click
   the waveform to select the whole sample again. The selection is saved with
   the project.
5. **Play** — click **Play**. You should hear the sample at the right pitch
   (whatever your DAW's sample rate is) and see a white playhead move across.
   The button turns into **Stop**. Click **Loop** to make it repeat.
6. **Save with project** — load a sample, drag the handles, turn Loop on, save the project,
   close and reopen it. The same sample should reload automatically and Loop
   and the selection should be as you left them. The window should reopen at the size you left it.
7. **Moved file** — rename or move that sample in Explorer, then reopen the
   project. The plugin should show "File not found" with the old path
   (instead of crashing), and keep that path in the project until you load
   a different sample.
8. **No glitches** — while the DAW is playing something else, load a few
   samples in a row. The DAW's audio should never stutter.

Notes:
- Samples up to **5 minutes** are accepted (longer files get a clear message).
  Files with more than 2 channels use the first two.
- The sample is **linked, not copied** into your project (like most samplers):
  if you move the file, reload it with Browse.
- MP3 files start about 25 ms "late" because of how the MP3 format pads the
  start of every file. For the most accurate timing use WAV, AIFF or FLAC.
  (A fix for this is planned for the analysis stage.)

**Automated tests (optional, to re-check yourself)** — GitHub runs these
on every push (see Option A); the results are in the Actions log.

- [pluginval](https://github.com/Tracktion/pluginval/releases): download
  `pluginval_Windows.zip`, unzip, open it, click **Select plugin…**, choose
  `SampleScribe.vst3`, set *Strictness level* to **10** and click **Test**.
  It should end with `SUCCESS`.

---

## Project layout

```
CMakeLists.txt              top-level build script (downloads JUCE 8.0.15)
Source/
  CMakeLists.txt            plugin definition (VST3 instrument)
  PluginProcessor.h/.cpp    the audio engine the DAW talks to
  PluginEditor.h/.cpp       the plugin window (drop zone, Browse, transport)
  Core/RealtimeHandoff.h    lock-free hand-over of data to the audio thread
  Engine/                   non-UI analysis code (reusable outside the plugin)
    LoadedSample.h          a decoded sample + its silence-trimmed region
    SampleLoader.h/.cpp     background file decoding, silence trimming
  Playback/SamplePlayer.*   real-time playback of the original sample
  UI/SampleScribeLookAndFeel.*   dark theme shared by all UI
  UI/WaveformView.*         waveform display
build.bat                   one-click Windows build
install.bat                 optional: copies the built .vst3 into Common Files\VST3 (admin)
.github/workflows/          automatic Windows build + pluginval + VST3 validator
THIRD_PARTY_LICENSES.md     licence of every third-party component
```

## Licences

See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md). **Important:** JUCE
is dual-licensed (AGPLv3 or a commercial JUCE licence). That's fine for
personal use, but read that file before distributing the plugin.

## Roadmap

1. ✅ **Skeleton** — builds, loads in a DAW, passes pluginval.
2. ✅ **Load and play** — drag-and-drop/Browse, waveform, playback, state saving.
3. First transcription — Basic Pitch, piano roll, preview synth, Drag/Save MIDI.
4. Evaluation harness — Python test set + scoring with `mir_eval`.
5. DSP front end + modes — tuning, onsets, HPSS, sample-type classifier, pYIN, drums.
6. Note repair — HMM smoothing, sub-frame timing, octave checks, confidence.
7. Max accuracy — test-time augmentation, analysis-by-synthesis.
8. (Optional) Fine-tuning.  9. (Optional) Evaluate alternative models.
