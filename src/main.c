#include "leds.h"
#include "sequencer.h"
#include "pattern_timer.h"
#include "buttons.h"
#include "pattern_speed.h"
#include "ble.h"
#include "board_monitor.h"
#include "ble_control.h"
#include "ble_morse.h"
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <stdbool.h>
#include <zephyr/sys/util.h>

static struct morse_player morse;

K_SEM_DEFINE(pattern_tick, 0, 1);
K_SEM_DEFINE(chase_press, 0, K_SEM_MAX_LIMIT);
K_SEM_DEFINE(pairs_press, 0, K_SEM_MAX_LIMIT);
K_SEM_DEFINE(faster_press, 0, K_SEM_MAX_LIMIT);
K_SEM_DEFINE(slower_press, 0, K_SEM_MAX_LIMIT);

static void on_pattern_tick(void) {
    k_sem_give(&pattern_tick);
}

static void on_button_press(enum button_id button)
{
    if (button == BUTTON_CHASE) {
        k_sem_give(&chase_press);
    } else if (button == BUTTON_PAIRS) {
        k_sem_give(&pairs_press);
    } else if (button == BUTTON_FASTER) {
        k_sem_give(&faster_press);
    } else if (button == BUTTON_SLOWER) {
        k_sem_give(&slower_press);
    }
}

/* Timestamp immediately after all four GPIO writes have succeeded. */
static int set_output_mask(uint8_t mask)
{
    int ret = leds_set_mask(mask);
    if (ret == 0) {
        ble_control_publish_timing(mask, (uint64_t)k_uptime_get());
    }
    return ret;
}

static int set_sequence_running(bool run) {
    pattern_timer_stop();

    /* discard ticks belonging to the previous run. */
    k_sem_reset(&pattern_tick);

    if (!run) {
        return set_output_mask(0x00);
    }

    sequencer_reset();

    int ret = set_output_mask(sequencer_get_mask());

    if (ret < 0) {
        return ret;
    }

    return pattern_timer_start(pattern_speed_get_ms(), on_pattern_tick);
}

static int select_or_toggle_pattern(enum sequencer_mode mode,
                                    bool *running)
{
    bool next_running =
        !*running || sequencer_get_mode() != mode;

    int ret = sequencer_set_mode(mode);

    if (ret < 0) {
        return ret;
    }

    ret = set_sequence_running(next_running);

    if (ret < 0) {
        return ret;
    }

    *running = next_running;

    printk("Pattern: %s; %s\n",
           mode == SEQUENCER_MODE_CHASE
               ? "chase"
               : "alternating pairs",
           *running ? "running" : "stopped");

    return 0;
}

static int adjust_pattern_speed(bool faster, bool running)
{
    bool changed = faster
        ? pattern_speed_faster()
        : pattern_speed_slower();

    if (changed && running) {
        pattern_timer_stop();
        k_sem_reset(&pattern_tick);

        int ret = pattern_timer_start(
            pattern_speed_get_ms(), on_pattern_tick);

        if (ret < 0) {
            return ret;
        }
    }

    printk("Step interval: %u ms%s\n",
           (unsigned int)pattern_speed_get_ms(),
           changed ? "" : " (limit)");

    return 0;
}

static int apply_control_command(
    const struct control_command *command,
    bool *running)
{
    int ret = 0;

    switch (command->type) {
    case CONTROL_SET_MODE:
        if (sequencer_get_mode() ==
            (enum sequencer_mode)command->value) {
            return 0;
        }

        ret = sequencer_set_mode(
            (enum sequencer_mode)command->value);

        if (ret == 0) {
            ret = set_sequence_running(*running);
        }
        break;

    case CONTROL_SET_RUNNING: {
        bool next_running = command->value != 0U;

        if (next_running == *running) {
            return 0;
        }

        ret = set_sequence_running(next_running);

        if (ret == 0) {
            *running = next_running;
        }
        break;
    }

    case CONTROL_SET_INTERVAL: {
        uint32_t previous_interval = pattern_speed_get_ms();

        ret = pattern_speed_set_ms(command->value);

        if (ret < 0) {
            return ret;
        }

        if (*running &&
            previous_interval != pattern_speed_get_ms()) {
            pattern_timer_stop();
            k_sem_reset(&pattern_tick);

            ret = pattern_timer_start(
                pattern_speed_get_ms(),
                on_pattern_tick);
        }
        break;
    }

    default:
        return -EINVAL;
    }

    if (ret == 0) {
        printk("BLE command applied: %u, value %u\n",
               (unsigned int)command->type,
               (unsigned int)command->value);
    }

    return ret;
}

static void publish_state(bool running)
{
    const struct sequencer_state state = {
        .mode = sequencer_get_mode(),
        .running = running,
        .interval_ms = (uint16_t)pattern_speed_get_ms()
    };

    int ret = ble_control_publish_state(&state);

    if (ret < 0) {
        printk("State publication failed: %d\n", ret);
    }
}

static int apply_morse_command(const struct morse_command *command, bool *running)
{
    int ret = 0;
    if (command->operation == MORSE_START) {
        ret = set_sequence_running(false);
        if (ret == 0) {
            *running = false;
            ret = morse_start(&morse, command->run_id, command->unit_ms);
        }
    } else if (command->operation == MORSE_STOP &&
               (command->run_id == 0U || command->run_id == morse.run_id)) {
        if (morse.active) {
            morse_stop(&morse);
            ret = set_output_mask(0U);
        }
    } else if (command->run_id == morse.run_id && morse.active) {
        if (command->operation == MORSE_DATA) {
            ret = morse_enqueue(&morse, command->data, command->length);
            if (ret < 0) {
                morse_stop(&morse);
                morse.status = MORSE_ERROR;
                ret = set_output_mask(0U);
            }
        } else if (command->operation == MORSE_FINISH) {
            morse_finish(&morse);
        }
    }
    return ret;
}

