#include "board_telemetry.h"
#include <errno.h>

static void put_le(uint64_t value, uint8_t *output, size_t length)
{
    for (size_t i = 0; i < length; i++) {
        output[i] = (uint8_t)(value >> (i * 8U));
    }
}

int board_telemetry_encode(const struct board_telemetry *sample,
                           uint8_t *output, size_t length)
{
    if (sample == NULL || output == NULL || (sample->valid & ~7U) != 0U) {
        return -EINVAL;
    }
    if (length != BOARD_TELEMETRY_SIZE) {
        return -EMSGSIZE;
    }
    if (((sample->valid & BOARD_TEMP_VALID) &&
         (sample->temperature_centi_c < -5000 || sample->temperature_centi_c > 15000)) ||
        ((sample->valid & BOARD_VDD_VALID) &&
         (sample->supply_mv == 0U || sample->supply_mv > 6000U)) ||
        ((sample->valid & BOARD_RSSI_VALID) &&
         (sample->rssi_dbm < -127 || sample->rssi_dbm > 20))) {
        return -ERANGE;
    }
    output[0] = BOARD_TELEMETRY_VERSION;
    output[1] = sample->valid;
    put_le((sample->valid & BOARD_TEMP_VALID) ?
           (uint16_t)sample->temperature_centi_c : 0U, output + 2, 2);
    put_le((sample->valid & BOARD_VDD_VALID) ? sample->supply_mv : 0U, output + 4, 2);
    output[6] = (sample->valid & BOARD_RSSI_VALID) ? (uint8_t)sample->rssi_dbm : 0U;
    output[7] = 0U;
    put_le(sample->sequence, output + 8, 4);
    put_le(sample->uptime_ms, output + 12, 8);
    return 0;
}
