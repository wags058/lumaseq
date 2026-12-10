#include "ble_control.h"

#include <zephyr/bluetooth/att.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>

K_MSGQ_DEFINE(
    ble_command_queue,
    sizeof(struct control_command),
    8,
    4);

static const struct bt_uuid_128 service_uuid =
    BT_UUID_INIT_128(
        BT_UUID_128_ENCODE(
            0x8e7b0001, 0x6c3a, 0x4d2f,
            0x9b51, 0x2e8f0a6c4d90));

static const struct bt_uuid_128 command_uuid =
    BT_UUID_INIT_128(
        BT_UUID_128_ENCODE(
            0x8e7b0002, 0x6c3a, 0x4d2f,
            0x9b51, 0x2e8f0a6c4d90));

static ssize_t write_command(
    struct bt_conn *conn,
    const struct bt_gatt_attr *attr,
    const void *buf,
    uint16_t len,
    uint16_t offset,
    uint8_t flags)
{
    (void)conn;
    (void)attr;

    /* Accept ordinary writes with a response. */
    if (flags != 0U) {
        return BT_GATT_ERR(BT_ATT_ERR_NOT_SUPPORTED);
    }

    if (offset != 0U) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }

    if (len != CONTROL_COMMAND_SIZE) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    }

    struct control_command command;

    int ret = control_command_decode(buf, len, &command);

    if (ret < 0) {
        return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
    }

    ret = k_msgq_put(
        &ble_command_queue,
        &command,
        K_NO_WAIT);

    if (ret < 0) {
        return BT_GATT_ERR(BT_ATT_ERR_INSUFFICIENT_RESOURCES);
    }

    return len;
}

BT_GATT_SERVICE_DEFINE(
    lumaseq_control_service,
    BT_GATT_PRIMARY_SERVICE(&service_uuid.uuid),
    BT_GATT_CHARACTERISTIC(
        &command_uuid.uuid,
        BT_GATT_CHRC_WRITE,
        BT_GATT_PERM_WRITE,
        NULL,
        write_command,
        NULL)
);
