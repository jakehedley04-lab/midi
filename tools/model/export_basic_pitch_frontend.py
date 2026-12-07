"""
Exports the constants of Basic Pitch's audio front end (CQT + normalised log +
batch-norm) from an ONNX file into the small binary file the plugin embeds:

    Resources/Model/basic_pitch_frontend.bin

Source model: NeuralNote v1.1.0 "features_model.onnx" (Apache-2.0), which is
the front end of Spotify's Basic Pitch (Apache-2.0). Its CQT kernels are
identical to those in basic-pitch's official nmp.onnx.

Usage (needs: pip install onnx numpy):
    curl -LO https://raw.githubusercontent.com/DamRsn/NeuralNote/v1.1.0/Lib/ModelData/features_model.onnx
    python export_basic_pitch_frontend.py features_model.onnx ../../Resources/Model/basic_pitch_frontend.bin

File layout (little-endian):
    char[4]  "SSFE"
    uint32   version (1)
    float32  kernelReal[36][256]   CQT kernels, real part (one octave, 36 bins)
    float32  kernelImag[36][256]   CQT kernels, imaginary part
    float32  lowpass[256]          anti-alias filter used before each 2x downsample
    float32  binScale[309]         per-bin normalisation of the CQT magnitude
    float32  bnScale               folded batch-norm: x * bnScale + bnOffset
    float32  bnOffset
"""
import struct
import sys

import numpy as np
import onnx
from onnx import numpy_helper


def main(src, dst):
    model = onnx.load(src)
    consts = {t.name: numpy_helper.to_array(t) for t in model.graph.initializer}

    kernel_real = consts["model_1/cqt2010v2_1/conv1d_15/ExpandDims_1:0"].reshape(36, 256)
    kernel_imag = consts["model_1/cqt2010v2_1/conv1d_16/ExpandDims_1:0"].reshape(36, 256)
    lowpass     = consts["model_1/cqt2010v2_1/conv1d_17/ExpandDims_1:0"].reshape(256)
    bin_scale   = consts["model_1/cqt2010v2_1/Sqrt:0"].reshape(309)
    bn_scale    = float(consts["model_1/10086:0"])
    bn_offset   = float(consts["model_1/tf.__operators__.add_1/y:0"])

    with open(dst, "wb") as f:
        f.write(b"SSFE")
        f.write(struct.pack("<I", 1))
        for arr in (kernel_real, kernel_imag, lowpass, bin_scale):
            f.write(np.ascontiguousarray(arr, dtype="<f4").tobytes())
        f.write(struct.pack("<ff", bn_scale, bn_offset))

    print(f"wrote {dst}: bnScale={bn_scale}, bnOffset={bn_offset}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
