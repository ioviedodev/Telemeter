#include "control.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "nvs_flash.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define NAME "Telemeter-Remoto"
#define NUS(id) BLE_UUID128_INIT(0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,id,0x00,0x40,0x6e)
static const ble_uuid128_t service=NUS(1), rx=NUS(2), tx=NUS(3);
static QueueHandle_t commands;
static uint16_t tx_handle;
static portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
static uint16_t peer=BLE_HS_CONN_HANDLE_NONE;
static char last[21]="READY";

bool control_poll(char *buf)
{
    return commands && xQueueReceive(commands,buf,0)==pdTRUE;
}

void control_reply(const char *text)
{
    char msg[21];
    snprintf(msg,sizeof msg,"%.20s",text);
    printf("BLE %s\n",msg);
    portENTER_CRITICAL(&lock);
    strcpy(last,msg);
    uint16_t conn=peer;
    portEXIT_CRITICAL(&lock);
    if (conn!=BLE_HS_CONN_HANDLE_NONE) {
        struct os_mbuf *om=ble_hs_mbuf_from_flat(msg,strlen(msg));
        if (om) ble_gatts_notify_custom(conn,tx_handle,om);
    }
}

static int access_cb(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg)
{
    if (ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR) {
        char msg[21];
        portENTER_CRITICAL(&lock);
        strcpy(msg,last);
        portEXIT_CRITICAL(&lock);
        return os_mbuf_append(ctxt->om,msg,strlen(msg)) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
    }
    char cmd[64]={0};
    int len=OS_MBUF_PKTLEN(ctxt->om);
    if (!len || len>=sizeof cmd || os_mbuf_copydata(ctxt->om,0,len,cmd))
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    while (len && (cmd[len-1]=='\r' || cmd[len-1]=='\n')) cmd[--len]=0;
    if (!len || memchr(cmd,0,len)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    return xQueueSend(commands,cmd,0)==pdTRUE ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static const struct ble_gatt_svc_def services[]={
    {.type=BLE_GATT_SVC_TYPE_PRIMARY,.uuid=&service.u,
     .characteristics=(struct ble_gatt_chr_def[]){
        {.uuid=&rx.u,.access_cb=access_cb,.flags=BLE_GATT_CHR_F_WRITE|BLE_GATT_CHR_F_WRITE_NO_RSP},
        {.uuid=&tx.u,.access_cb=access_cb,.val_handle=&tx_handle,
         .flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_NOTIFY},
        {0}}},
    {0}
};

static void advertise(void);
static int event_cb(struct ble_gap_event *ev,void *arg)
{
    if (ev->type==BLE_GAP_EVENT_SUBSCRIBE && ev->subscribe.attr_handle==tx_handle) {
        portENTER_CRITICAL(&lock);
        peer=ev->subscribe.cur_notify?ev->subscribe.conn_handle:BLE_HS_CONN_HANDLE_NONE;
        portEXIT_CRITICAL(&lock);
    } else if (ev->type==BLE_GAP_EVENT_DISCONNECT ||
               (ev->type==BLE_GAP_EVENT_CONNECT && ev->connect.status) ||
               ev->type==BLE_GAP_EVENT_ADV_COMPLETE) {
        portENTER_CRITICAL(&lock);
        peer=BLE_HS_CONN_HANDLE_NONE;
        portEXIT_CRITICAL(&lock);
        xQueueReset(commands);
        advertise();
    }
    return 0;
}

static void advertise(void)
{
    uint8_t type;
    struct ble_hs_adv_fields fields={.flags=BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP,
        .name=(uint8_t *)NAME,.name_len=sizeof(NAME)-1,.name_is_complete=1};
    struct ble_gap_adv_params params={.conn_mode=BLE_GAP_CONN_MODE_UND,.disc_mode=BLE_GAP_DISC_MODE_GEN};
    if (ble_hs_id_infer_auto(0,&type) || ble_gap_adv_set_fields(&fields) ||
        ble_gap_adv_start(type,NULL,BLE_HS_FOREVER,&params,event_cb,NULL))
        puts("BLE ADV ERROR");
    else puts("BLE " NAME);
}

static void host(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void control_init(void)
{
    commands=xQueueCreate(4,64);
    if (!commands || nvs_flash_init()!=ESP_OK || nimble_port_init()!=ESP_OK) {
        puts("BLE INIT ERROR");
        return;
    }
    ble_hs_cfg.sync_cb=advertise;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_svc_gap_device_name_set(NAME) || ble_gatts_count_cfg(services) ||
        ble_gatts_add_svcs(services)) {
        puts("BLE SERVICE ERROR");
        return;
    }
    nimble_port_freertos_init(host);
}
