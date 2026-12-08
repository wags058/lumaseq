#include "leds.h"
#include <zephyr/sys/printk.h>

int main(void) {
    int ret = leds_init();

    if (ret < 0) {
        printk("LED initialization failed: %d\n", ret);
        return ret;
    }

    /* turn on all LEDs */
    ret = leds_set_mask(0x0F);

    if (ret < 0) {
        printk("LED output failed: %d\n", ret);
        return ret;
    }

    printk("LumaSeq: LED module ready\n");

    return 0;
}
