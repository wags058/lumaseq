#include "ble_control.h"
#include "pattern_speed.h"

#include <errno.h>
#include <string.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>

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

static const struct bt_uuid_128 state_uuid =
    BT_UUID_INIT_128(
        BT_UUID_128_ENCODE(
            0x8e7b0003, 0x6c3a, 0x4d2f,
            0x9b51, 0x2e8f0a6c4d90));

static struct k_spinlock state_lock;

/* Mode, running, interval (LE16), revision (LE32). */
static uint8_t state_value[SEQUENCER_STATE_SIZE] = {
    SEQUENCER_MODE_CHASE,
    0,
    (uint8_t)PATTERN_SPEED_DEFAULT_MS,
    (uint8_t)(PATTERN_SPEED_DEFAULT_MS >> 8)
};

static void notify_state_work_handler(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(state_notify_work, notify_state_work_handler);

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

static ssize_t read_state(
    struct bt_conn *conn,
    const struct bt_gatt_attr *attr,
    void *buf,
    uint16_t len,
    uint16_t offset)
{
    uint8_t snapshot[SEQUENCER_STATE_SIZE];
    k_spinlock_key_t key = k_spin_lock(&state_lock);

    memcpy(snapshot, state_value, sizeof(snapshot));
    k_spin_unlock(&state_lock, key);

    return bt_gatt_attr_read(
        conn, attr, buf, len, offset, snapshot, sizeof(snapshot));
}

static void state_ccc_changed(
    const struct bt_gatt_attr *attr,
    uint16_t value)
{
    (void)attr;

    if (value == BT_GATT_CCC_NOTIFY) {
        /* Send the current snapshot as soon as the peer subscribes. */
        (void)k_work_reschedule(&state_notify_work, K_NO_WAIT);
    }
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
        NULL),
    BT_GATT_CHARACTERISTIC(
        &state_uuid.uuid,
        BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
        BT_GATT_PERM_READ,
        read_state,
        NULL,
        NULL),
    BT_GATT_CCC(
        state_ccc_changed,
        BT_GATT_PERM_READ | BT_GATT_PERM_WRITE)
);

static void notify_state_work_handler(struct k_work *work)
{
    (void)work;

    if (!bt_is_ready()) {
        return;
    }

    uint8_t snapshot[SEQUENCER_STATE_SIZE];
    k_spinlock_key_t key = k_spin_lock(&state_lock);

    memcpy(snapshot, state_value, sizeof(snapshot));
    k_spin_unlock(&state_lock, key);

    int ret = bt_gatt_notify_uuid(
        NULL,
        &state_uuid.uuid,
        lumaseq_control_service.attrs,
        snapshot,
        sizeof(snapshot));

    if (ret == -ENOMEM || ret == -EAGAIN) {
        /* Retry with the latest state without blocking the sequencer. */
        (void)k_work_reschedule(&state_notify_work, K_MSEC(20));
    } else if (ret < 0 && ret != -ENOTCONN && ret != -ECONNRESET) {
        printk("BLE state notification failed: %d\n", ret);
    }
}

int ble_control_publish_state(const struct sequencer_state *state)
{
    uint8_t encoded[SEQUENCER_STATE_SIZE];

    int ret = sequencer_state_encode(
        state, 0U, encoded, sizeof(encoded));

    if (ret < 0) {
        return ret;
    }

    k_spinlock_key_t key = k_spin_lock(&state_lock);

    if (memcmp(
            state_value, encoded,
            SEQUENCER_STATE_REVISION_OFFSET) == 0) {
        k_spin_unlock(&state_lock, key);
        return 0;
    }

    uint32_t revision = sys_get_le32(
        state_value + SEQUENCER_STATE_REVISION_OFFSET) + 1U;

    sys_put_le32(
        revision, encoded + SEQUENCER_STATE_REVISION_OFFSET);
    memcpy(state_value, encoded, sizeof(state_value));

    k_spin_unlock(&state_lock, key);

    ret = k_work_reschedule(&state_notify_work, K_NO_WAIT);

    return ret < 0 ? ret : 0;
}
