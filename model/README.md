# Selected Morse receive model

`selected.keras` is the sole retained trained model: coherent timing, epoch 24, two forward LSTM layers with 120 units each and ordinal slot pooling. The deployed classification path includes a causal Conv1D stem, both LSTMs, ordinal/slot projections, element context, and the character head. Unused auxiliary training heads are excluded from C inference.

Input: 64 amplitude samples at 16 Hz, normalized to 0–1. Firmware accepts uint8 samples and divides by 255. Output: A–Z then 0–9. Microphone tone extraction, isolated-character framing and spaces are handled on the computer. This is a first fixed-speed receiver, not an end-to-end raw-audio or automatic-speed model.

`morse_weights.inc` contains symmetric int8 matrices and float32 biases. Activations and accumulation use float32. This avoids storing float32 matrices on the board; it is not a fully integer neural runtime. `src/morse_nn.c` implements the exported graph and is called by only one inference thread because its history buffer is static. `model.json` records the source model SHA-256 and deployment shape.

## Reproduce the export

With TensorFlow and NumPy installed, run `python model/export_model.py model/selected.keras model`. No archived experimental module is needed. Commit regenerated weights and provenance together when changing the model, and increment its protocol ID if its input/output contract changes.

On Linux or WSL with GCC, TensorFlow and NumPy, run:

```
python model/verify_runtime.py --fixtures ../nodelink/tests/fixtures/morse_receive.npz
```

Paths above assume sibling repositories. The script compiles the C runtime into a temporary shared library, compares against Keras, checks saved expected predictions, and writes `runtime_verification.json`. It checks numerical portability; these synthetic fixtures do not measure real microphone performance. Current agreement is 99.44%; C and Keras both classify 87.22% correctly on the 360-example fixture. The original benchmark score was about 54.47%; the separate timing/noise benchmark score was 86.82%.

## Build

Use the existing signed release builder from the firmware repository:

```
python tools/build_release.py --sdk C:/ncs/v3.4.3 --toolchain C:/ncs/toolchains/5f5ef0cea0 --build-dir build-morse-receive --version 1.0.4+0
```

The local package is `releases/lumaseq-1.0.4+0.nlfw`; it is not published automatically. Existing signing keys stay outside Git. Development board target: `nrf54lm20dk/nrf54lm20b/cpuapp`. See the NodeLink Morse receive documentation for microphone use and the BLE protocol. Dataset attribution is preserved in `DATASET_LICENSE.txt`.

Measured on-board inference is about 1.27 seconds per character with the neural source compiled at `-O3`. Application flash use is 424,632 bytes of the 974,698-byte slot; RAM use is 101,244 bytes of 511 KiB. Allow BLE overhead and pauses during initial live tests. These are prototype throughput limits, separate from model accuracy.
