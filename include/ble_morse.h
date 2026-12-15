#ifndef LUMASEQ_BLE_MORSE_H
#define LUMASEQ_BLE_MORSE_H

#include "morse.h"
#include <zephyr/kernel.h>

enum morse_operation {
    MORSE_START = 1, MORSE_DATA = 2, MORSE_STOP = 3, MORSE_FINISH = 4
};
struct morse_command {
    uint32_t run_id;
    uint16_t unit_ms;
    uint8_t operation;
    uint8_t length;
    uint8_t data[MORSE_CHUNK_SIZE];
};
extern struct k_msgq morse_command_queue;
void ble_morse_publish(const struct morse_player *player);
void ble_morse_disconnected(void);

#endif
