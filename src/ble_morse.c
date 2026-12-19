#include "ble_morse.h"
#include <errno.h>
#include <string.h>
#include <zephyr/bluetooth/att.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/sys/byteorder.h>

K_MSGQ_DEFINE(morse_command_queue, sizeof(struct morse_command), 8, 4);

#define MORSE_UUID(value)                                                                          \
    BT_UUID_INIT_128(BT_UUID_128_ENCODE(value, 0x6c3a, 0x4d2f, 0x9b51, 0x2e8f0a6c4d90))
static const struct bt_uuid_128 service_uuid = MORSE_UUID(0x8e7b0005);
static const struct bt_uuid_128 command_uuid = MORSE_UUID(0x8e7b0006);
static const struct bt_uuid_128 state_uuid = MORSE_UUID(0x8e7b0007);
static const struct bt_uuid_128 playback_uuid = MORSE_UUID(0x8e7b0008);

static struct k_spinlock state_lock;
static uint8_t state_value[20] = {1, MORSE_IDLE, 0, MORSE_CAPACITY};
/* Version, status, mask, symbol, run ID, character index, revision. */
static uint8_t playback_value[16] = {1, MORSE_IDLE};
static void notify_handler(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(notify_work, notify_handler);

static ssize_t write_command(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf,
                             uint16_t len, uint16_t offset, uint8_t flags)
{
    (void)conn;
    (void)attr;
    if (flags != 0U) {
        return BT_GATT_ERR(BT_ATT_ERR_NOT_SUPPORTED);
    }
    if (offset != 0U) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }
    if (len < 5U || len > 20U) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    }
    const uint8_t *bytes = buf;
    struct morse_command command = {.operation = bytes[0], .run_id = sys_get_le32(bytes + 1)};
    switch (command.operation) {
    case MORSE_START:
        if (len != 7U || command.run_id == 0U) {
            return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
        }
        command.unit_ms = sys_get_le16(bytes + 5);
        if (command.unit_ms < MORSE_MIN_UNIT_MS || command.unit_ms > MORSE_MAX_UNIT_MS) {
            return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
        }
        break;
    case MORSE_DATA:
        if (len == 5U || command.run_id == 0U) {
            return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
        }
        command.length = len - 5U;
        for (size_t i = 0; i < command.length; i++) {
            if (!morse_supported(bytes[5U + i])) {
                return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
            }
        }
        memcpy(command.data, bytes + 5, command.length);
        break;
    case MORSE_STOP:
    case MORSE_FINISH:
        if (len != 5U || (command.operation == MORSE_FINISH && command.run_id == 0U)) {
            return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
        }
        break;
    default:
        return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
    }
    if (k_msgq_put(&morse_command_queue, &command, K_NO_WAIT) < 0) {
        return BT_GATT_ERR(BT_ATT_ERR_INSUFFICIENT_RESOURCES);
    }
    return len;
}

static ssize_t read_state(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                          uint16_t len, uint16_t offset)
{
    uint8_t snapshot[sizeof(state_value)];
    k_spinlock_key_t key = k_spin_lock(&state_lock);
    memcpy(snapshot, state_value, sizeof(snapshot));
    k_spin_unlock(&state_lock, key);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, snapshot, sizeof(snapshot));
}

static ssize_t read_playback(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                             uint16_t len, uint16_t offset)
{
    uint8_t snapshot[sizeof(playback_value)];
    k_spinlock_key_t key = k_spin_lock(&state_lock);
    memcpy(snapshot, playback_value, sizeof(snapshot));
    k_spin_unlock(&state_lock, key);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, snapshot, sizeof(snapshot));
}

static void ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
    (void)attr;
    if (value == BT_GATT_CCC_NOTIFY) {
        (void)k_work_reschedule(&notify_work, K_NO_WAIT);
    }
}

BT_GATT_SERVICE_DEFINE(morse_service, BT_GATT_PRIMARY_SERVICE(&service_uuid.uuid),
                       BT_GATT_CHARACTERISTIC(&command_uuid.uuid, BT_GATT_CHRC_WRITE,
                                              BT_GATT_PERM_WRITE, NULL, write_command, NULL),
                       BT_GATT_CHARACTERISTIC(&state_uuid.uuid,
                                              BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                                              BT_GATT_PERM_READ, read_state, NULL, NULL),
                       BT_GATT_CCC(ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
                       BT_GATT_CHARACTERISTIC(&playback_uuid.uuid,
                                              BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                                              BT_GATT_PERM_READ, read_playback, NULL, NULL),
                       BT_GATT_CCC(ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE));

static void notify_handler(struct k_work *work)
{
    (void)work;
    if (!bt_is_ready()) {
        return;
    }
    uint8_t snapshot[sizeof(state_value)];
    uint8_t playback[sizeof(playback_value)];
    k_spinlock_key_t key = k_spin_lock(&state_lock);
    memcpy(snapshot, state_value, sizeof(snapshot));
    memcpy(playback, playback_value, sizeof(playback));
    k_spin_unlock(&state_lock, key);
    int ret = bt_gatt_notify_uuid(NULL, &state_uuid.uuid, morse_service.attrs, snapshot,
                                  sizeof(snapshot));
    int playback_ret = bt_gatt_notify_uuid(NULL, &playback_uuid.uuid, morse_service.attrs, playback,
                                           sizeof(playback));
    if (ret == -ENOMEM || ret == -EAGAIN || playback_ret == -ENOMEM || playback_ret == -EAGAIN) {
        (void)k_work_reschedule(&notify_work, K_MSEC(20));
    }
}

void ble_morse_publish(const struct morse_player *player)
{
    uint8_t encoded[20] = {1, player->status, player->mask, morse_free(player)};
    sys_put_le32(player->run_id, encoded + 4);
    sys_put_le32(player->accepted, encoded + 8);
    sys_put_le32(player->completed, encoded + 12);
    uint8_t playback[16] = {1, player->status, player->mask, player->symbol};
    sys_put_le32(player->run_id, playback + 4);
    sys_put_le32(player->completed, playback + 8);
    k_spinlock_key_t key = k_spin_lock(&state_lock);
    bool changed = memcmp(encoded, state_value, 16) != 0;
    bool playback_changed = memcmp(playback, playback_value, 12) != 0;
    if (changed) {
        sys_put_le32(sys_get_le32(state_value + 16) + 1U, encoded + 16);
        memcpy(state_value, encoded, sizeof(encoded));
    }
    if (playback_changed) {
        sys_put_le32(sys_get_le32(playback_value + 12) + 1U, playback + 12);
        memcpy(playback_value, playback, sizeof(playback));
    }
    k_spin_unlock(&state_lock, key);
    if (changed || playback_changed) {
        (void)k_work_reschedule(&notify_work, K_NO_WAIT);
    }
}

void ble_morse_disconnected(void)
{
    /* Wake the application thread even if it was waiting for streamed input. */
    struct morse_command command = {.operation = MORSE_STOP};
    k_msgq_purge(&morse_command_queue);
    (void)k_msgq_put(&morse_command_queue, &command, K_NO_WAIT);
}
