#include "leds.h"
#include <errno.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/util.h>

static const struct gpio_dt_spec leds[] = {
    GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios),
    GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios),
    GPIO_DT_SPEC_GET(DT_ALIAS(led2), gpios),
    GPIO_DT_SPEC_GET(DT_ALIAS(led3), gpios),
};

int leds_init(void) {
    for (size_t i = 0; i < ARRAY_SIZE(leds); i++) {
        if (!gpio_is_ready_dt(&leds[i])) {
            return -ENODEV;
        }

        int ret = gpio_pin_configure_dt(&leds[i], GPIO_OUTPUT_INACTIVE);
        if (ret < 0) {
            return ret;
        }
    }

    return 0;
}

int leds_set_mask(uint8_t mask) {
    /* reject masks that reference LEDs outside bits 0-3. */
    if ((mask & 0xF0U) != 0U) {
        return -EINVAL;
    }

    for (size_t i = 0; i < ARRAY_SIZE(leds); i++) {
        int on = (mask >> i) & 1U;
        int ret = gpio_pin_set_dt(&leds[i], on);
        
        if (ret < 0) {
            return ret;
        }
    }

    return 0;
}