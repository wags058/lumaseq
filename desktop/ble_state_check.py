"""Check state feedback, or watch physical-button changes with --watch."""

import argparse
import asyncio
from dataclasses import replace
import struct

from bleak import BleakClient, BleakScanner

from desktop.protocol import (
    COMMAND_UUID,
    STATE_UUID,
    SequencerMode,
    SequencerState,
    is_newer_revision,
)


class StateObserver:
    def __init__(self):
        self.latest: SequencerState | None = None
        self.notifications: asyncio.Queue[SequencerState] = asyncio.Queue()

    def observe(self, state: SequencerState, source: str) -> bool:
        if self.latest is not None:
            if not is_newer_revision(state.revision, self.latest.revision):
                return False

        self.latest = state
        print(f"{source}: {state}", flush=True)
        return True

    def on_notification(self, characteristic, data: bytearray):
        state = SequencerState.from_bytes(data)
        if self.observe(state, "Notification"):
            self.notifications.put_nowait(state)


async def find_board():
    print("Scanning for LumaSeq...", flush=True)
    device = await BleakScanner.find_device_by_name("LumaSeq", timeout=15.0)
    if device is None:
        raise RuntimeError("LumaSeq was not found.")
    return device


async def read_state(client: BleakClient, observer: StateObserver):
    data = await client.read_gatt_char(STATE_UUID, use_cached=False)
    state = SequencerState.from_bytes(data)
    observer.observe(state, "Read")
    return state


async def subscribe(client: BleakClient):
    observer = StateObserver()
    await client.start_notify(STATE_UUID, observer.on_notification)
    state = await read_state(client, observer)
    return observer, state


async def send_and_verify(client, observer, operation, value, expected):
    before = observer.latest
    if before is None:
        raise RuntimeError("Read the initial state before sending commands.")

    await client.write_gatt_char(
        COMMAND_UUID, struct.pack("<BH", operation, value), response=True
    )

    if expected.fields != before.fields:
        async with asyncio.timeout(5):
            while True:
                received = await observer.notifications.get()
                if (
                    is_newer_revision(received.revision, before.revision)
                    and received.fields == expected.fields
                ):
                    break
    else:
        # Allow the queued no-op command to be processed before the read.
        await asyncio.sleep(0.1)

    actual = await read_state(client, observer)
    if actual.fields != expected.fields:
        raise AssertionError(f"State mismatch: expected {expected}; got {actual}")
    if expected.fields == before.fields and actual.revision != before.revision:
        raise AssertionError("An unchanged setting unexpectedly changed revision.")

    print(f"Verified command {operation}, value {value}", flush=True)
    return actual


async def automatic_check():
    device = await find_board()
    async with BleakClient(
        device, winrt={"use_cached_services": False}
    ) as client:
        observer, state = await subscribe(client)
        print("Running automatic checks; leave the buttons alone for this part.")

        steps = [
            (2, 0, {"running": False}),
            (1, 0, {"mode": SequencerMode.CHASE}),
            (3, 500, {"interval_ms": 500}),
            (2, 1, {"running": True}),
            (2, 1, {"running": True}),
            (1, 1, {"mode": SequencerMode.PAIRS}),
            (3, 200, {"interval_ms": 200}),
            (2, 0, {"running": False}),
            (1, 0, {"mode": SequencerMode.CHASE}),
            (2, 1, {"running": True}),
        ]

        for operation, value, changes in steps:
            expected = replace(state, **changes)
            state = await send_and_verify(
                client, observer, operation, value, expected
            )
            await asyncio.sleep(0.25)

        final_state = state

    print("Disconnected. Reconnecting to read the running board...", flush=True)
    await asyncio.sleep(1)
    device = await find_board()

    async with BleakClient(
        device, winrt={"use_cached_services": False}
    ) as client:
        observer, state = await subscribe(client)
        if state != final_state:
            raise AssertionError(
                f"State changed across reconnect: {final_state} -> {state}"
            )

        print("Reconnect state matches, including its revision.", flush=True)

        # Confirm notifications work after a fresh subscription, too.
        for interval in (500, 200):
            state = await send_and_verify(
                client,
                observer,
                3,
                interval,
                replace(state, interval_ms=interval),
            )

    print("PASS: reads, notifications, no-op commands, and reconnect state.")
    print("Chase remains running at 200 ms per step.")


async def watch_buttons(seconds: float):
    device = await find_board()
    async with BleakClient(
        device, winrt={"use_cached_services": False}
    ) as client:
        observer, state = await subscribe(client)
        print(f"Current state: {state}")
        print(f"Press board buttons now; watching for {seconds:g} seconds.")
        await asyncio.sleep(seconds)
        if not client.is_connected:
            raise RuntimeError("Disconnected during button monitoring.")

    print("Watch finished; the board keeps its current settings.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--watch", action="store_true")
    parser.add_argument("--seconds", type=float, default=30)
    args = parser.parse_args()
    if args.seconds <= 0:
        parser.error("--seconds must be greater than zero")

    try:
        if args.watch:
            asyncio.run(watch_buttons(args.seconds))
        else:
            asyncio.run(automatic_check())
    except KeyboardInterrupt:
        print("Stopped.")
