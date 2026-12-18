#include "ble_morse_receive.h"
#include "ble.h"
#include "ble_control.h"
#include "ble_morse.h"

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

static const struct bt_data advertising_data[] = {
    BT_DATA_BYTES(
        BT_DATA_FLAGS,
        BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),

    BT_DATA(
        BT_DATA_NAME_COMPLETE,
        CONFIG_BT_DEVICE_NAME,
        sizeof(CONFIG_BT_DEVICE_NAME) - 1)
};

static int start_advertising(void)
{
    int ret = bt_le_adv_start(
        BT_LE_ADV_CONN_FAST_2,
        advertising_data,
        ARRAY_SIZE(advertising_data),
        NULL,
        0);

    if (ret < 0) {
        printk("BLE advertising failed: %d\n", ret);
        return ret;
    }

    printk("BLE advertising as %s\n", CONFIG_BT_DEVICE_NAME);

    return 0;
}

static void advertising_work_handler(struct k_work *work)
{
    (void)work;

    (void)start_advertising();
}

K_WORK_DEFINE(advertising_work, advertising_work_handler);

static void on_connected(struct bt_conn *conn, uint8_t err)
{
    (void)conn;

    if (err != 0) {
        printk("BLE connection failed: 0x%02x\n",
               (unsigned int)err);
        return;
    }

    printk("BLE connected\n");
}

static void on_disconnected(struct bt_conn *conn, uint8_t reason)
{
    (void)conn;
    ble_control_timing_disconnected();
    ble_morse_disconnected();
    ble_morse_receive_disconnected();

    printk("BLE disconnected: reason 0x%02x\n",
           (unsigned int)reason);
}

static void on_connection_recycled(void)
{
    /* Restart advertising after the connection object is released. */
    (void)k_work_submit(&advertising_work);
}

BT_CONN_CB_DEFINE(connection_callbacks) = {
    .connected = on_connected,
    .disconnected = on_disconnected,
    .recycled = on_connection_recycled
};

int ble_init(void)
{
    int ret = bt_enable(NULL);

    if (ret < 0) {
        printk("Bluetooth initialization failed: %d\n", ret);
        return ret;
    }

    ret = settings_load();
    if (ret < 0) {
        printk("Bluetooth settings load failed: %d\n", ret);
        return ret;
    }

    printk("Bluetooth initialized\n");

    return start_advertising();
}
