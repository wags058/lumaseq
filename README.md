# LumaSeq

[![Portable firmware checks](https://github.com/wags058/lumaseq/actions/workflows/ci.yml/badge.svg)](https://github.com/wags058/lumaseq/actions/workflows/ci.yml)

Zephyr firmware for a Nordic nRF54LM20B development kit, controlled by physical
buttons or the [NodeLink desktop workbench](https://github.com/wags058/nodelink)
over Bluetooth Low Energy.

The application demonstrates event-driven firmware, bounded message queues,
versioned GATT services, telemetry, signed updates, streamed Morse playback, and
an optional on-device neural Morse decoder.

I built LumaSeq alongside NodeLink to work on firmware and desktop integration
together: a command crosses BLE, the board applies it, and the desktop shows what
the board reports back.

## Project status

LumaSeq is a working portfolio prototype that remains under development.
LED sequencing, physical controls, board telemetry, signed firmware tools, and
Morse transmission are implemented and covered by software tests and selected
hardware checks.

**The neural Morse decoder is unfinished.** The exported model runs on the board
and returns results to NodeLink, but reliable microphone decoding has not been
established. Recognition accuracy, character framing, and sustained throughput
still need work. The receiver is an experimental part of this project.

| Area | Current status |
| --- | --- |
| LED sequencing and controls | Implemented; usable from physical buttons or NodeLink |
| BLE state and telemetry | Implemented, with versioned packets and bounded reporting |
| Morse transmission | Implemented, with timing owned by the firmware |
| Neural Morse reception | Experimental and unfinished |
| Full and lean firmware variants | Cross-compiled; lean excludes the receiver and its model |

The build and test notes below distinguish checks on the current source from
earlier measurements taken on the physical board.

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

## Design

| Part | Responsibility |
| --- | --- |
| Main application | Apply queued controls and coordinate sequencing and Morse playback |
| GPIO and timing modules | Update LEDs, capture button events, and schedule pattern changes |
| BLE adapters | Validate incoming commands and publish state, timing, and telemetry |
| Board monitor | Collect the measurements exposed to NodeLink |
| Optional inference worker | Classify uploaded envelopes outside the BLE callback path |
| Host tools | Build signed packages, verify the model export, and publish explicitly selected releases |

Button and timer callbacks signal work for the application to handle. BLE writes
are validated before being queued. Keeping those paths short avoids running
sequence control or neural inference directly inside a Bluetooth callback.

The desktop and firmware share packet formats, but neither assumes that a
successful write means the requested state has already been applied. State
notifications provide that feedback.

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

## Try it with NodeLink

1. Build a signed package using the instructions below.
2. Use NodeLink's **J-Link Firmware** tool for initial programming through the
   development kit's debug USB connection.
3. Connect to the board over BLE in NodeLink. Start a chase or alternating-pairs
   pattern and change the interval.
4. Compare physical LEDs with the reported state and timing display. Try the
   on-board controls as well.
5. Open Board Monitor, then transmit a short message with Morse playback.

The board starts stopped with its LEDs off. Ordinary sequencing continues after
the desktop disconnects; streamed Morse playback is cancelled on disconnect.
The full build exposes the experimental Morse receive service. A lean build
omits that service, so NodeLink does not offer its receive tab.

## Firmware size and ownership

Application code uses fixed queues, buffers, and thread stacks; it does not
allocate a model interpreter or training framework. Model matrices stay as
int8 data in flash, with float32 accumulation and activations.

The classifier pools recurrent outputs as they are produced, avoiding a
30,720-byte history buffer. Neural reception can be omitted entirely with
`CONFIG_LUMASEQ_MORSE_RECEIVE=n`; the weights, inference worker, buffers, and
GATT service are then excluded from the image. Sequencing, telemetry, firmware
updates, and Morse transmission remain available.

Current application linker measurements, using nRF Connect SDK 3.4.3:

| Configuration | Flash | Reserved RAM |
| --- | ---: | ---: |
| Previous full build, 1.0.4 | 424,632 B | 101,244 B |
| Full build, 1.0.5 | 424,704 B | 70,556 B |
| Lean build, 1.0.5 | 189,792 B | 56,924 B |

Removing the recurrent history allocation saved 30,688 bytes of reserved RAM
in the full build, about 30%, with all 360 saved classifier predictions unchanged.
The lean ELF was also checked to confirm that receiver, classifier, weights, and
inference-thread symbols were absent.

These figures cover the application image, including its reserved thread stacks.
They exclude the separate MCUboot image and are not runtime high-water
measurements. Both current variants were cross-compiled; that review did not
reflash the connected board or measure new on-board latency.

Build records and numerical checks are in [the selected model notes](model/README.md)
and [build verification](model/build_verification.json). SDK/Bluetooth allocations
are separate from the application modules' fixed storage.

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
| `src/` | Application sources and headers: GPIO/timing, protocols, telemetry, and BLE adapters |
| `model/` | One selected neural model, quantized weights, export and verification tools |
| `tests/host/` | Portable C and classifier checks without a board |
| `tests/sequencer/` | Zephyr ztest suite for control and sequencing |
| `tests/fixtures/` | Saved numerical regression inputs |
| `tools/` | Signed-package build and explicit release publishing |

C source files and their headers live together in `src/`. C formatting follows
`.clang-format` and is checked with clang-format 23.1.8 in CI. Python tools use Ruff.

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

## Unfinished Morse receiver

The microphone is on the computer. NodeLink extracts the selected tone, frames
individual characters, and sends a 64-sample envelope to the development board.
The board runs one exported neural classifier in C and returns a character,
sequence number, input checksum, and inference duration.

The selected graph uses a causal Conv1D stem, two forward LSTM layers with 120
units each, and pooled character features. Weight matrices are stored as int8
values in flash; accumulation and activations use float32. No TensorFlow runtime
or training code is included in the firmware.

The implemented interface supports A-Z and 0-9. Tone selection, sending-speed
configuration, and word spacing belong to the desktop front end. The 1.0.4 board
baseline measured about 1.27 seconds per character, plus BLE transfer time.
Long or fast streams can fill the bounded queue and stop capture.

The saved synthetic regression fixture checks C/Keras agreement and guards
against implementation changes. It is not a real-audio accuracy test. Reliable
microphone recognition, more robust framing, and improved throughput remain
unfinished work. Future model changes can keep the same interface if their
input/output contract stays compatible.

For microphone setup and the complete data path, see
[NodeLink's receiver notes](https://github.com/wags058/nodelink/blob/main/docs/morse-receive.md).
Model provenance, benchmark conditions, and export instructions are in
[model/README.md](model/README.md).

## Protocols and limitations

[NodeLink's LumaSeq protocol](https://github.com/wags058/nodelink/blob/main/docs/lumaseq-protocol.md)
describes commands, state, and LED timing. Local documents cover
[board monitoring](docs/board-monitor-protocol.md),
[Morse transmission](docs/morse-protocol.md), and [neural reception](model/README.md).

Reported LED timing is software timing, not an oscilloscope measurement.
MCU supply voltage is not USB input voltage or received charging power.
Software checks do not emulate the radio, GPIO hardware, or actual room audio.
Synthetic model results, host tests, firmware builds, and hardware measurements
are separate forms of validation.

## Licensing

No project-wide open-source license is currently granted.
[Dataset attribution](model/DATASET_LICENSE.txt) is retained.
