import asyncio
import struct

from bleak import BleakClient, BleakScanner
from bleak.exc import BleakError

COMMAND_UUID = "8e7b0002-6c3a-4d2f-9b51-2e8f0a6c4d90"

SET_MODE = 1
SET_RUNNING = 2
SET_INTERVAL = 3


async def main():
    print("Scanning for LumaSeq...")

    device = await BleakScanner.find_device_by_name(
        "LumaSeq", timeout=15.0
    )

    if device is None:
        raise RuntimeError("LumaSeq was not found.")

    async with BleakClient(
        device,
        winrt={"use_cached_services": False},
    ) as client:
        print("Connected.")

        steps = [
            (SET_RUNNING, 0, "Stop"),
            (SET_MODE, 0, "Select chase while stopped"),
            (SET_INTERVAL, 500, "Set 500 ms interval"),
            (SET_RUNNING, 1, "Start chase"),
            (SET_RUNNING, 1, "Start again; keep running"),
            (SET_MODE, 1, "Switch to alternating pairs"),
            (SET_INTERVAL, 200, "Set 200 ms interval"),
            (SET_RUNNING, 0, "Stop"),
            (SET_MODE, 0, "Select chase; LEDs stay off"),
            (SET_RUNNING, 1, "Start chase"),
        ]

        for operation, value, description in steps:
            payload = struct.pack("<BH", operation, value)

            await client.write_gatt_char(
                COMMAND_UUID, payload, response=True
            )

            print(f"Queued: {description}")
            await asyncio.sleep(2)

        invalid_packets = [
            b"\xff\x00\x00",  # Unknown operation
            b"\x01\x02\x00",  # Invalid mode
            b"\x03\x96\x00",  # Unsupported 150 ms interval
            b"\x02\x01",      # Incorrect packet length
        ]

        for payload in invalid_packets:
            try:
                await client.write_gatt_char(
                    COMMAND_UUID, payload, response=True
                )
            except BleakError as error:
                if not client.is_connected:
                    raise RuntimeError(
                        "Connection lost during rejection check."
                    ) from error

                print(f"Rejected as expected: {payload.hex(' ')}")
            else:
                raise RuntimeError(
                    f"Invalid command accepted: {payload.hex(' ')}"
                )

        print("Commands finished; chase should still be running.")
        await asyncio.sleep(2)

    print("Disconnected; chase should continue running.")


if __name__ == "__main__":
    asyncio.run(main())
