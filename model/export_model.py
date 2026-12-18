"""Export the selected Keras character path as portable quantized C weights."""

import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
import tensorflow as tf

# Shapes after flattening the causal Conv1D kernel for the portable runtime.
SHAPES = {
    "local_features": ((3, 32), (32,)),
    "timing_lstm_1": ((33, 480), (120, 480), (480,)),
    "timing_lstm_2": ((120, 480), (120, 480), (480,)),
    "ordinal": ((120, 6), (6,)),
    "slot_projection": ((120, 16), (16,)),
    "slot_embedding": ((18, 24), (24,)),
    "elements": ((24, 3), (3,)),
    "character_features": ((381, 64), (64,)),
    "character": ((64, 36), (36,)),
}


def export(source, destination):
    model = tf.keras.models.load_model(source, compile=False)
    if model.input_shape != (None, 64, 1):
        raise ValueError("The portable decoder requires one input of shape (64, 1)")
    lines = [
        "/* Generated from the selected model. Do not edit. */",
        "#include <stdint.h>",
        "struct matrix { const int8_t *w; float scale; unsigned rows, cols; };",
    ]
    for name, expected in SHAPES.items():
        layer = model.get_layer(name)
        raw = layer.get_weights()
        values = [v.reshape((-1, v.shape[-1])) for v in raw[:-1]] + [raw[-1].ravel()]
        actual = tuple(v.shape for v in values)
        if actual != expected or not all(np.isfinite(v).all() for v in values):
            raise ValueError(f"Unsupported weights for {name}: {actual}; expected {expected}")
        for i, value in enumerate(values[:-1]):
            kind = "kernel" if i == 0 else "recurrent"
            value = value.reshape((-1, value.shape[-1]))
            scale = max(float(np.max(np.abs(value))) / 127, 1e-12)
            quant = np.clip(np.rint(value / scale), -127, 127).astype("int8")
            symbol = name + "_" + kind
            lines.append("static const int8_t W_" + symbol + "[] = {")
            flat = quant.ravel()
            lines += [
                ",".join(str(int(v)) for v in flat[j : j + 64]) + ","
                for j in range(0, len(flat), 64)
            ]
            lines.append("};")
            lines.append(
                "static const struct matrix "
                + symbol
                + " = { W_"
                + symbol
                + ", "
                + format(scale, ".9e")
                + "f, "
                + str(value.shape[0])
                + ", "
                + str(value.shape[1])
                + " };"
            )
        bias = values[-1].ravel()
        lines.append(
            "static const float B_"
            + name
            + "[] = {"
            + ",".join(format(float(v), ".9e") + "f" for v in bias)
            + "};"
        )
    destination.mkdir(parents=True, exist_ok=True)
    (destination / "morse_weights.inc").write_text("\n".join(lines) + "\n", encoding="utf-8")
    (destination / "model.json").write_text(
        json.dumps(
            {
                "source_sha256": hashlib.sha256(Path(source).read_bytes()).hexdigest(),
                "alphabet": "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789",
                "input": [64, 1],
                "envelope_rate_hz": 16,
                "lstm_units": 120,
                "format": "symmetric int8 matrices, float32 biases/activations",
                "scope": "isolated A-Z/0-9 envelopes; segmentation and tone extraction on PC",
                "selected_model": "coherent timing 120, epoch 24, direct character output",
            },
            indent=2,
        ),
        encoding="utf-8",
    )


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("source", type=Path)
    p.add_argument("destination", type=Path)
    a = p.parse_args()
    export(a.source, a.destination)
