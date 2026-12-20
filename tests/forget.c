// Run the production pause/remove/restore paths without deleting live bonds.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "ble_hosts.h"

typedef int esp_err_t, portMUX_TYPE, nvs_handle_t;
typedef struct {uint8_t bd_addr[6];} esp_ble_bond_dev_t;
enum {ESP_OK=0,ESP_ERR_INVALID_SIZE=1,ESP_ERR_NO_MEM=2,NVS_READONLY=3,NVS_READWRITE=4};
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) assert(!(*(x))++)
#define portEXIT_CRITICAL(x) assert((*(x))--==1)
#define pdMS_TO_TICKS(ms) (ms)
static uint8_t marker,off;
static unsigned now_ms=1,starts,stops;
static int bond_count;
static esp_ble_bond_dev_t bonds[2]={{{1}},{{2}}};
static bool defer;
static int hidd_adv_params;
static bool fail,drop,stopping,removed,advertising;
static unsigned releases;
static int nvs_open(const char *ns,int mode,int *h){*h=1;return 0;}
static int nvs_get_u8(int h,const char *key,uint8_t *v){*v=!strcmp(key,"bt_off")?off:marker;return 0;}
static int nvs_set_u8(int h,const char *key,uint8_t v){if(fail)return -1;if(!strcmp(key,"bt_off"))off=v;else marker=v;return 0;}
static int nvs_commit(int h){return 0;}
static void nvs_close(int h){}
static int esp_ble_get_bond_device_num(void){return bond_count;}
static int esp_ble_get_bond_device_list(int *count,esp_ble_bond_dev_t *list){memcpy(list,bonds,sizeof *bonds * *count);return 0;}
static int64_t esp_timer_get_time(void){return (int64_t)now_ms*1000;}
static void dd_request_release(void){releases++;}
static int esp_ble_gap_stop_advertising(void);
static int esp_ble_gap_start_advertising(int *params);
static int esp_ble_gap_disconnect(uint8_t *addr){stopping=true;return 0;}
static void vTaskDelay(unsigned ticks);
static int esp_ble_remove_bond_device(uint8_t *addr);
#include "../components/ble/ble_hosts.inc"

#include "../components/ble/ble_advertising.inc"
static int esp_ble_gap_start_advertising(int *params){
    assert(!hosts_mux);
    starts++;
    if(!defer){
        advertising=true;
        adv_complete(ADV_STARTING,true);
    }
    return ESP_OK;
}
static int esp_ble_gap_stop_advertising(void){
    assert(!hosts_mux);
    stops++;
    if(!defer){
        advertising=false;
        adv_complete(ADV_STOPPING,true);
    }
    return ESP_OK;
}
static void connect_peer(dd_peer peer){
    link_open(peer.id);
    advertising=false;
    host_connected(&peers,peer);
}
static void vTaskDelay(unsigned ticks){
    if(stopping && !drop){
        peers.connected=false;
        linking=false;
        adv_state=ADV_IDLE;
        stopping=false;
        start_if_enabled();
    }
}
static int esp_ble_remove_bond_device(uint8_t *addr){
    assert(!peers.connected && !advertising && releases && !hosts_mux);
    removed=true;
    return ESP_OK;
}

int main(void){
    adv_ready=true;
    dd_peer a={{1}},b={{2}},c={{3}};
    assert(read_bonds()==0 && dd_host_accept(a.id));
    connect_peer(a);
    fail=true;
    assert(!dd_host_remove(a) && !removed && !releases && peers.connected);
    fail=false;
    drop=true;
    assert(!dd_host_remove(a) && !removed && peers.connected);
    drop=false;
    assert(dd_host_remove(a) && removed && !dd_host_accept(a.id));
    host_removed(&peers,a);
    assert(!dd_host_accept(a.id));
    memset(&peers,0,sizeof peers);
    assert(read_bonds()==0 && !dd_host_accept(a.id));
    assert(dd_host_wait(NULL) && advertising);
    dd_host_cancel();
    assert(!advertising && !dd_host_accept(a.id));
    assert(dd_host_wait(NULL) && dd_host_accept(a.id));
    connect_peer(a);
    assert(peers.mode==DD_AUTO && peers.count==1);
    puts("PASS forget ordering, storage failure, delayed disconnect, restart, cancel and re-pair");

    // Saved laptop -> new phone -> laptop, including a late wake.
    assert(dd_host_wait(NULL) && advertising && !dd_host_accept(a.id));
    connect_peer(b);
    assert(dd_host_wait(&a) && advertising && !peers.connected);
    assert(dd_host_accept(a.id) && !dd_host_accept(b.id) && !dd_host_accept(c.id));
    now_ms+=25000;
    host_watchdog(NULL);
    assert(peers.mode==DD_WAITING && advertising && dd_host_accept(a.id));
    assert(!dd_host_accept(b.id) && !dd_host_accept(c.id));
    connect_peer(a);
    unsigned prior=releases;
    assert(dd_host_wait(&a) && prior==releases && peers.connected);
    assert(dd_host_pause() && !advertising && peers.mode==DD_PAUSED);
    assert(dd_host_wait(&b) && advertising);
    dd_host_cancel();
    assert(!advertising && peers.mode==DD_PAUSED);
    assert(dd_host_wait(&b) && advertising);
    connect_peer(b);
    assert(peers.count==2 && peers.connected);
    puts("PASS two hosts, delayed wake, wrong host exclusion, cancellation and reconnect");

    assert(dd_host_power(false) && off && !advertising && !peers.connected);
    assert(!dd_host_wait(&a) && !dd_host_wait(NULL) && !dd_host_accept(b.id));
    bond_count=2;
    memset(&peers,0,sizeof peers);
    assert(read_bonds()==ESP_OK && peers.mode==DD_OFF && peers.count==2);
    host_watchdog(NULL);
    assert(!advertising);
    fail=true;
    assert(!dd_host_power(true) && peers.mode==DD_OFF && !advertising);
    fail=false;
    assert(dd_host_power(true) && advertising && !off && dd_host_accept(b.id));
    fail=true;
    assert(!dd_host_power(false) && advertising && !off && peers.mode==DD_AUTO);
    fail=false;
    assert(dd_host_pause() && !advertising);
    puts("PASS Bluetooth power, reboot with two bonds and storage failure");

    // Start requested, then Off before the controller responds.
    defer=true;
    assert(dd_host_wait(&a) && adv_state==ADV_STARTING);
    assert(dd_host_power(false));
    unsigned before=stops;
    adv_complete(ADV_STARTING,true);
    assert(stops==before+1 && adv_state==ADV_STOPPING);
    assert(dd_host_power(true) && adv_state==ADV_STOPPING);
    adv_complete(ADV_STOPPING,true);
    assert(adv_state==ADV_STARTING);
    before=starts;
    adv_complete(ADV_STARTING,false);
    assert(starts==before && adv_state==ADV_IDLE);
    defer=false;
    host_watchdog(NULL);
    assert(starts==before+1 && advertising);
    link_open(a.id);
    assert(dd_host_wait(&a) && !stopping);
    now_ms+=11999;
    host_watchdog(NULL);
    assert(!stopping);
    now_ms++;
    host_watchdog(NULL);
    assert(stopping);
    vTaskDelay(20);
    assert(!linking && advertising && peers.count==2);
    puts("PASS rapid toggles, failed advertising start and stalled authentication recovery");
}
