// Simulate only the queue and GATT transport. No Bluetooth connection or input injection.
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/lock.h>

static int mouse_q=1;
static uint8_t queue[3][5];
static unsigned queued;
static unsigned uxQueueSpacesAvailable(int q){return 3-queued;}
static void xQueueReset(int q){queued=0;}
static void xQueueSend(int q,const uint8_t *p,int timeout){
    assert(q && queued<3);memcpy(queue[queued++],p,5);
}

typedef int esp_gatt_if_t;
typedef struct {int handle,mode;} hid_report_map_t;
static hid_report_map_t report;
static hid_report_map_t *hid_dev_rpt_by_id(uint8_t id,uint8_t type){return &report;}
static uint8_t packet[32];
static unsigned length_sent;
#define ESP_LOGD(...) ((void)0)
static void esp_ble_gatts_send_indicate(int iface,int id,int handle,unsigned len,uint8_t *data,bool ack){
    assert(len<=sizeof packet);memcpy(packet,data,len);length_sent=len;
}

#include "mouse_device.inc"

static void descriptor(void){
    // The first Application collection is mouse input. Check the complete field order,
    // report ID, bit widths, signed ranges and the actual frame emitted in each protocol.
    const uint8_t expected[]={
        5,1,9,2,0xa1,1,0x85,1,9,1,0xa1,0,
        5,9,0x19,1,0x29,5,0x15,0,0x25,1,0x75,1,0x95,5,0x81,2, // five buttons
        0x75,3,0x95,1,0x81,1,                                   // pad to byte
        5,1,9,0x30,9,0x31,9,0x38,0x15,0x81,0x25,127,0x75,8,0x95,3,0x81,6, // X,Y,wheel
        5,12,0x0a,0x38,2,0x95,1,0x81,6,0xc0,0xc0                 // AC Pan
    };
    assert(sizeof hidReportMap<=HIDD_LE_REPORT_MAP_MAX_LEN && sizeof hidReportMap>sizeof expected);
    assert(!memcmp(hidReportMap,expected,sizeof expected));
    assert(HID_MOUSE_IN_RPT_LEN==5 && HID_RPT_ID_MOUSE_IN==1);
    uint8_t sample[]={31,-4,5,-1,1};
    report.mode=HID_PROTOCOL_MODE_REPORT;
    hid_dev_send_report(0,0,HID_RPT_ID_MOUSE_IN,HID_REPORT_TYPE_INPUT,5,sample);
    assert(length_sent==5&&!memcmp(sample,packet,5));
    report.mode=HID_PROTOCOL_MODE_BOOT;
    hid_dev_send_report(0,0,HID_RPT_ID_MOUSE_IN,HID_REPORT_TYPE_INPUT,5,sample);
    assert(length_sent==3&&packet[0]==7&&packet[1]==252&&packet[2]==5);
    assert(sample[0]==31);
    uint8_t keys[30]={5,0,4,5,6,7,8,9};
    hid_dev_send_report(0,0,HID_RPT_ID_KEY_IN,HID_REPORT_TYPE_INPUT,sizeof keys,keys);
    assert(length_sent==8 && !memcmp(packet,keys,8));
    keys[8]=10;
    hid_dev_send_report(0,0,HID_RPT_ID_KEY_IN,HID_REPORT_TYPE_INPUT,sizeof keys,keys);
    assert(length_sent==8 && !memcmp(packet,(uint8_t[]){5,0,1,1,1,1,1,1},8));
    report.mode=HID_PROTOCOL_MODE_REPORT;
    hid_dev_send_report(0,0,HID_RPT_ID_KEY_IN,HID_REPORT_TYPE_INPUT,sizeof keys,keys);
    assert(length_sent==30 && !memcmp(packet,keys,30));
    puts("PASS BLE keyboard boot protocol, rollover and return to full-width reports");
}

static void expect(unsigned count,int buttons,int x,int y,int wheel,int pan){
    const uint8_t want[]={buttons,x,y,wheel,pan};
    assert(queued==count && count>0 && !memcmp(queue[count-1],want,5));
}

int main(void){
    descriptor();
    assert(KC_MS_UP==240 && KC_MS_ACCEL2==255);
    for(unsigned i=0;i<5;i++){
        queued=0;
        dd_mouse_tap(KC_MS_BTN1+i);
        expect(2,0,0,0,0,0);
        assert(queue[0][0]==1u<<i);
    }
    queued=0;
    mouse_action(0,KC_MS_BTN1);
    mouse_action(1,KC_MS_BTN1);
    mouse_action(0,0);
    expect(1,1,0,0,0,0); // a second key still owns the first button
    dd_mouse_tap(KC_MS_BTN1);
    dd_mouse_tap(KC_MS_BTN3);
    expect(3,1,0,0,0,0);
    assert(queue[1][0]==5);
    queued=0;
    mouse_action(2,KC_MS_LEFT);
    expect(1,1,-15,0,0,0);
    dd_mouse_tap(KC_MS_WH_RIGHT);
    expect(2,1,0,0,0,1);
    dd_mouse_tap(KC_MS_BTN2); // one slot left, never enqueue half a click
    assert(queued==2);
    mouse_action(2,KC_MS_WH_LEFT);
    expect(3,1,0,0,0,-1);
    mouse_action(1,0); // release has priority over an entire queue of motion
    expect(1,0,0,0,0,0);
    dd_mouse_tap(KC_MS_WH_UP);
    expect(2,0,0,0,1,0);
    mouse_action(0,KC_MS_WH_DOWN);
    expect(3,0,0,0,-1,0);
    const int steps[]={4,15,48};
    for(unsigned i=0;i<3;i++){
        queued=0;
        dd_mouse_tap(KC_MS_ACCEL0+i);
        dd_mouse_tap(KC_MS_UP);
        expect(1,0,0,-steps[i],0,0);
        mouse_action(1,KC_MS_DOWN);
        expect(2,0,0,steps[i],0,0);
        mouse_action(2,KC_MS_RIGHT);
        expect(3,0,steps[i],0,0,0);
    }
    mouse_action(3,KC_MS_BTN5);
    mouse_reset();
    expect(1,0,0,0,0,0);
    dd_mouse_tap(KC_MS_UP);
    expect(2,0,0,-15,0,0);
    puts("PASS BLE mouse descriptor, boot width, five buttons, holds, queue pressure, wheels and speed reset");
}
