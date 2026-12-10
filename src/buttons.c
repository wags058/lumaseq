#include "buttons.h"
#include <errno.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#define DEBOUNCE_MS 30

struct button_context {
    struct gpio_dt_spec gpio;
    enum button_id id;
    struct gpio_callback callback;
    struct k_work_delayable debounce;
    int stable_state;
};

static struct button_context buttons[] = {
    {
        .gpio = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios),
        .id = BUTTON_CHASE
    },
    {
        .gpio = GPIO_DT_SPEC_GET(DT_ALIAS(sw1), gpios),
        .id = BUTTON_PAIRS
    },
    {
        .gpio = GPIO_DT_SPEC_GET(DT_ALIAS(sw2), gpios),
        .id = BUTTON_FASTER
    },
    {
        .gpio = GPIO_DT_SPEC_GET(DT_ALIAS(sw3), gpios),
        .id = BUTTON_SLOWER
    }
};

static button_handler_t press_handler;

static void debounce_handler(struct k_work *work)
{
    struct k_work_delayable *delayed =
        k_work_delayable_from_work(work);

    struct button_context *button =
        CONTAINER_OF(delayed, struct button_context, debounce);

    int state = gpio_pin_get_dt(&button->gpio);

    if (state < 0) {
        printk("Button read failed: %d\n", state);
        return;
    }

    if (state == button->stable_state) {
        return;
    }

    button->stable_state = state;

    if (state == 1) {
        press_handler(button->id);
    }
}

static void button_pressed(const struct device *port,
                           struct gpio_callback *callback,
                           uint32_t pins)
{
    (void)port;
    (void)pins;

    struct button_context *button =
        CONTAINER_OF(callback, struct button_context, callback);

    (void)k_work_reschedule(&button->debounce,
                           K_MSEC(DEBOUNCE_MS));
}

static int initialize_button(struct button_context *button)
{
    if (!gpio_is_ready_dt(&button->gpio)) {
        return -ENODEV;
    }

    int ret = gpio_pin_configure_dt(&button->gpio, GPIO_INPUT);

    if (ret < 0) {
        return ret;
    }

    button->stable_state = gpio_pin_get_dt(&button->gpio);

    if (button->stable_state < 0) {
        return button->stable_state;
    }

    k_work_init_delayable(&button->debounce, debounce_handler);

    gpio_init_callback(&button->callback,
                       button_pressed,
                       BIT(button->gpio.pin));

    return gpio_add_callback(button->gpio.port,
                             &button->callback);
}

int buttons_init(button_handler_t handler)
{
    if (handler == NULL) {
        return -EINVAL;
    }

    press_handler = handler;

    int ret = 0;
    size_t registered = 0;

    /* Prepare all buttons before enabling their interrupts. */
    for (; registered < ARRAY_SIZE(buttons); registered++) {
        ret = initialize_button(&buttons[registered]);

        if (ret < 0) {
            goto cleanup;
        }
    }

    for (size_t i = 0; i < ARRAY_SIZE(buttons); i++) {
        ret = gpio_pin_interrupt_configure_dt(
            &buttons[i].gpio, GPIO_INT_EDGE_BOTH);

        if (ret < 0) {
            goto cleanup;
        }
    }

    return 0;

cleanup:
    for (size_t i = 0; i < registered; i++) {
        (void)gpio_pin_interrupt_configure_dt(
            &buttons[i].gpio, GPIO_INT_DISABLE);

        (void)gpio_remove_callback(buttons[i].gpio.port,
                                   &buttons[i].callback);

        (void)k_work_cancel_delayable(&buttons[i].debounce);
    }

    return ret;
}