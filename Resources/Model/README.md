# Model files

These files are compiled into `SampleScribe.vst3` (nothing is installed separately).

| File | What it is | Source | Licence |
|---|---|---|---|
| `cnn_contour_model.json`, `cnn_note_model.json`, `cnn_onset_1_model.json`, `cnn_onset_2_model.json` | Spotify's Basic Pitch CNN weights (ICASSP 2022 model), in RTNeural's JSON format | NeuralNote **v1.1.0**, `Lib/ModelData/` (converted by Damien Ronssin from Basic Pitch) | Apache-2.0 (Basic Pitch © Spotify AB; conversion © Damien Ronssin) |
| `basic_pitch_frontend.bin` | Constants of Basic Pitch's audio front end: CQT kernels, anti-alias filter, per-bin scales, folded batch-norm | Exported from NeuralNote v1.1.0's `features_model.onnx` (itself from Basic Pitch) with `tools/model/export_basic_pitch_frontend.py` | Apache-2.0 |

Only NeuralNote v1.1.0 is used: later versions also contain a *non-commercial*
model (MuScriptor, CC-BY-NC-4.0), which SampleScribe does not use.

Apache License 2.0: <https://www.apache.org/licenses/LICENSE-2.0>
