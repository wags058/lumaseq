#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/app_version.h>

#define STR_(x) #x
#define STR(x) STR_(x)
static const char information[] =
    "{\"schema\":1,\"application\":\"lumaseq\","
    "\"board\":\"" CONFIG_BOARD_TARGET "\","
    "\"version\":\"" STR(APP_VERSION_MAJOR) "." STR(APP_VERSION_MINOR) "." STR(
        APP_PATCHLEVEL) "+" STR(APP_TWEAK) "\"}";
static const struct bt_uuid_128 service_uuid =
    BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x8e7b0020, 0x6c3a, 0x4d2f, 0x9b51, 0x2e8f0a6c4d90));
static const struct bt_uuid_128 info_uuid =
    BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x8e7b0021, 0x6c3a, 0x4d2f, 0x9b51, 0x2e8f0a6c4d90));
static ssize_t read_info(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                         uint16_t len, uint16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset, information, sizeof(information) - 1);
}
BT_GATT_SERVICE_DEFINE(firmware_information, BT_GATT_PRIMARY_SERVICE(&service_uuid.uuid),
                       BT_GATT_CHARACTERISTIC(&info_uuid.uuid, BT_GATT_CHRC_READ, BT_GATT_PERM_READ,
                                              read_info, NULL, NULL));
