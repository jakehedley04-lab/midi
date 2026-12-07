"""
Regression test: SampleScribe's engine must find exactly the same notes as the
official basic-pitch 0.4.0 (Python + ONNX) on a test recording.

Usage:  python tests/check_reference_notes.py <path to SampleScribeCLI>

Uses only the Python standard library. Exit code 0 = identical notes.
The expected notes were produced with basic-pitch's own code (default settings);
regenerate them with tools/validation/compare_with_basic_pitch.py --write-expected.
"""
import os
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
audio = os.path.join(here, "data", "poly_6s_22050.f32")
expected_file = os.path.join(here, "data", "poly_6s_expected_notes.csv")
posteriorgram_file = os.path.join(here, "data", "poly_6s.pg.tmp")

def parse(lines):
    notes = set()
    for line in lines:
        line = line.strip()
        if line and not line.startswith("#"):
            start, end, pitch = line.split(",")[:3]
            notes.add((int(start), int(end), int(pitch)))
    return notes

cli = sys.argv[1]
result = subprocess.run([cli, "raw", audio, posteriorgram_file], capture_output=True, text=True)
if os.path.exists(posteriorgram_file):
    os.remove(posteriorgram_file)
if result.returncode != 0:
    print(result.stderr)
    sys.exit("SampleScribeCLI failed")

ours = parse(result.stdout.splitlines())
with open(expected_file) as f:
    expected = parse(f)

print(f"basic-pitch reference: {len(expected)} notes, SampleScribe: {len(ours)} notes")
if ours != expected:
    for n in sorted(expected - ours):
        print("  missing:", n)
    for n in sorted(ours - expected):
        print("  extra:  ", n)
    sys.exit("FAILED: notes differ from the basic-pitch reference")
print("OK: identical notes")
