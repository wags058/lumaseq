"""Check the native classifier against saved on-board regression inputs."""

import argparse
import ctypes
import json
import math
from pathlib import Path

ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    parser.add_argument("fixtures", type=Path)
    args = parser.parse_args()
    library = ctypes.CDLL(str(args.library.resolve()))
    predict = library.morse_nn_predict
    predict.argtypes = [ctypes.POINTER(ctypes.c_uint8), ctypes.POINTER(ctypes.c_float)]
    predict.restype = ctypes.c_int
    fixtures = json.loads(args.fixtures.read_text(encoding="utf-8"))

    def check(samples):
        envelope = (ctypes.c_uint8 * 64)(*samples)
        logits = (ctypes.c_float * 36)()
        label = predict(envelope, logits)
        assert 0 <= label < len(ALPHABET), label
        assert all(math.isfinite(value) for value in logits)
        assert label == max(range(36), key=lambda index: logits[index])
        return ALPHABET[label]

    for index, fixture in enumerate(fixtures):
        result = check(fixture["samples"])
        assert result == fixture["expected"], (index, result, fixture["expected"])
    # Calls must reset recurrent state even after unrelated inputs.
    check([0] * 64)
    check([255] * 64)
    assert check(fixtures[0]["samples"]) == fixtures[0]["expected"]
    print(f"{len(fixtures)} portable predictions and recurrent-state reset passed")


if __name__ == "__main__":
    main()
