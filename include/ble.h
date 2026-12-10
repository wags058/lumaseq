#ifndef LUMASEQ_BLE_H
#define LUMASEQ_BLE_H

/**
 * @brief Initialize Bluetooth and start connectable advertising.
 *
 * Call once from the main application thread.
 *
 * @return 0 on success, or a negative error code.
 */
int ble_init(void);

#endif
