#ifndef LUMASEQ_CONTROL_COMMAND_H
#define LUMASEQ_CONTROL_COMMAND_H

#include <stddef.h>
#include <stdint.h>

#define CONTROL_COMMAND_SIZE 3U

enum control_command_type {
    CONTROL_SET_MODE = 1,
    CONTROL_SET_RUNNING = 2,
    CONTROL_SET_INTERVAL = 3
};

struct control_command {
    enum control_command_type type;
    uint16_t value;
};

/*
 * Decode and validate a three-byte command.
 * Leave output unchanged if decoding fails.
 */
int control_command_decode(
    const uint8_t *data,
    size_t length,
    struct control_command *output);

#endif
