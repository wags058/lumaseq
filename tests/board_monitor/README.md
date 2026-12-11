# Board telemetry encoder test

A native C test verifies the exact 20-byte wire format, signed values, 64-bit
uptime, missing-value encoding, invalid lengths, and input ranges. It needs no
physical device, Zephyr runtime, or firmware flash.

From the firmware repository, with a host C compiler:

    gcc -std=c11 -Wall -Wextra -Werror -I include src/board_telemetry.c tests/board_monitor/test_encoding.c -o build/telemetry_host_test.exe
    .\build\telemetry_host_test.exe

The shared golden packet is also checked by NodeLink's
tests/unit/test_board_monitor_protocol.py.
