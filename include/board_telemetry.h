#ifndef LUMASEQ_BOARD_TELEMETRY_H
#define LUMASEQ_BOARD_TELEMETRY_H

#include <stddef.h>
#include <stdint.h>

#define BOARD_TELEMETRY_VERSION 1U
#define BOARD_TELEMETRY_SIZE 20U
#define BOARD_TEMP_VALID 1U
#define BOARD_VDD_VALID 2U
#define BOARD_RSSI_VALID 4U

struct board_telemetry {
    uint8_t valid;
    int16_t temperature_centi_c;
    uint16_t supply_mv;
    int8_t rssi_dbm;
    uint32_t sequence;
    uint64_t uptime_ms;
};

/* V1: version, validity, LE16 centi-C, LE16 mV, int8 dBm, reserved,
 * LE32 sequence, LE64 uptime. Invalid fields are always encoded as zero. */
int board_telemetry_encode(const struct board_telemetry *sample,
                           uint8_t *output, size_t length);
#endif
