/* Host-side wire-contract test: no board, Zephyr, or flashing required. */
#include "board_telemetry.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    struct board_telemetry sample = {
        .valid = 7, .temperature_centi_c = -125, .supply_mv = 1800,
        .rssi_dbm = -67, .sequence = 0x01020304,
        .uptime_ms = UINT64_C(0x0102030405060708),
    };
    const uint8_t expected[20] = {
        1,7,0x83,0xff,8,7,0xbd,0,4,3,2,1,8,7,6,5,4,3,2,1
    };
    uint8_t packet[20];
    assert(board_telemetry_encode(&sample, packet, sizeof(packet)) == 0);
    assert(memcmp(packet, expected, sizeof(packet)) == 0);
    assert(board_telemetry_encode(&sample, packet, 19) == -EMSGSIZE);
    assert(board_telemetry_encode(NULL, packet, 20) == -EINVAL);
    sample.valid = 8;
    assert(board_telemetry_encode(&sample, packet, 20) == -EINVAL);
    sample.valid = 1;
    sample.temperature_centi_c = -5001;
    assert(board_telemetry_encode(&sample, packet, 20) == -ERANGE);
    sample.valid = 2;
    sample.supply_mv = 0;
    assert(board_telemetry_encode(&sample, packet, 20) == -ERANGE);
    sample.valid = 4;
    sample.rssi_dbm = 127;
    assert(board_telemetry_encode(&sample, packet, 20) == -ERANGE);
    sample.valid = 0;
    assert(board_telemetry_encode(&sample, packet, 20) == 0);
    for (size_t i=1; i<8; i++) {
        assert(packet[i] == 0);
    }
    puts("Board telemetry encoding: golden packet, validity, range, and length checks passed.");
    return 0;
}
