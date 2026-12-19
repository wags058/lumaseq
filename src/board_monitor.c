#include "board_monitor.h"
#include "board_telemetry.h"

#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/hci_types.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>

static const struct device *const temperature = DEVICE_DT_GET(DT_NODELABEL(temp));
static const struct adc_dt_spec supply = ADC_DT_SPEC_GET(DT_PATH(zephyr_user));
static struct k_spinlock snapshot_lock;
static uint8_t snapshot[BOARD_TELEMETRY_SIZE] = {BOARD_TELEMETRY_VERSION};
static uint32_t sequence;
static uint32_t connection_generation;

static const struct bt_uuid_128 monitor_service_uuid =
    BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x8e7b0010, 0x6c3a, 0x4d2f, 0x9b51, 0x2e8f0a6c4d90));
static const struct bt_uuid_128 monitor_value_uuid =
    BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x8e7b0011, 0x6c3a, 0x4d2f, 0x9b51, 0x2e8f0a6c4d90));

static ssize_t read_monitor(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                            uint16_t len, uint16_t offset)
{
    uint8_t value[BOARD_TELEMETRY_SIZE];
    k_spinlock_key_t key = k_spin_lock(&snapshot_lock);
    memcpy(value, snapshot, sizeof(value));
    k_spin_unlock(&snapshot_lock, key);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, value, sizeof(value));
}

BT_GATT_SERVICE_DEFINE(board_monitor_service, BT_GATT_PRIMARY_SERVICE(&monitor_service_uuid.uuid),
                       BT_GATT_CHARACTERISTIC(&monitor_value_uuid.uuid,
                                              BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                                              BT_GATT_PERM_READ, read_monitor, NULL, NULL),
                       BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE));

static void clear_connection_sample(struct bt_conn *conn, uint8_t reason)
{
    (void)conn;
    (void)reason;
    /* A new peer must never read RSSI belonging to the previous connection. */
    k_spinlock_key_t key = k_spin_lock(&snapshot_lock);
    memset(snapshot + 1, 0, 7);
    connection_generation++;
    k_spin_unlock(&snapshot_lock, key);
}

BT_CONN_CB_DEFINE(monitor_callbacks) = {.disconnected = clear_connection_sample};

static int read_rssi(struct bt_conn *conn, int8_t *value)
{
    uint16_t handle;
    int err = bt_hci_get_conn_handle(conn, &handle);
    if (err) {
        return err;
    }
    struct net_buf *command = bt_hci_cmd_alloc(K_MSEC(100));
    if (command == NULL) {
        return -ENOMEM;
    }
    struct bt_hci_cp_read_rssi *params = net_buf_add(command, sizeof(*params));
    params->handle = sys_cpu_to_le16(handle);
    struct net_buf *response = NULL;
    err = bt_hci_cmd_send_sync(BT_HCI_OP_READ_RSSI, command, &response);
    if (err) {
        return err;
    }
    if (response == NULL || response->len < sizeof(struct bt_hci_rp_read_rssi)) {
        if (response != NULL) {
            net_buf_unref(response);
        }
        return -EIO;
    }
    const struct bt_hci_rp_read_rssi *result = (const void *)response->data;
    if (result->status != 0U || sys_le16_to_cpu(result->handle) != handle || result->rssi == 127 ||
        result->rssi < -127 || result->rssi > 20) {
        err = -EIO;
    } else {
        *value = result->rssi;
    }
    net_buf_unref(response);
    return err;
}

static void publish_for_connection(struct bt_conn *conn, void *data)
{
    struct bt_conn_info info;
    if (bt_conn_get_info(conn, &info) != 0 || info.state != BT_CONN_STATE_CONNECTED) {
        return;
    }
    struct board_telemetry *sample = data;
    k_spinlock_key_t key = k_spin_lock(&snapshot_lock);
    uint32_t generation = connection_generation;
    k_spin_unlock(&snapshot_lock, key);
    if (read_rssi(conn, &sample->rssi_dbm) == 0) {
        sample->valid |= BOARD_RSSI_VALID;
    }
    uint8_t packet[BOARD_TELEMETRY_SIZE];
    if (board_telemetry_encode(sample, packet, sizeof(packet)) != 0) {
        return;
    }
    key = k_spin_lock(&snapshot_lock);
    if (generation != connection_generation) {
        k_spin_unlock(&snapshot_lock, key);
        return;
    }
    memcpy(snapshot, packet, sizeof(snapshot));
    k_spin_unlock(&snapshot_lock, key);
    /* Notify this exact connection; never transfer a sample to a replacement peer. */
    (void)bt_gatt_notify_uuid(conn, &monitor_value_uuid.uuid, board_monitor_service.attrs, packet,
                              sizeof(packet));
}

static void monitor_thread(void *a, void *b, void *c)
{
    (void)a;
    (void)b;
    (void)c;
    bool adc_ready = adc_is_ready_dt(&supply) && adc_channel_setup_dt(&supply) == 0;
    if (!adc_ready) {
        printk("Board monitor: supply ADC unavailable\n");
    }
    while (true) {
        struct board_telemetry sample = {.sequence = ++sequence};
        struct sensor_value temp;
        if (device_is_ready(temperature) && sensor_sample_fetch(temperature) == 0 &&
            sensor_channel_get(temperature, SENSOR_CHAN_DIE_TEMP, &temp) == 0) {
            int32_t centi = temp.val1 * 100 + temp.val2 / 10000;
            if (centi >= -5000 && centi <= 15000) {
                sample.temperature_centi_c = (int16_t)centi;
                sample.valid |= BOARD_TEMP_VALID;
            }
        }
        int16_t raw;
        struct adc_sequence conversion = {
            .buffer = &raw,
            .buffer_size = sizeof(raw),
            .calibrate = sequence == 1U || sequence % 60U == 0U,
        };
        if (adc_ready && adc_sequence_init_dt(&supply, &conversion) == 0 &&
            adc_read_dt(&supply, &conversion) == 0) {
            int32_t mv = raw;
            if (adc_raw_to_millivolts_dt(&supply, &mv) == 0 && mv > 0 && mv <= 6000) {
                sample.supply_mv = (uint16_t)mv;
                sample.valid |= BOARD_VDD_VALID;
            }
        }
        sample.uptime_ms = (uint64_t)k_uptime_get();
        uint8_t packet[BOARD_TELEMETRY_SIZE];
        if (board_telemetry_encode(&sample, packet, sizeof(packet)) == 0) {
            k_spinlock_key_t key = k_spin_lock(&snapshot_lock);
            memcpy(snapshot, packet, sizeof(snapshot));
            k_spin_unlock(&snapshot_lock, key);
        }
        bt_conn_foreach(BT_CONN_TYPE_LE, publish_for_connection, &sample);
        k_sleep(K_SECONDS(1));
    }
}

K_THREAD_DEFINE(board_monitor_thread, 2048, monitor_thread, NULL, NULL, NULL, 7, 0, SYS_FOREVER_MS);

void board_monitor_start(void)
{
    k_thread_start(board_monitor_thread);
}
