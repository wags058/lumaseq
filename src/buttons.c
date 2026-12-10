#include "buttons.h"
#include <errno.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#define DEBOUNCE_MS 30

static const struct gpio_dt_spec button0 = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);
static struct gpio_callback button_callback;
static button_handler_t press_handler;
static int stable_state;
static void debounce_handler(struct k_work *work) {
    (void)work;
    int state = gpio_pin_get_dt(&button0);
    if (state < 0) {
        printk("Button read failed: %d\n", state);
        return;
    }

    if (state == stable_state) {
        return;
    }
    stable_state = state;

    if (state == 1) {
        press_handler(BUTTON_START_STOP);
    }
}

K_WORK_DELAYABLE_DEFINE(debounce_work, debounce_handler);

static void button_pressed(const struct device *port, struct gpio_callback *callback, uint32_t pins) {
    (void)port;
    (void)callback;
    (void)pins;
    (void)k_work_reschedule(&debounce_work, K_MSEC(DEBOUNCE_MS));
}

int buttons_init(button_handler_t handler) {
    if (handler == NULL) {
        return -EINVAL;
    }
    
    if (!gpio_is_ready_dt(&button0)) {
        return -ENODEV;
    }

    int ret = gpio_pin_configure_dt(&button0, GPIO_INPUT);

    if (ret < 0) {
        return ret;
    }

    stable_state = gpio_pin_get_dt(&button0);

    if (stable_state < 0) {
        return stable_state;
    }

    press_handler = handler;

    gpio_init_callback(&button_callback, button_pressed, BIT(button0.pin));

    ret = gpio_add_callback(button0.port, &button_callback);

    if (ret < 0) {
        return ret;
    }

    ret = gpio_pin_interrupt_configure_dt(
        &button0, GPIO_INT_EDGE_BOTH);

    if (ret < 0) {
        gpio_remove_callback(button0.port, &button_callback);
    }

    return ret;
}