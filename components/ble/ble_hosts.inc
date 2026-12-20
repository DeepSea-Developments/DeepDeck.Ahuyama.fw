// No flash or Bluetooth operations inside the cross-core state lock.
#include "ble_hosts.h"
#include <stdio.h>
#include "esp_timer.h"
static portMUX_TYPE hosts_mux=portMUX_INITIALIZER_UNLOCKED;
static dd_hosts peers;
static esp_err_t start_if_enabled(void);
// A link can already occupy the controller while authentication is pending.
static bool linking;
static dd_peer link_peer;
static uint32_t link_started,link_serial;
extern bool dd_bond_encrypted(uint8_t addr[6]);
static bool rejecting;
static int directed_type=-1;
static uint32_t directed_until;

// Only direct an invitation to an address confirmed by the stack as
// the saved peer's stable identity. Never advertise a private peer's
// resolved address or guess its address type from the display suffix.
static int stable_type(const dd_peer *target){
    if(!target)return -1;
    int count=esp_ble_get_bond_device_num();
    if(count<=0 || count>DD_HOSTS)return -1;
    esp_ble_bond_dev_t *list=calloc(count,sizeof *list);
    if(!list)return -1;
    int type=-1;
    if(esp_ble_get_bond_device_list(&count,list)==ESP_OK){
        for(int i=0;i<count;i++){
            const esp_ble_pid_keys_t *id=&list[i].bond_key.pid_key;
            if(memcmp(list[i].bd_addr,target->id,6) ||
               !(list[i].bond_key.key_mask & ESP_BLE_ID_KEY_MASK) ||
               memcmp(id->static_addr,target->id,6))continue;
            if(id->addr_type==BLE_ADDR_TYPE_PUBLIC ||
               (id->addr_type==BLE_ADDR_TYPE_RANDOM && (target->id[0]&0xc0)==0xc0))
                type=id->addr_type;
            break;
        }
    }
    free(list);
    return type;
}

// Remember an explicit last-host removal across power cycles. A factory
// deck without a saved host still permits its first connection.
static esp_err_t store_flag(const char *key,uint8_t value){
    nvs_handle_t h;
    esp_err_t e=nvs_open("config_c",NVS_READWRITE,&h);
    if(e!=ESP_OK)return e;
    e=nvs_set_u8(h,key,value);
    if(e==ESP_OK)e=nvs_commit(h);
    nvs_close(h);
    return e;
}
const char *const dd_host_names[]={
    "Use ID","Phone","Tablet","PC","Laptop","Desktop","Mac","iPad",
    "Work","Home","TV","Console","Studio","Gaming","Phone 2","Tablet 2","PC 2","Laptop 2"
};
const unsigned dd_host_name_count=sizeof dd_host_names/sizeof *dd_host_names;
_Static_assert(sizeof dd_host_names/sizeof *dd_host_names<=30,"OLED name picker capacity");

