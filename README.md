# SampleScribe

An audio-to-MIDI VST3 instrument plugin for Windows (x64). Drop in a sample,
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
4. Unzip it. Inside you'll find `SampleScribe.vst3`, `SampleScribe.exe`
   (the standalone app) and `install.bat`.
5. Right-click `install.bat` → **Run as administrator** to install the VST3.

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
   builds are much quicker. When it finishes it prints where the files are:
   - VST3: `build\Source\SampleScribe_artefacts\Release\VST3\SampleScribe.vst3`
   - Standalone: `build\Source\SampleScribe_artefacts\Release\Standalone\SampleScribe.exe`

4. Install the VST3: in File Explorer, right-click `install.bat` →
   **Run as administrator**. It copies the plugin to
   `C:\Program Files\Common Files\VST3\`.

---

## Testing Phase 1

**1. Standalone app** — double-click `SampleScribe.exe`. You should see a
dark window titled *SampleScribe* with the message "SampleScribe is loaded and
running." The bar at the bottom shows *Standalone app*, your sample rate and
block size. Drag the bottom-right corner — the window should resize smoothly.
(*Options* at the top-left sets the audio device.)

**2. In your DAW**

1. Install the VST3 as above, then open your DAW and rescan plugins if it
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

**3. Automated tests (optional, to re-check yourself)** — GitHub runs these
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
  CMakeLists.txt            plugin definition (VST3 + Standalone, instrument)
  PluginProcessor.h/.cpp    the audio engine the DAW talks to
  PluginEditor.h/.cpp       the plugin window
  UI/SampleScribeLookAndFeel.h/.cpp   dark theme shared by all UI
build.bat                   one-click Windows build
install.bat                 copies the VST3 into Common Files\VST3 (admin)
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