int main(void) {
    bool running = false;

    pattern_speed_reset();

    struct k_poll_event events[] = {
        K_POLL_EVENT_INITIALIZER(
            K_POLL_TYPE_SEM_AVAILABLE,
            K_POLL_MODE_NOTIFY_ONLY,
            &pattern_tick),
        K_POLL_EVENT_INITIALIZER(
            K_POLL_TYPE_SEM_AVAILABLE,
            K_POLL_MODE_NOTIFY_ONLY,
            &chase_press),
        K_POLL_EVENT_INITIALIZER(
            K_POLL_TYPE_SEM_AVAILABLE,
            K_POLL_MODE_NOTIFY_ONLY,
            &pairs_press),
        K_POLL_EVENT_INITIALIZER(
            K_POLL_TYPE_SEM_AVAILABLE,
            K_POLL_MODE_NOTIFY_ONLY,
            &faster_press),
        K_POLL_EVENT_INITIALIZER(
            K_POLL_TYPE_SEM_AVAILABLE,
            K_POLL_MODE_NOTIFY_ONLY,
            &slower_press),
        K_POLL_EVENT_INITIALIZER(
            K_POLL_TYPE_MSGQ_DATA_AVAILABLE,
            K_POLL_MODE_NOTIFY_ONLY,
            &ble_command_queue),
        K_POLL_EVENT_INITIALIZER(
            K_POLL_TYPE_MSGQ_DATA_AVAILABLE,
            K_POLL_MODE_NOTIFY_ONLY,
            &morse_command_queue)
    };

    int ret = leds_init();

    if (ret < 0) {
        printk("LED initialization failed: %d\n", ret);
        return ret;
    }

    ret = buttons_init(on_button_press);
    if (ret < 0) {
        printk("Button initialization failed: %d\n", ret);
        return ret;
    }

    ret = set_sequence_running(running);
    if (ret < 0) {
        printk("Sequence startup failed: %d\n", ret);
        return ret;
    }

    publish_state(running);

    ret = ble_init();

    if (ret < 0) {
        printk("BLE startup failed: %d\n", ret);
        return ret;
    }

    board_monitor_start();

    printk("LumaSeq: ready; press a pattern button to start\n");

    while (1) {
        struct control_command command;
        bool control_event = true;

        for (size_t i = 0; i < ARRAY_SIZE(events); i++) {
            events[i].state = K_POLL_STATE_NOT_READY;
        }

        int64_t delay = morse_delay(&morse, (uint64_t)k_uptime_get());
        ret = k_poll(events, ARRAY_SIZE(events),
                     delay < 0 ? K_FOREVER : K_MSEC(delay));

        if (ret < 0 && ret != -EAGAIN) {
            pattern_timer_stop();
            printk("Event wait failed: %d\n", ret);
            return ret;
        }

        ret = 0;
        struct morse_command morse_command;
        bool manual_event = k_sem_count_get(&chase_press) ||
            k_sem_count_get(&pairs_press) || k_sem_count_get(&faster_press) ||
            k_sem_count_get(&slower_press) ||
            k_msgq_num_used_get(&ble_command_queue);
        if (manual_event && morse.active) {
            morse_stop(&morse);
            ret = set_output_mask(0U);
            if (ret < 0) {
                return ret;
            }
        }

        /* Handle one control event before processing timer ticks. */
        if (k_sem_take(&chase_press, K_NO_WAIT) == 0) {
            ret = select_or_toggle_pattern(
                SEQUENCER_MODE_CHASE, &running);
        } else if (k_sem_take(&pairs_press, K_NO_WAIT) == 0) {
            ret = select_or_toggle_pattern(
                SEQUENCER_MODE_PAIRS, &running);
        } else if (k_sem_take(&faster_press, K_NO_WAIT) == 0) {
            ret = adjust_pattern_speed(true, running);
        } else if (k_sem_take(&slower_press, K_NO_WAIT) == 0) {
            ret = adjust_pattern_speed(false, running);
        } else if (k_msgq_get(
                       &ble_command_queue,
                       &command,
                       K_NO_WAIT) == 0) {
            ret = apply_control_command(&command, &running);
        } else if (k_msgq_get(&morse_command_queue, &morse_command,
                              K_NO_WAIT) == 0) {
            ret = apply_morse_command(&morse_command, &running);
        } else {
            control_event = false;

            if (k_sem_take(&pattern_tick, K_NO_WAIT) == 0 && running) {
                sequencer_advance();
                ret = set_output_mask(sequencer_get_mask());
            }
        }

        if (ret == 0) {
            uint8_t previous_mask = morse.mask;
            morse_step(&morse, (uint64_t)k_uptime_get());
            if (morse.mask != previous_mask) {
                ret = set_output_mask(morse.mask);
            }
            ble_morse_publish(&morse);
        }

        if (ret < 0) {
            pattern_timer_stop();
            printk("Sequencer action failed: %d\n", ret);
            return ret;
        }

        if (control_event) {
            publish_state(running);
        }
    }
}
