# Selected Morse receive model

**Status: experimental and unfinished.** This is the current model used by the
receiver prototype, not a finished decoder. Export verification and saved
synthetic predictions check the implementation; they do not establish reliable
recognition from a microphone. Accuracy, framing, and sustained throughput need
further work before this can be treated as a dependable receiver.

`selected.keras` is the sole retained trained model: coherent timing, epoch 24, two forward LSTM layers with 120 units each and ordinal slot pooling. The deployed classification path includes a causal Conv1D stem, both LSTMs, ordinal/slot projections, element context, and the character head. Unused auxiliary training heads are excluded from C inference.

Input: 64 amplitude samples at 16 Hz, normalized to 0–1. Firmware accepts uint8 samples and divides by 255. Output: A–Z then 0–9. Microphone tone extraction, isolated-character framing and spaces are handled on the computer. This is a first fixed-speed receiver, not an end-to-end raw-audio or automatic-speed model.

`morse_weights.inc` contains symmetric int8 matrices and float32 biases. Activations and accumulation use float32. This avoids storing float32 matrices on the board; it is not a fully integer neural runtime. `src/morse_nn.c` implements the exported graph using caller-thread stack storage and no heap. Pooling is accumulated during recurrence, without retaining a time-history buffer. `model.json` records the source model SHA-256 and deployment shape.

## Reproduce the export

Install the offline dependencies with `python -m pip install -r model/requirements.txt`. With TensorFlow and NumPy installed, run `python model/export_model.py model/selected.keras model`. No archived experimental module is needed. Commit regenerated weights and provenance together when changing the model, and increment its protocol ID if its input/output contract changes.

On Linux or WSL with GCC, TensorFlow and NumPy, run:

```
python model/verify_runtime.py
```

The default fixture lives in this repository under `tests/fixtures/`. The script compiles the C runtime into a temporary shared library, compares against Keras, checks saved expected predictions, and writes `runtime_verification.json`. It checks numerical portability; these synthetic fixtures do not measure real microphone performance. Current agreement is 99.44%; C and Keras both classify 87.22% correctly on the 360-example fixture. The original benchmark score was about 54.47%; the separate timing/noise benchmark score was 86.82%.

## Build

Use the existing signed release builder from the firmware repository:

```
python tools/build_release.py --sdk C:/ncs/v3.4.3 --toolchain C:/ncs/toolchains/5f5ef0cea0 --build-dir build-morse-receive --version 1.0.5+0
```

The local package is `releases/lumaseq-1.0.5+0.nlfw`; it is not published automatically. Existing signing keys stay outside Git. Development board target: `nrf54lm20dk/nrf54lm20b/cpuapp`. See the NodeLink Morse receive documentation for microphone use and the BLE protocol. Dataset attribution is preserved in `DATASET_LICENSE.txt`.

The 1.0.4 hardware baseline measured about 1.27 seconds per character with the neural source compiled at `-O3`. The 1.0.4 baseline used 424,632 bytes of application flash and 101,244 bytes of RAM. The current runtime removes the 30,720-byte recurrent history allocation; current build measurements are listed below. Allow BLE overhead and pauses during initial live tests. These are prototype throughput limits, separate from model accuracy.


## Validated firmware footprint

nRF Connect SDK 3.4.3, nRF54LM20B, signed sysbuild application:

| Configuration | Application flash | Reserved RAM |
| --- | ---: | ---: |
| Previous full 1.0.4 | 424,632 B | 101,244 B |
| Full 1.0.5 | 424,704 B | 70,556 B |
| Lean 1.0.5, decoder disabled | 189,792 B | 56,924 B |

The full build reduces reserved RAM by 30,688 bytes (about 30%) without changing
any of the 360 saved classifier predictions. Flash changes by only 72 bytes.
The lean ELF contains no classifier, receiver service, weights, or inference
thread symbols. The application's flash slot is 974,698 bytes; MCUboot is a
separate image and is not included in these application figures.

These are linker allocation figures, including reserved thread stacks, not
runtime stack/heap high-water measurements. Both variants were cross-compiled;
the review did not reflash the user's connected board. The earlier hardware
baseline remains in `board_verification.json`; current build checks are recorded
in `build_verification.json`. New on-board latency is not inferred from host timing.
