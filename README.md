# LumaSeq

[![Portable firmware checks](https://github.com/wags058/lumaseq/actions/workflows/ci.yml/badge.svg)](https://github.com/wags058/lumaseq/actions/workflows/ci.yml)

Zephyr firmware for a Nordic nRF54LM20B development kit, controlled by physical
buttons or the [NodeLink desktop workbench](https://github.com/wags058/nodelink)
over Bluetooth Low Energy.

The application demonstrates event-driven firmware, bounded message queues,
versioned GATT services, telemetry, signed updates, streamed Morse playback, and
an optional on-device neural Morse decoder.

## Hardware and tools

| Item | Validated configuration |
| --- | --- |
| Board | nRF54LM20 DK with nRF54LM20B |
| Zephyr board target | `nrf54lm20dk/nrf54lm20b/cpuapp` |
| SDK | nRF Connect SDK 3.4.3 |
| Desktop companion | Python/PySide6 NodeLink |
| Initial programming | DK's J-Link debug probe |
| Application updates | Signed MCUboot images, transferred over encrypted BLE |

The four on-board LEDs and buttons are sufficient for sequencing and telemetry.
Neural reception uses the computer's microphone; no microphone is attached to
the development kit.

## Behavior

- Startup is stopped, with all LEDs off and a 400 ms sequence interval.
- Chase runs LED0 through LED3; Alternating pairs switches LED0/LED2 and LED1/LED3.
- Pattern buttons select/toggle playback; speed buttons adjust bounded intervals.
- BLE commands are validated and queued before the application applies them.
- Board monitor reports die temperature, MCU VDD, and board-received BLE RSSI.
- Morse playback streams through a small buffer, reports progress, and cancels on
  disconnect or manual sequencing controls.
- Optional neural reception classifies 64-sample amplitude envelopes supplied by
  NodeLink. Computation runs on a separate low-priority worker.

## Firmware size and ownership

Application code uses fixed queues, buffers, and thread stacks; it does not
allocate a model interpreter or training framework. Model matrices stay as
int8 data in flash, with float32 accumulation and activations.

The classifier pools recurrent outputs as they are produced, avoiding a
30,720-byte history buffer. Neural reception can be omitted entirely with
`CONFIG_LUMASEQ_MORSE_RECEIVE=n`; the weights, inference worker, buffers, and
GATT service are then excluded from the image. Sequencing, telemetry, firmware
updates, and Morse transmission remain available.

Build measurements and the decoder's numerical checks are documented in
[the selected model notes](model/README.md). SDK/Bluetooth memory is separate
from the application modules' fixed storage.

## Build a signed package

Clone this repository, install the SDK and its matching toolchain, then run
the Windows release helper with your installation paths:

```powershell
python tools/build_release.py --sdk C:/ncs/v3.4.3 --toolchain C:/ncs/toolchains/YOUR_TOOLCHAIN --build-dir build-ota
```

The helper writes `releases/lumaseq-VERSION.nlfw`. It creates a development
ECDSA signing key outside Git under
`%LOCALAPPDATA%/NodeLink/firmware-keys/`. Retain that key: later OTA images must
match the key installed in the board's bootloader. Build output and private
keys are not source files and are excluded from the repository.

For a smaller build without neural reception:

```powershell
python tools/build_release.py --sdk C:/ncs/v3.4.3 --toolchain C:/ncs/toolchains/YOUR_TOOLCHAIN --build-dir build-lean --no-morse-receive
```

Lean packages are written under `releases/lean/` so they do not overwrite the
full package. Set a newer `--version MAJOR.MINOR.PATCH+BUILD` before preparing an
update. Switching build variants does not bypass firmware version checks.

Building does not flash a board or publish a release. Initial installation uses
NodeLink's **J-Link Firmware** tool; subsequent signed updates use its per-board
**Firmware** tab. Publishing through `tools/publish_release.py` is an explicit
operation requiring a clean, pushed commit and a matching rebuilt package.

## VS Code

Use the Nordic nRF Connect extension and select the **application image**, such
as `build-ota/lumaseq`, rather than its sysbuild wrapper. Kconfig and C/C++
diagnostics need the application's generated configuration. Perform a pristine
build when switching SDKs. Generic Microsoft CMake Tools should be disabled for
this workspace; Nordic manages Zephyr builds.

## Source layout

| Directory | Responsibility |
| --- | --- |
| `src/`, `include/` | Application, GPIO/timing, protocols, telemetry, and BLE adapters |
| `model/` | One selected neural model, quantized weights, export and verification tools |
| `tests/host/` | Portable C and classifier checks without a board |
| `tests/sequencer/` | Zephyr ztest suite for control and sequencing |
| `tests/fixtures/` | Saved numerical regression inputs |
| `tools/` | Signed-package build and explicit release publishing |

Desktop application code lives in NodeLink. The earlier prototype desktop client
has been removed; it remains available in Git history.

## Tests

With CMake, Python 3, and a host C compiler installed:

```sh
cmake -S tests/host -B build-host -DCMAKE_BUILD_TYPE=Release
cmake --build build-host
ctest --test-dir build-host --output-on-failure
python -m unittest discover -s tests -p test_release_publisher.py
```

These checks exercise LED timing, telemetry encoding, Morse playback, classifier
predictions, and recurrent-state reset. They do not emulate Bluetooth or GPIO.
GitHub Actions runs these portable checks and Python source checks.

The Zephyr suite is under `tests/sequencer/`. Run it on an explicitly selected
test board and restore the application afterward. NodeLink also provides opt-in
BLE and GUI hardware tests.

## Protocols and limitations

[NodeLink's LumaSeq protocol](https://github.com/wags058/nodelink/blob/main/docs/lumaseq-protocol.md)
describes commands, state, and LED timing. Local documents cover
[board monitoring](docs/board-monitor-protocol.md),
[Morse transmission](docs/morse-protocol.md), and [neural reception](model/README.md).

Reported LED timing is software timing, not an oscilloscope measurement.
MCU supply voltage is not USB input voltage or received charging power.
The neural receiver is a prototype with limited throughput and unmeasured
real microphone accuracy; synthetic benchmarks are documented separately.

## Licensing

No project-wide open-source license is currently granted.
[Dataset attribution](model/DATASET_LICENSE.txt) is retained.
