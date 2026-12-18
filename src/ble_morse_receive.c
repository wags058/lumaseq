#include "ble_morse_receive.h"
#include "morse_nn.h"
#include <errno.h>
#include <math.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/crc.h>
#define UUID(v) BT_UUID_INIT_128(BT_UUID_128_ENCODE(v,0x6c3a,0x4d2f,0x9b51,0x2e8f0a6c4d90))
static const struct bt_uuid_128 service_id=UUID(0x8e7b0030), command_id=UUID(0x8e7b0031), result_id=UUID(0x8e7b0032);
struct frame {uint16_t seq;uint32_t generation;uint8_t values[64];};
K_MSGQ_DEFINE(receive_frames,sizeof(struct frame),2,4);
K_MUTEX_DEFINE(lock);
static struct frame collecting;
static unsigned position;
static bool started;
static uint32_t generation,revision;
static uint8_t result[20]={1};
static void notify(struct k_work *work);
K_WORK_DEFINE(result_work,notify);
static ssize_t read_result(struct bt_conn *conn,const struct bt_gatt_attr *attr,void *buf,uint16_t len,uint16_t offset)
{
    uint8_t copy[20];k_mutex_lock(&lock,K_FOREVER);memcpy(copy,result,20);k_mutex_unlock(&lock);
    return bt_gatt_attr_read(conn,attr,buf,len,offset,copy,20);
}
static ssize_t write_frame(struct bt_conn *conn,const struct bt_gatt_attr *attr,const void *buf,uint16_t len,uint16_t offset,uint8_t flags)
{
    (void)conn;(void)attr;
    if(offset || flags || len<3 || len>20) return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    const uint8_t *b=buf;uint16_t seq=sys_get_le16(b+1);int err=0;
    k_mutex_lock(&lock,K_FOREVER);
    if(b[0]==4 && len==3) {generation++;started=false;position=0;k_msgq_purge(&receive_frames);}
    else if(b[0]==1 && len==3) {collecting.seq=seq;collecting.generation=generation;position=0;started=true;}
    else if(b[0]==2 && len>=5 && started && seq==collecting.seq && b[3]==position && position+len-4<=64) {
        memcpy(collecting.values+position,b+4,len-4);position+=len-4;
    } else if(b[0]==3 && len==3 && started && seq==collecting.seq && position==64) {
        err=k_msgq_put(&receive_frames,&collecting,K_NO_WAIT);started=false;
    } else err=-EINVAL;
    k_mutex_unlock(&lock);
    return err ? BT_GATT_ERR(err==-ENOMSG ? BT_ATT_ERR_INSUFFICIENT_RESOURCES:BT_ATT_ERR_VALUE_NOT_ALLOWED):len;
}
static void ccc(const struct bt_gatt_attr *attr,uint16_t value) {(void)attr;(void)value;}
BT_GATT_SERVICE_DEFINE(receive_service,
    BT_GATT_PRIMARY_SERVICE(&service_id.uuid),
    BT_GATT_CHARACTERISTIC(&command_id.uuid,BT_GATT_CHRC_WRITE,BT_GATT_PERM_WRITE,NULL,write_frame,NULL),
    BT_GATT_CHARACTERISTIC(&result_id.uuid,BT_GATT_CHRC_READ|BT_GATT_CHRC_NOTIFY,BT_GATT_PERM_READ,read_result,NULL,NULL),
    BT_GATT_CCC(ccc,BT_GATT_PERM_READ|BT_GATT_PERM_WRITE));
static void notify(struct k_work *work)
{
    (void)work;uint8_t copy[20];k_mutex_lock(&lock,K_FOREVER);memcpy(copy,result,20);k_mutex_unlock(&lock);
    (void)bt_gatt_notify_uuid(NULL,&result_id.uuid,receive_service.attrs,copy,20);
}
void ble_morse_receive_disconnected(void)
{
    k_mutex_lock(&lock,K_FOREVER);generation++;started=false;position=0;k_msgq_purge(&receive_frames);k_mutex_unlock(&lock);
}
static void inference_worker(void *a,void *b,void *c)
{
    (void)a;(void)b;(void)c;
    for(;;) {
        struct frame frame;k_msgq_get(&receive_frames,&frame,K_FOREVER);
        float logits[36];int64_t begin=k_uptime_get();int label=morse_nn_predict(frame.values,logits);
        float sum=0;for(int i=0;i<36;i++) sum+=expf(logits[i]-logits[label]);
        k_mutex_lock(&lock,K_FOREVER);
        if(frame.generation==generation) {
            result[0]=1;result[1]=1;result[2]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"[label];
            result[3]=(uint8_t)(100.0f/sum);sys_put_le16(frame.seq,result+4);sys_put_le16(1,result+6);
            sys_put_le32(++revision,result+8);sys_put_le32(k_uptime_get()-begin,result+12);
            sys_put_le32(crc32_ieee(frame.values,64),result+16);k_work_submit(&result_work);
        }
        k_mutex_unlock(&lock);
    }
}
/* Matrix inference never runs on the BLE RX/system workqueue. */
K_THREAD_DEFINE(morse_inference,12288,inference_worker,NULL,NULL,NULL,10,K_FP_REGS,0);

