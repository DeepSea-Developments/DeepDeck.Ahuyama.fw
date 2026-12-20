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
static uint8_t marker;
static bool fail,drop,stopping,removed,advertising;
static unsigned releases;
static int nvs_open(const char *ns,int mode,int *h){*h=1;return 0;}
static int nvs_get_u8(int h,const char *key,uint8_t *v){*v=marker;return 0;}
static int nvs_set_u8(int h,const char *key,uint8_t v){if(fail)return -1;marker=v;return 0;}
static int nvs_commit(int h){return 0;}
static void nvs_close(int h){}
static int esp_ble_get_bond_device_num(void){return 0;}
static int esp_ble_get_bond_device_list(int *count,esp_ble_bond_dev_t *list){abort();}
static int esp_timer_get_time(void){return 1000;}
static void dd_request_release(void){releases++;}
static void esp_ble_gap_stop_advertising(void){advertising=false;}
static int esp_ble_gap_disconnect(uint8_t *addr){stopping=true;return 0;}
static void vTaskDelay(unsigned ticks);
static int esp_ble_remove_bond_device(uint8_t *addr);
#include "../components/ble/ble_hosts.inc"

static int start_if_enabled(void){
    advertising=peers.mode!=DD_PAUSED && !peers.connected;
    return ESP_OK;
}
static void vTaskDelay(unsigned ticks){
    if(stopping && !drop){
        peers.connected=false;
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
    dd_peer a={{1}};
    assert(read_bonds()==0 && dd_host_accept(a.id));
    host_connected(&peers,a);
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
    host_connected(&peers,a);
    assert(peers.mode==DD_AUTO && peers.count==1);
    puts("PASS forget ordering, storage failure, delayed disconnect, restart, cancel and re-pair");
}
