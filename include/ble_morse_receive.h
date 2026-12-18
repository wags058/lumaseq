#ifndef LUMASEQ_BLE_MORSE_RECEIVE_H
#define LUMASEQ_BLE_MORSE_RECEIVE_H

#if defined(CONFIG_LUMASEQ_MORSE_RECEIVE)
void ble_morse_receive_disconnected(void);
#else
static inline void ble_morse_receive_disconnected(void) {}
#endif

#endif
