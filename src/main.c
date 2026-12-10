#include "leds.h"
#include "sequencer.h"
#include "pattern_timer.h"
#include "buttons.h"
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <stdbool.h>
#include <zephyr/sys/util.h>

#define CHASE_INTERVAL_MS 500
K_SEM_DEFINE(pattern_tick, 0, 1);
K_SEM_DEFINE(button_press, 0, K_SEM_MAX_LIMIT);

static void on_pattern_tick(void) {
    k_sem_give(&pattern_tick);
}

static void on_button_press(enum button_id button) {
    if(button == BUTTON_START_STOP) {
        k_sem_give(&button_press);
    }
}

static int set_chase_running(bool run) {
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

    return pattern_timer_start(CHASE_INTERVAL_MS, on_pattern_tick);
}

int main(void) {
    bool running = true;

    struct k_poll_event events[] = {
        K_POLL_EVENT_INITIALIZER(K_POLL_TYPE_SEM_AVAILABLE, K_POLL_MODE_NOTIFY_ONLY, &pattern_tick),
        K_POLL_EVENT_INITIALIZER(K_POLL_TYPE_SEM_AVAILABLE, K_POLL_MODE_NOTIFY_ONLY, &button_press)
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

    ret = set_chase_running(running);
    if (ret < 0) {
        printk("Chase startup failed: %d\n", ret);
        return ret;
    }

    printk("LumaSeq: starting chase sequence\n");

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

        /* handle a button press before a pending timer tick. */
        if (k_sem_take(&button_press, K_NO_WAIT) == 0) {
            ret = set_chase_running(!running);

            if (ret < 0) {
                pattern_timer_stop();
                printk("State change failed: %d\n", ret);
                return ret;
            }

            running = !running;

            printk("Chase %s\n",
                   running ? "running" : "stopped");

            continue;
        }

        if (k_sem_take(&pattern_tick, K_NO_WAIT) != 0 ||
            !running) {
            continue;
        }

        sequencer_advance();

        ret = leds_set_mask(sequencer_get_mask());

        if (ret < 0) {
            pattern_timer_stop();
            printk("LED output failed: %d\n", ret);
            return ret;
        }
    }
}
