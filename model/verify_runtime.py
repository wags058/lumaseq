"""Compare portable C inference with the selected Keras model (Linux/WSL)."""

import argparse
import ctypes
import json
import subprocess
import tempfile
import time
from pathlib import Path


def main():
    firmware = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--fixtures", type=Path, default=firmware / "tests/fixtures/morse_receive.npz"
    )
    args = parser.parse_args()

    # Training dependencies are only needed for this offline numerical check.
    import numpy as np
    import tensorflow as tf

    with np.load(args.fixtures) as fixture:
        samples = fixture["x"].astype("uint8").reshape(-1, 64)
        labels = fixture["y"]
        expected = fixture["expected"]
    with tempfile.TemporaryDirectory() as folder:
        library = Path(folder) / "runtime.so"
        subprocess.run(
            [
                "gcc",
                "-shared",
                "-fPIC",
                "-O3",
                "-I" + str(firmware / "include"),
                "-I" + str(firmware / "model"),
                str(firmware / "src/morse_nn.c"),
                "-lm",
                "-o",
                str(library),
            ],
            check=True,
        )
        native = ctypes.CDLL(str(library))
        predict = native.morse_nn_predict
        predict.argtypes = [
            ctypes.POINTER(ctypes.c_uint8),
            ctypes.POINTER(ctypes.c_float),
        ]
        predict.restype = ctypes.c_int
        model = tf.keras.models.load_model(firmware / "model/selected.keras", compile=False)
        keras = np.asarray(
            model(samples[..., None].astype("float32") / 255, training=False)["character"]
        )
        output = np.empty((len(samples), 36), "float32")
        start = time.perf_counter()
        for index in range(len(samples)):
            predict(
                samples[index].ctypes.data_as(ctypes.POINTER(ctypes.c_uint8)),
                output[index].ctypes.data_as(ctypes.POINTER(ctypes.c_float)),
            )
        report = {
            "examples": len(samples),
            "argmax_agreement": float(np.mean(output.argmax(1) == keras.argmax(1))),
            "keras_accuracy": float(np.mean(keras.argmax(1) == labels)),
            "portable_accuracy": float(np.mean(output.argmax(1) == labels)),
            "max_logit_difference": float(np.max(np.abs(output - keras))),
            "host_seconds": time.perf_counter() - start,
            "note": "Synthetic envelopes; board latency and microphone accuracy are separate",
        }
        np.testing.assert_array_equal(output.argmax(1), expected)
        if report["argmax_agreement"] < 0.97:
            raise AssertionError("Portable C predictions diverged from the selected model")
        if not np.isfinite(output).all():
            raise AssertionError("Portable C returned non-finite logits")
        (firmware / "model/runtime_verification.json").write_text(
            json.dumps(report, indent=2) + "\n", encoding="utf-8"
        )
        print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
