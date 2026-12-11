# LumaSeq

A Zephyr BLE LED sequencer for the nRF54LM20 DK. Four board LEDs support Chase
and Alternating pairs, Start/Stop, and step intervals from 100 to 1000 ms.
Physical buttons and the NodeLink desktop workbench share the same controls.

## BLE interface

Service UUID: 8e7b0001-6c3a-4d2f-9b51-2e8f0a6c4d90.

| Characteristic | UUID prefix | Access |
| --- | --- | --- |
| Commands | 8e7b0002 | Write with response |
| Settings | 8e7b0003 | Read / notify, 8 bytes |
| LED timing v1 | 8e7b0004 | Read / notify, 16 bytes |

All characteristic UUIDs use the service UUID's remaining suffix.
The existing command/settings packet formats remain unchanged.

LED timing captures each successful output mask update immediately after all
GPIO writes complete. A v1 packet contains version (byte 0), running flag
(byte 1), LED0-LED3 mask (byte 2), reserved zero (byte 3), little-endian uint32
sequence (bytes 4-7), and little-endian uint64 uptime in ms (bytes 8-15).
For current patterns, running is true exactly when the mask is nonzero.
Sequence wraps modulo 2^32. Reconnect starts fresh ordering in NodeLink.

Timing reads return the latest capture. Notifications are sent only to subscribers.
A spinlock-protected 32-packet ring buffers captures; overflow evicts the oldest
unsent packet. Notification work handles a bounded batch and retries transient
BLE resource errors. GPIO writes do not wait for BLE. Disconnects clear the queue.
Unchanged settings and speed-only updates do not fabricate output transitions.

Timestamps describe software completion of the four GPIO writes, which are not
simultaneous electrical measurements. Host receipt time and board uptime use
different clocks. A sequence gap indicates missing accepted reports, not measured
radio packet loss. There is no heartbeat when stopped.

See NodeLink's docs/lumaseq-protocol.md for the complete packet contract and
desktop behavior, including legacy preview fallback.

## Build

Use the configured nRF Connect SDK environment:

    cd C:\git_projects\lumaseq
    west build -d build

The existing build targets nrf54lm20dk/nrf54lm20b/cpuapp. To build from scratch:

    west build -b nrf54lm20dk/nrf54lm20b/cpuapp -d build .

Flashing is a separate step. Select the intended probe explicitly:

    west flash -d build --dev-id YOUR_PROBE_ID

## Tests

The Zephyr suite covers sequencing, speed, commands, settings encoding, and LED
timing encoding/queue behavior:

    west build -d tests/sequencer/build

Running that image requires explicitly flashing a test board and reading its
serial output. Restore the application afterward.

The same three portable LED timing tests also run on a desktop without hardware.
Use a normal terminal with a host C compiler and CMake/Ninja:

    cmake -S tests/host -B build/host-timing -G Ninja -DCMAKE_BUILD_TYPE=Debug
    cmake --build build/host-timing
    ctest --test-dir build/host-timing --output-on-failure

The small host adapter reuses the timing assertions; it does not emulate Zephyr,
the Bluetooth stack, or physical GPIO.

## Desktop workbench

NodeLink lives separately at C:\git_projects\nodelink. It detects the optional
timing characteristic and displays reported LED transitions with board-relative
spacing, gaps for missing reports, and per-device diagnostics. Older firmware
continues to use its clearly labeled estimated preview.

## Board Monitor telemetry

The firmware now reports die temperature, internal MCU supply voltage, and
board-received Bluetooth RSSI through a separate read/notify service at about 1 Hz.
NodeLink displays these in its Board Monitor feature tab. Reading and subscribing
does not change LED playback. The new app.overlay configures the internal VDD ADC
channel; a pristine build picks it up automatically.

The implementation is in src/board_monitor.c and the portable encoder in
src/board_telemetry.c. See [the wire contract](docs/board-monitor-protocol.md) and
[the host encoder test](tests/board_monitor/README.md). Build for
nrf54lm20dk/nrf54lm20b/cpuapp using the Nordic SDK environment. Flashing the updated
firmware is necessary before NodeLink can discover this optional feature.
