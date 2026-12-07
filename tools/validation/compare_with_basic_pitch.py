"""
Compares SampleScribe's C++ engine with the official basic-pitch (Python, ONNX).

Developer tool (not needed to build or use the plugin).

Setup (once):
    python -m venv venv
    venv/bin/pip install numpy onnxruntime scipy librosa resampy mir_eval pretty_midi
    venv/bin/pip install --no-deps basic-pitch==0.4.0

Usage:
    venv/bin/python compare_with_basic_pitch.py <SampleScribeCLI> <audio.f32> [--write-expected notes.csv]

<audio.f32> is raw mono float32 audio at 22050 Hz (the model's own rate, so both
sides see identical input). The script runs basic-pitch's exact windowing and
note-creation code with its ONNX model, runs `SampleScribeCLI raw` on the same
audio, and reports the largest difference in the model outputs and whether the
notes are identical. With --write-expected it also writes the reference notes
in the format tests/check_reference_notes.py expects.
"""
import pathlib
import subprocess
import sys
import tempfile

import numpy as np
import onnxruntime as ort
import basic_pitch
from basic_pitch import note_creation as nc
from basic_pitch.constants import AUDIO_N_SAMPLES, FFT_HOP
from basic_pitch.inference import unwrap_output, window_audio_file

OUTPUT_NAMES = {"StatefulPartitionedCall:1": "note",
                "StatefulPartitionedCall:2": "onset",
                "StatefulPartitionedCall:0": "contour"}


def run_reference(audio):
    """basic_pitch.inference.run_inference(), on audio that is already 22050 Hz mono."""
    model = pathlib.Path(basic_pitch.__file__).parent / "saved_models/icassp_2022/nmp.onnx"
    session = ort.InferenceSession(str(model))
    input_name = session.get_inputs()[0].name
    names = [o.name for o in session.get_outputs()]

    overlap = 30 * FFT_HOP
    hop = AUDIO_N_SAMPLES - overlap
    padded = np.concatenate([np.zeros(overlap // 2, np.float32), audio])

    outputs = {n: [] for n in names}
    for window, _ in window_audio_file(padded, hop):
        for name, value in zip(names, session.run(names, {input_name: window[None].astype(np.float32)})):
            outputs[name].append(value)
    return {OUTPUT_NAMES[n]: unwrap_output(np.concatenate(v), len(audio), 30) for n, v in outputs.items()}


def reference_notes(pg):
    return nc.output_to_notes_polyphonic(pg["note"].copy(), pg["onset"].copy(), onset_thresh=0.5,
                                         frame_thresh=0.3, min_note_len=11, infer_onsets=True,
                                         max_freq=None, min_freq=None, melodia_trick=True)


def run_samplescribe(cli, audio_path):
    with tempfile.TemporaryDirectory() as tmp:
        pg_path = pathlib.Path(tmp) / "out.pg"
        out = subprocess.run([cli, "raw", audio_path, str(pg_path)], check=True, capture_output=True, text=True)
        data = pg_path.read_bytes()
    n = int(np.frombuffer(data[:4], "<i4")[0])
    values = np.frombuffer(data[4:], np.float32)
    pg = {"note": values[:n * 88].reshape(n, 88),
          "onset": values[n * 88:2 * n * 88].reshape(n, 88),
          "contour": values[2 * n * 88:].reshape(n, 264)}
    notes = [tuple(int(x) for x in line.split(",")[:3]) for line in out.stdout.split()]
    return pg, notes


def main():
    cli, audio_path = sys.argv[1], sys.argv[2]
    audio = np.fromfile(audio_path, dtype=np.float32)

    ref = run_reference(audio)
    ours, our_notes = run_samplescribe(cli, audio_path)

    print(f"frames: basic-pitch {ref['note'].shape[0]}, SampleScribe {ours['note'].shape[0]}")
    for key in ("note", "onset", "contour"):
        diff = np.abs(ref[key] - ours[key])
        print(f"  {key:8s} max difference {diff.max() if diff.size else 0:.2e}")

    ref_notes = sorted((s, e, p) for s, e, p, _ in reference_notes(ref))
    our_notes = sorted(our_notes)
    print(f"notes: basic-pitch {len(ref_notes)}, SampleScribe {len(our_notes)}, "
          f"identical: {ref_notes == our_notes}")

    if "--write-expected" in sys.argv:
        path = sys.argv[sys.argv.index("--write-expected") + 1]
        with open(path, "w") as f:
            f.write("# Notes basic-pitch 0.4.0 (nmp.onnx, default settings) finds\n# start_frame,end_frame,pitch\n")
            for s, e, p in ref_notes:
                f.write(f"{s},{e},{p}\n")
        print("wrote", path)

    sys.exit(0 if ref_notes == our_notes else 1)


if __name__ == "__main__":
    main()
