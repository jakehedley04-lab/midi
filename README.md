# SampleScribe

An audio-to-MIDI VST3 instrument plugin for Windows (x64). The entire plugin
is one self-contained file, `SampleScribe.vst3` — nothing else to install. Drop in a sample,
get an accurate MIDI transcription you can preview, drag into your DAW or save.

> **Current status: Phase 1 (skeleton).** The plugin builds, opens in a DAW,
> shows its (empty) dark window and passes automated plugin tests. Sample
> loading, analysis and MIDI output arrive in later phases — see
> [Roadmap](#roadmap).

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

## Testing Phase 1

**1. In your DAW**

1. Install `SampleScribe.vst3` as above, then open your DAW and rescan plugins if it
   doesn't scan automatically.
2. Create an **instrument track** and load **SampleScribe** (listed under
   the maker name "SampleScribe", category *Instrument*).
3. Check: the window opens; the bottom bar shows your DAW's name and the
   project tempo (with *(host)* after it), and shows *playing* while the
   transport runs.
4. Resize the window, save the project, close and reopen it — the plugin
   should come back at the size you left it.
5. Remove the plugin, add it again, open/close its window a few times. No
   crashes = Phase 1 passed. ✅

**2. Automated tests (optional, to re-check yourself)** — GitHub runs these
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
  PluginEditor.h/.cpp       the plugin window
  UI/SampleScribeLookAndFeel.h/.cpp   dark theme shared by all UI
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
2. Load and play — drag-and-drop/Browse, waveform, playback, state saving.
3. First transcription — Basic Pitch, piano roll, preview synth, Drag/Save MIDI.
4. Evaluation harness — Python test set + scoring with `mir_eval`.
5. DSP front end + modes — tuning, onsets, HPSS, sample-type classifier, pYIN, drums.
6. Note repair — HMM smoothing, sub-frame timing, octave checks, confidence.
7. Max accuracy — test-time augmentation, analysis-by-synthesis.
8. (Optional) Fine-tuning.  9. (Optional) Evaluate alternative models.