// The display suffix is not unique. Key each name by all six bytes.
static void name_key(dd_peer peer,char key[16]){
    snprintf(key,16,"bn_%02X%02X%02X%02X%02X%02X",peer.id[0],peer.id[1],
             peer.id[2],peer.id[3],peer.id[4],peer.id[5]);
}
static esp_err_t save_name(dd_peer peer,uint8_t name){
    char key[16];
    name_key(peer,key);
    if(name)return store_flag(key,name);
    nvs_handle_t h;
    esp_err_t e=nvs_open("config_c",NVS_READWRITE,&h);
    if(e!=ESP_OK)return e;
    e=nvs_erase_key(h,key);
    if(e==ESP_OK)e=nvs_commit(h);
    else if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
    nvs_close(h);
    return e;
}
bool dd_host_rename(dd_peer peer,uint8_t name){
    dd_hosts s;
    dd_hosts_read(&s);
    int idx=host_index(&s,peer);
    if(idx<0 || !host_name_available(&s,peer,name))return false;
    if(s.names[idx]==name)return true;
    if(save_name(peer,name)!=ESP_OK)return false;
    portENTER_CRITICAL(&hosts_mux);
    idx=host_index(&peers,peer);
    if(idx>=0)peers.names[idx]=name;
    portEXIT_CRITICAL(&hosts_mux);
    if(idx<0 && name)save_name(peer,0);
    return idx>=0;
}
static uint32_t host_now(void){return (uint32_t)(esp_timer_get_time()/1000);}
static dd_peer to_peer(const uint8_t *addr){
    dd_peer p;
    memcpy(p.id,addr,sizeof p.id);
    return p;
}
static esp_err_t read_bonds(void){
    int count=esp_ble_get_bond_device_num();
    if(count<0 || count>DD_HOSTS)return ESP_ERR_INVALID_SIZE;
    nvs_handle_t h;
    if(nvs_open("config_c",NVS_READONLY,&h)==ESP_OK){
        uint8_t flag=0;
        if(nvs_get_u8(h,"bt_off",&flag)==ESP_OK && flag)peers.mode=DD_OFF;
        else if(!count && nvs_get_u8(h,"bt_unpaired",&flag)==ESP_OK && flag)host_pause(&peers);
        nvs_close(h);
    }
    if(!count)return ESP_OK;
    esp_ble_bond_dev_t *list=calloc(count,sizeof *list);
    if(!list)return ESP_ERR_NO_MEM;
    esp_err_t result=esp_ble_get_bond_device_list(&count,list);
    if(result==ESP_OK){
        for(int i=0;i<count;i++)peers.hosts[i]=to_peer(list[i].bd_addr);
        peers.count=count;
        if(nvs_open("config_c",NVS_READONLY,&h)==ESP_OK){
            for(int i=0;i<count;i++){
                char key[16];
                uint8_t name=0;
                name_key(peers.hosts[i],key);
                if(nvs_get_u8(h,key,&name)==ESP_OK &&
                   host_name_available(&peers,peers.hosts[i],name))peers.names[i]=name;
            }
            nvs_close(h);
        }
    }
    free(list);
    return result;
}
void dd_hosts_read(dd_hosts *out){
    portENTER_CRITICAL(&hosts_mux);
    host_expire(&peers,host_now());
    *out=peers;
    portEXIT_CRITICAL(&hosts_mux);
}
// Track even rejected GATT links until the disconnect event. A request
// to release the connection can race the stack's initial setup.
bool dd_host_open(const uint8_t *addr){
    portENTER_CRITICAL(&hosts_mux);
    link_peer=to_peer(addr);
    link_serial++;
    linking=true;
    link_started=host_now();
    rejecting=!host_allowed(&peers,link_peer,link_started);
    bool accept=!rejecting;
    portEXIT_CRITICAL(&hosts_mux);
    return accept;
}
bool dd_host_accept(const uint8_t *addr){
    portENTER_CRITICAL(&hosts_mux);
    bool accept=(!linking || !rejecting) && host_allowed(&peers,to_peer(addr),host_now());
    portEXIT_CRITICAL(&hosts_mux);
    return accept;
}
static bool host_disconnect(bool changing_host){
    portENTER_CRITICAL(&hosts_mux);
    // A target can answer between changing the policy and reading
    // the link. Leave a matching new connection alone.
    bool matched=changing_host && (peers.mode==DD_AUTO ||
        (!peers.connected && linking && host_allowed(&peers,link_peer,host_now())));
    bool connected=peers.connected,pending=linking;
    dd_peer remote=connected?peers.active:link_peer;
    portEXIT_CRITICAL(&hosts_mux);
    if(matched || (!connected && !pending))return true;
    if(connected){
        dd_request_release();
        vTaskDelay(pdMS_TO_TICKS(60)); // let the host consume neutral reports
    }
    esp_ble_gap_disconnect(remote.id);
    // The disconnect event, not queueing the request, confirms teardown.
    for(int i=0;i<50;i++){
        vTaskDelay(pdMS_TO_TICKS(20));
        portENTER_CRITICAL(&hosts_mux);
        bool done=(!peers.connected && !linking) ||
            (changing_host && peers.connected && peers.mode==DD_AUTO);
        portEXIT_CRITICAL(&hosts_mux);
        if(done)return true;
    }
    return false;
}
bool dd_host_pause(void){
    portENTER_CRITICAL(&hosts_mux);
    dd_host_mode old=peers.mode;
    host_pause(&peers);
    portEXIT_CRITICAL(&hosts_mux);
    if(host_disconnect(false)){
        start_if_enabled();
        return true;
    }
    portENTER_CRITICAL(&hosts_mux);
    peers.mode=old;
    portEXIT_CRITICAL(&hosts_mux);
    start_if_enabled();
    return false;
}
bool dd_host_power(bool enabled){
    dd_hosts old;
    dd_hosts_read(&old);
    if(enabled==(old.mode!=DD_OFF))return true;
    if(!enabled && !dd_host_pause())return false;
    bool saved=store_flag("bt_off",!enabled)==ESP_OK;
    portENTER_CRITICAL(&hosts_mux);
    // With no bonds, require an explicit Pair new after turning back on.
    peers.mode=!saved?old.mode:!enabled?DD_OFF:peers.count?DD_AUTO:DD_PAUSED;
    portEXIT_CRITICAL(&hosts_mux);
    start_if_enabled();
    return saved;
}
void disconnect_ble(void){dd_host_pause();}
void dd_host_cancel(void){
    portENTER_CRITICAL(&hosts_mux);
    host_cancel(&peers);
    portEXIT_CRITICAL(&hosts_mux);
    start_if_enabled();
}
bool dd_host_wait(const dd_peer *target){
    int type=stable_type(target);
    portENTER_CRITICAL(&hosts_mux);
    bool current=target && peers.connected && same_host(peers.active,*target);
    bool accepted=!current && host_wait(&peers,target,host_now());
    if(accepted){
        directed_type=type;
        directed_until=host_now()+5000u;
    }
    portEXIT_CRITICAL(&hosts_mux);
    if(current)return true;
    if(!accepted)return false;
    if(host_disconnect(true) && start_if_enabled()==ESP_OK)return true;
    dd_host_cancel();
    return false;
}
bool dd_host_remove(dd_peer peer){
    dd_hosts state;
    dd_hosts_read(&state);
    if(host_index(&state,peer)<0)return false;
    // Wait for link teardown before deleting keys. Otherwise the host can
    // initiate encryption again between the disconnect and removal events.
    if(state.count==1 && store_flag("bt_unpaired",1)!=ESP_OK)return false;
    if((state.count==1 || !state.connected || same_host(state.active,peer)) &&
       !dd_host_pause())return false;
    return esp_ble_remove_bond_device(peer.id)==ESP_OK;
}
