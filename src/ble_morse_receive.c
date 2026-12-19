/*
 * Bounded envelope upload and asynchronous neural inference.
 * BLE callbacks only validate/copy packets; the low-priority worker owns the
 * classifier. A generation counter discards results after reset/disconnect.
 */
#include "ble_morse_receive.h"
#include "morse_nn.h"

#include <errno.h>
#include <math.h>
#include <string.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/crc.h>

#define RECEIVE_UUID(value)                                                                        \
    BT_UUID_INIT_128(BT_UUID_128_ENCODE(value, 0x6c3a, 0x4d2f, 0x9b51, 0x2e8f0a6c4d90))
#define RESULT_SIZE 20U

enum receive_operation {
    RECEIVE_BEGIN = 1,
    RECEIVE_DATA,
    RECEIVE_FINISH,
    RECEIVE_RESET,
};

struct receive_frame {
    uint16_t sequence;
    uint32_t generation;
    uint8_t samples[MORSE_NN_SAMPLES];
};

static const struct bt_uuid_128 service_uuid = RECEIVE_UUID(0x8e7b0030);
static const struct bt_uuid_128 command_uuid = RECEIVE_UUID(0x8e7b0031);
static const struct bt_uuid_128 result_uuid = RECEIVE_UUID(0x8e7b0032);
static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

K_MSGQ_DEFINE(receive_frames, sizeof(struct receive_frame), 2, 4);
K_MUTEX_DEFINE(receive_lock);

static struct receive_frame collecting;
static unsigned position;
static bool started;
static uint32_t generation;
static uint32_t revision;
static uint8_t result[RESULT_SIZE] = {1};

static void notify_result(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(result_work, notify_result);

/* Caller holds receive_lock. An active inference is cancelled logically. */
static void reset_receiver(void)
{
    generation++;
    started = false;
    position = 0;
    k_msgq_purge(&receive_frames);
    memset(result, 0, sizeof(result));
    result[0] = 1;
    sys_put_le32(revision, result + 8);
    (void)k_work_cancel_delayable(&result_work);
}

static ssize_t read_result(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                           uint16_t len, uint16_t offset)
{
    uint8_t snapshot[RESULT_SIZE];

    k_mutex_lock(&receive_lock, K_FOREVER);
    memcpy(snapshot, result, sizeof(snapshot));
    k_mutex_unlock(&receive_lock);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, snapshot, sizeof(snapshot));
}

static ssize_t write_frame(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf,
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
    if (len < 3U || len > 20U) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    }

    const uint8_t *bytes = buf;
    uint16_t sequence = sys_get_le16(bytes + 1);
    int err = 0;

    k_mutex_lock(&receive_lock, K_FOREVER);
    switch (bytes[0]) {
    case RECEIVE_RESET:
        if (len != 3U) {
            err = -EINVAL;
            break;
        }
        reset_receiver();
        break;
    case RECEIVE_BEGIN:
        if (len != 3U) {
            err = -EINVAL;
            break;
        }
        collecting.sequence = sequence;
        collecting.generation = generation;
        position = 0;
        started = true;
        break;
    case RECEIVE_DATA:
        if (len < 5U || !started || sequence != collecting.sequence || bytes[3] != position ||
            position + len - 4U > MORSE_NN_SAMPLES) {
            err = -EINVAL;
            break;
        }
        memcpy(collecting.samples + position, bytes + 4, len - 4U);
        position += len - 4U;
        break;
    case RECEIVE_FINISH:
        if (len != 3U || !started || sequence != collecting.sequence ||
            position != MORSE_NN_SAMPLES) {
            err = -EINVAL;
            break;
        }
        err = k_msgq_put(&receive_frames, &collecting, K_NO_WAIT);
        started = false;
        break;
    default:
        err = -EINVAL;
        break;
    }
    k_mutex_unlock(&receive_lock);

    if (err == -ENOMSG) {
        return BT_GATT_ERR(BT_ATT_ERR_INSUFFICIENT_RESOURCES);
    }
    return err ? BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED) : len;
}

BT_GATT_SERVICE_DEFINE(receive_service, BT_GATT_PRIMARY_SERVICE(&service_uuid.uuid),
                       BT_GATT_CHARACTERISTIC(&command_uuid.uuid, BT_GATT_CHRC_WRITE,
                                              BT_GATT_PERM_WRITE, NULL, write_frame, NULL),
                       BT_GATT_CHARACTERISTIC(&result_uuid.uuid,
                                              BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                                              BT_GATT_PERM_READ, read_result, NULL, NULL),
                       BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE));

static void notify_result(struct k_work *work)
{
    (void)work;
    uint8_t snapshot[RESULT_SIZE];

    k_mutex_lock(&receive_lock, K_FOREVER);
    memcpy(snapshot, result, sizeof(snapshot));
    k_mutex_unlock(&receive_lock);
    if (snapshot[1] != 1U || !bt_is_ready()) {
        return;
    }

    int err = bt_gatt_notify_uuid(NULL, &result_uuid.uuid, receive_service.attrs, snapshot,
                                  sizeof(snapshot));
    if (err == -ENOMEM || err == -EAGAIN) {
        /* Retry the latest result without stalling the BLE receive thread. */
        (void)k_work_reschedule(&result_work, K_MSEC(20));
    }
}

void ble_morse_receive_disconnected(void)
{
    k_mutex_lock(&receive_lock, K_FOREVER);
    reset_receiver();
    k_mutex_unlock(&receive_lock);
}

static void inference_worker(void *a, void *b, void *c)
{
    (void)a;
    (void)b;
    (void)c;

    for (;;) {
        struct receive_frame frame;
        float logits[MORSE_NN_CLASSES];

        k_msgq_get(&receive_frames, &frame, K_FOREVER);
        k_mutex_lock(&receive_lock, K_FOREVER);
        bool current = frame.generation == generation;
        k_mutex_unlock(&receive_lock);
        if (!current) {
            continue;
        }

        int64_t begin = k_uptime_get();
        int label = morse_nn_predict(frame.samples, logits);
        float sum = 0.0f;

        for (unsigned i = 0; i < MORSE_NN_CLASSES; i++) {
            sum += expf(logits[i] - logits[label]);
        }

        k_mutex_lock(&receive_lock, K_FOREVER);
        if (frame.generation == generation) {
            result[0] = 1;
            result[1] = 1;
            result[2] = alphabet[label];
            result[3] = (uint8_t)(100.0f / sum);
            sys_put_le16(frame.sequence, result + 4);
            sys_put_le16(1, result + 6);
            sys_put_le32(++revision, result + 8);
            sys_put_le32((uint32_t)(k_uptime_get() - begin), result + 12);
            sys_put_le32(crc32_ieee(frame.samples, sizeof(frame.samples)), result + 16);
            (void)k_work_reschedule(&result_work, K_NO_WAIT);
        }
        k_mutex_unlock(&receive_lock);
    }
}

/* Fixed stack and queue; inference never runs on the Bluetooth workqueue. */
K_THREAD_DEFINE(morse_inference, 12288, inference_worker, NULL, NULL, NULL, 10, K_FP_REGS, 0);
