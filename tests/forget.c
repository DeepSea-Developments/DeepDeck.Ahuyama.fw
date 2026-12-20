// Run the production pause/remove/restore paths without deleting live bonds.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "ble_hosts.h"

typedef int esp_err_t, portMUX_TYPE, nvs_handle_t;
enum {BLE_ADDR_TYPE_PUBLIC=0,BLE_ADDR_TYPE_RANDOM=1,ESP_BLE_ID_KEY_MASK=2,ADV_TYPE_DIRECT_IND_LOW=4};
typedef struct {int addr_type;uint8_t static_addr[6];} esp_ble_pid_keys_t;
typedef struct {int key_mask;esp_ble_pid_keys_t pid_key;} mock_identity;
typedef struct {uint8_t bd_addr[6];mock_identity bond_key;} esp_ble_bond_dev_t;
typedef struct {int adv_type,peer_addr_type;uint8_t peer_addr[6];} esp_ble_adv_params_t;
enum {ESP_OK=0,ESP_ERR_INVALID_SIZE=1,ESP_ERR_NO_MEM=2,NVS_READONLY=3,NVS_READWRITE=4,ESP_ERR_NVS_NOT_FOUND=5};
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) assert(!(*(x))++)
#define portEXIT_CRITICAL(x) assert((*(x))--==1)
#define pdMS_TO_TICKS(ms) (ms)
static uint8_t marker,off;
static unsigned now_ms=1,starts,stops;
static int bond_count;
static esp_ble_bond_dev_t bonds[2]={{{1}},{{2}}};
static bool defer;
static esp_ble_adv_params_t hidd_adv_params,last_params;
static bool fail,drop,stopping,removed,advertising;
static unsigned releases;
static int nvs_open(const char *ns,int mode,int *h){*h=1;return 0;}
static portMUX_TYPE hosts_mux;
static uint8_t names[3];
static uint8_t *stored(const char *key){
    if(!strcmp(key,"bt_off"))return &off;
    if(!strcmp(key,"bt_unpaired"))return &marker;
    if(!strcmp(key,"bn_010000000000"))return &names[0];
    if(!strcmp(key,"bn_020000000000"))return &names[1];
    if(!strcmp(key,"bn_030000000000"))return &names[2];
    abort();
}
static int nvs_get_u8(int h,const char *key,uint8_t *v){*v=*stored(key);return 0;}
static int nvs_set_u8(int h,const char *key,uint8_t v){
    assert(!hosts_mux);
    if(fail)return -1;
    *stored(key)=v;
    return 0;
}
static int nvs_erase_key(int h,const char *key){return nvs_set_u8(h,key,0);}
static int nvs_commit(int h){return 0;}
static void nvs_close(int h){}
static int esp_ble_get_bond_device_num(void){return bond_count;}
static int esp_ble_get_bond_device_list(int *count,esp_ble_bond_dev_t *list){memcpy(list,bonds,sizeof *bonds * *count);return 0;}
static int64_t esp_timer_get_time(void){return (int64_t)now_ms*1000;}
static void dd_request_release(void){releases++;}
static int esp_ble_gap_stop_advertising(void);
static int esp_ble_gap_start_advertising(esp_ble_adv_params_t *params);
static int esp_ble_gap_disconnect(uint8_t *addr){stopping=true;return 0;}
static void vTaskDelay(unsigned ticks);
static int esp_ble_remove_bond_device(uint8_t *addr);
#include "../components/ble/ble_hosts.inc"

static bool sec_conn,encrypted,rotate;
bool dd_bond_encrypted(uint8_t addr[6]){
    assert(!hosts_mux);
    if(rotate)link_serial++;
    return encrypted;
}
#include "../components/ble/ble_advertising.inc"
static int esp_ble_gap_start_advertising(esp_ble_adv_params_t *params){
    assert(!hosts_mux);
    last_params=*params;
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
    assert(dd_host_open(peer.id));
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

    // Peers have the same visible suffix, but distinct full addresses.
    assert(dd_host_rename(a,1) && dd_host_rename(b,3));
    assert(!dd_host_rename(c,2) && !dd_host_rename(a,255));
    assert(!dd_host_rename(a,3) && names[0]==1 && names[1]==3);
    fail=true;
    assert(!dd_host_rename(a,2) && peers.names[0]==1);
    fail=false;
    assert(peers.connected && same_host(peers.active,b));
    assert(dd_host_power(false) && off && !advertising && !peers.connected);
    assert(!dd_host_wait(&a) && !dd_host_wait(NULL) && !dd_host_accept(b.id));
    bond_count=2;
    memset(&peers,0,sizeof peers);
    assert(read_bonds()==ESP_OK && peers.mode==DD_OFF && peers.count==2);
    assert(peers.names[0]==1 && peers.names[1]==3);
    dd_hosts reordered=peers;
    host_removed(&reordered,a);
    assert(reordered.names[0]==3 && reordered.names[1]==0);
    host_connected(&reordered,c);
    assert(reordered.names[1]==0);
    assert(dd_host_rename(b,0) && !names[1] && !peers.names[1]);
    assert(dd_host_rename(a,3) && names[0]==3);
    puts("PASS durable names, duplicate guard, identical suffixes, reordering, reset and write errors");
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
    assert(dd_host_open(a.id));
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
    dd_host_cancel();
    bonds[0].bond_key=(mock_identity){ESP_BLE_ID_KEY_MASK,{BLE_ADDR_TYPE_PUBLIC,{1}}};
    now_ms=UINT32_MAX-200;
    assert(dd_host_wait(&a));
    assert(adv_directed && last_params.adv_type==ADV_TYPE_DIRECT_IND_LOW);
    assert(!memcmp(last_params.peer_addr,a.id,6));
    now_ms+=5000;
    host_watchdog(NULL);
    assert(!adv_directed && advertising && !last_params.adv_type);
    assert(!dd_host_open(b.id));
    assert(linking && rejecting && !dd_host_accept(b.id));
    host_watchdog(NULL);
    assert(stopping);
    vTaskDelay(20);
    assert(!linking && advertising && !dd_host_accept(b.id));
    connect_peer(a);
    assert(dd_host_wait(&b) && !adv_directed && advertising);
    dd_host_cancel();
    bonds[0].bond_key.pid_key.addr_type=BLE_ADDR_TYPE_RANDOM;
    assert(stable_type(&a)<0);
    bonds[0].bond_key.pid_key.addr_type=BLE_ADDR_TYPE_PUBLIC;
    bonds[0].bond_key.pid_key.static_addr[0]=9;
    assert(stable_type(&a)<0);
    puts("PASS targeted advertisement, private peer fallback and rejected link recovery");
    assert(dd_host_wait(&b) && dd_host_open(b.id));
    check_saved_link();
    assert(!sec_conn && !peers.connected);
    rotate=encrypted=true;
    check_saved_link();
    assert(!sec_conn && !peers.connected);
    rotate=false;
    host_watchdog(NULL);
    assert(sec_conn && peers.connected && same_host(peers.active,b));
    assert(dd_host_wait(NULL));
    sec_conn=false;
    assert(!dd_host_open(b.id));
    check_saved_link();
    assert(!sec_conn && !peers.connected);
    assert(dd_host_open(c.id));
    check_saved_link();
    assert(!sec_conn && !peers.connected && peers.count==2);
    puts("PASS encrypted saved reconnect, link change, unencrypted, rejected and unpaired guards");
}
