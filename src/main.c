#include "leds.h"
#include "sequencer.h"
#include "pattern_timer.h"
#include "buttons.h"
#include "pattern_speed.h"
#include "ble.h"
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <stdbool.h>
#include <zephyr/sys/util.h>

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

static int set_sequence_running(bool run) {
    pattern_timer_stop();

    /* discard ticks belonging to the previous run. */
    k_sem_reset(&pattern_tick);

    if (!run) {
        return leds_set_mask(0x00);
    }

    sequencer_reset();

    int ret = leds_set_mask(sequencer_get_mask());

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
            &slower_press)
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

    ret = ble_init();

    if (ret < 0) {
        printk("BLE startup failed: %d\n", ret);
        return ret;
    }

    printk("LumaSeq: ready; press a pattern button to start\n");

    while (1) {
        for (size_t i = 0; i < ARRAY_SIZE(events); i++) {
            events[i].state = K_POLL_STATE_NOT_READY;
        }

        ret = k_poll(events, ARRAY_SIZE(events), K_FOREVER);

        if (ret < 0) {
            pattern_timer_stop();
            printk("Event wait failed: %d\n", ret);
            return ret;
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
        } else {
            if (k_sem_take(&pattern_tick, K_NO_WAIT) != 0 ||
                !running) {
                continue;
            }

            sequencer_advance();
            ret = leds_set_mask(sequencer_get_mask());
        }

        if (ret < 0) {
            pattern_timer_stop();
            printk("Sequencer action failed: %d\n", ret);
            return ret;
        }
    }
}
