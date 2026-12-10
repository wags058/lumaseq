#ifndef LUMASEQ_BLE_CONTROL_H
#define LUMASEQ_BLE_CONTROL_H

#include "control_command.h"
#include "sequencer_state.h"

#include <zephyr/kernel.h>

/* BLE produces commands; the main application thread consumes them. */
extern struct k_msgq ble_command_queue;

/* Called by the application thread; cache state and schedule a notification. */
int ble_control_publish_state(const struct sequencer_state *state);

#endif
