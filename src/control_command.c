#include "control_command.h"
#include "pattern_speed.h"
#include "sequencer.h"

#include <errno.h>

int control_command_decode(const uint8_t *data, size_t length, struct control_command *output)
{
    if (data == NULL || output == NULL) {
        return -EINVAL;
    }

    if (length != CONTROL_COMMAND_SIZE) {
        return -EMSGSIZE;
    }

    struct control_command decoded = {.type = (enum control_command_type)data[0],
                                      .value =
                                          (uint16_t)((uint16_t)data[1] | ((uint16_t)data[2] << 8))};

    switch (decoded.type) {
    case CONTROL_SET_MODE:
        if (decoded.value != SEQUENCER_MODE_CHASE && decoded.value != SEQUENCER_MODE_PAIRS) {
            return -EINVAL;
        }
        break;

    case CONTROL_SET_RUNNING:
        if (decoded.value > 1U) {
            return -EINVAL;
        }
        break;

    case CONTROL_SET_INTERVAL:
        if (!pattern_speed_is_valid(decoded.value)) {
            return -EINVAL;
        }
        break;

    default:
        return -EINVAL;
    }

    *output = decoded;

    return 0;
}
