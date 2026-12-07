# Third-party components and licences

Every third-party component used by SampleScribe is listed here, with its
licence and how it is used. This file is updated whenever a component is added.

**Project rule:** only permissive licences (MIT, BSD, Apache-2.0) for code and
models that end up inside the plugin. JUCE is the one deliberate exception —
see the note below.

## Shipped inside the plugin

| Component | Version | Licence | Used for |
|---|---|---|---|
| [JUCE](https://github.com/juce-framework/JUCE) | 8.0.15 | **AGPLv3 _or_ commercial JUCE 8 licence** (dual) | Plugin framework, UI, audio file reading |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk) (bundled with JUCE) | 3.8.x | MIT | VST3 plugin format |
| JUCE's bundled FLAC decoder (libFLAC) | bundled | BSD-3-Clause | Reading .flac files (from Phase 2) |
| JUCE's bundled Ogg Vorbis decoder (libogg / libvorbis) | bundled | BSD-3-Clause | Reading .ogg files (from Phase 2) |
| JUCE's MP3 decoder | bundled | Part of JUCE (licence as JUCE) | Reading .mp3 files (from Phase 2) |
| [Basic Pitch](https://github.com/spotify/basic-pitch) model by Spotify | 0.4.0 (ICASSP 2022 model) | Apache-2.0 | The transcription AI model (weights and the front-end constants in `Resources/Model/`) and the note-creation algorithm, ported to C++ (`Source/Engine/BasicPitch/`) |
| [NeuralNote](https://github.com/DamRsn/NeuralNote) by Damien Ronssin | **v1.1.0 only** | Apache-2.0 | Basic Pitch CNN converted to RTNeural format (`Resources/Model/cnn_*.json`) and the frame-by-frame CNN runner (`BasicPitchCNN.*`, adapted). Later NeuralNote versions add a *non-commercial* model (MuScriptor, CC-BY-NC) — **nothing from those versions is used.** |
| [RTNeural](https://github.com/jatinchowdhury18/RTNeural) | commit c74c295 | BSD-3-Clause | Runs the neural network (STL back end) |
| [nlohmann/json](https://github.com/nlohmann/json) (bundled with RTNeural) | bundled | MIT | Reading the model files |

### ⚠️ Note on JUCE's licence

JUCE is **not** a permissive licence. It was required by the project spec, so
it is used, but you must pick one of its two options before you distribute
SampleScribe to anyone:

1. **AGPLv3** — free, but you must publish the plugin's full source code under
   the AGPLv3 to anyone you give the plugin to.
2. **JUCE commercial licence** — lets you keep your source closed. JUCE 8 has a
   free "Starter" tier for individuals/companies under a revenue limit, and
   paid tiers above it. Check the current terms at
   <https://juce.com/get-juce/> and <https://juce.com/legal/juce-8-licence/>.

For personal use (building it for yourself), either option is fine.

The VST3 SDK switched to the MIT licence in version 3.8, so it no longer needs
a separate Steinberg licence agreement. Steinberg's
[VST3 usage guidelines](https://steinbergmedia.github.io/vst3_dev_portal/) still
apply to use of the VST logo and trademark.

Notes:
* RTNeural's source tree also contains Eigen (MPL-2.0) and xsimd (BSD-3-Clause).
  SampleScribe uses RTNeural's plain C++ ("STL") back end, so **neither is
  compiled into the plugin**; they are only downloaded alongside RTNeural.
* No ONNX Runtime is needed: Basic Pitch's audio front end (the constant-Q
  transform) is reimplemented in plain C++ and checked against the original.
* Apache-2.0 requires keeping the copyright/licence notices and stating
  changes: the adapted files say so at the top.

## Development / testing tools only (not shipped in the plugin)

| Tool | Licence | Used for |
|---|---|---|
| [basic-pitch](https://github.com/spotify/basic-pitch) Python package | Apache-2.0 | Reference results for the engine tests (`tools/validation/`) and exporting the front-end constants (`tools/model/`) |
| [ONNX Runtime](https://github.com/microsoft/onnxruntime), [ONNX](https://github.com/onnx/onnx) (Python) | MIT / Apache-2.0 | Running the reference model in those tools |
| [NumPy](https://numpy.org) | BSD-3-Clause | Those tools |
| [pluginval](https://github.com/Tracktion/pluginval) | GPLv3 | Automated plugin testing (run separately; not linked into the plugin) |
| Steinberg VST3 `validator` (from the VST3 SDK) | MIT | Automated VST3 conformance testing |
| [CMake](https://cmake.org) | BSD-3-Clause | Build system |
