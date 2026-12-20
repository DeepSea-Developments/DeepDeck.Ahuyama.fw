// No flash or Bluetooth operations inside the cross-core state lock.
#include "ble_hosts.h"
#include "esp_timer.h"
static portMUX_TYPE hosts_mux=portMUX_INITIALIZER_UNLOCKED;
static dd_hosts peers;
static esp_err_t start_if_enabled(void);

// Remember an explicit last-host removal across power cycles. A factory
// deck without a saved host still permits its first connection.
static esp_err_t remember_forget(void){
    nvs_handle_t h;
    esp_err_t e=nvs_open("config_c",NVS_READWRITE,&h);
    if(e!=ESP_OK)return e;
    e=nvs_set_u8(h,"bt_unpaired",1);
    if(e==ESP_OK)e=nvs_commit(h);
    nvs_close(h);
    return e;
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
    if(!count){
        nvs_handle_t h;
        if(nvs_open("config_c",NVS_READONLY,&h)==ESP_OK){
            uint8_t unpaired=0;
            if(nvs_get_u8(h,"bt_unpaired",&unpaired)==ESP_OK && unpaired)host_pause(&peers);
            nvs_close(h);
        }
        return ESP_OK;
    }
    esp_ble_bond_dev_t *list=calloc(count,sizeof *list);
    if(!list)return ESP_ERR_NO_MEM;
    esp_err_t result=esp_ble_get_bond_device_list(&count,list);
    if(result==ESP_OK){
        for(int i=0;i<count;i++)peers.hosts[i]=to_peer(list[i].bd_addr);
        peers.count=count;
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
bool dd_host_accept(const uint8_t *addr){
    portENTER_CRITICAL(&hosts_mux);
    bool accept=host_allowed(&peers,to_peer(addr),host_now());
    portEXIT_CRITICAL(&hosts_mux);
    return accept;
}
static bool host_disconnect(void){
    dd_hosts state;
    dd_hosts_read(&state);
    if(!state.connected)return true;
    dd_request_release();
    vTaskDelay(pdMS_TO_TICKS(60)); // let the host consume neutral reports
    return esp_ble_gap_disconnect(state.active.id)==ESP_OK;
}
bool dd_host_pause(void){
    portENTER_CRITICAL(&hosts_mux);
    host_pause(&peers);
    bool connected=peers.connected;
    portEXIT_CRITICAL(&hosts_mux);
    if(!connected){
        esp_ble_gap_stop_advertising();
        return true;
    }
    if(host_disconnect()){
        for(int i=0;i<50;i++){
            vTaskDelay(pdMS_TO_TICKS(20));
            dd_hosts s;dd_hosts_read(&s);
            if(!s.connected)return true;
        }
    }
    portENTER_CRITICAL(&hosts_mux);
    peers.mode=DD_AUTO;
    peers.resume_paused=false;
    portEXIT_CRITICAL(&hosts_mux);
    return false;
}
void disconnect_ble(void){dd_host_pause();}
void dd_host_cancel(void){
    portENTER_CRITICAL(&hosts_mux);
    host_cancel(&peers);
    bool paused=peers.mode==DD_PAUSED;
    portEXIT_CRITICAL(&hosts_mux);
    if(paused)esp_ble_gap_stop_advertising();
}
bool dd_host_wait(const dd_peer *target){
    portENTER_CRITICAL(&hosts_mux);
    bool restart=peers.mode==DD_PAUSED && !peers.connected;
    bool accepted=host_wait(&peers,target,host_now());
    portEXIT_CRITICAL(&hosts_mux);
    if(!accepted)return false;
    if(restart ? start_if_enabled()==ESP_OK : host_disconnect())return true;
    dd_host_cancel();
    return false;
}
bool dd_host_remove(dd_peer peer){
    dd_hosts state;
    dd_hosts_read(&state);
    if(host_index(&state,peer)<0)return false;
    // Wait for link teardown before deleting keys. Otherwise the host can
    // initiate encryption again between the disconnect and removal events.
    if(state.count==1 && remember_forget()!=ESP_OK)return false;
    if((state.count==1 || !state.connected || same_host(state.active,peer)) &&
       !dd_host_pause())return false;
    return esp_ble_remove_bond_device(peer.id)==ESP_OK;
}
