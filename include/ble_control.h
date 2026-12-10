#ifndef LUMASEQ_BLE_CONTROL_H
#define LUMASEQ_BLE_CONTROL_H

#include "control_command.h"

#include <zephyr/kernel.h>

/* BLE produces commands; the main application thread consumes them. */
extern struct k_msgq ble_command_queue;

#endif
