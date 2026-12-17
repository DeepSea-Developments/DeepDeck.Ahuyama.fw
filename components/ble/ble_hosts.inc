// No flash or Bluetooth operations inside the cross-core state lock.
#include "ble_hosts.h"
#include "esp_timer.h"
static portMUX_TYPE hosts_mux=portMUX_INITIALIZER_UNLOCKED;
static dd_hosts peers;
static uint32_t host_now(void){return (uint32_t)(esp_timer_get_time()/1000);}
static dd_peer to_peer(const uint8_t *addr){
    dd_peer p;
    memcpy(p.id,addr,sizeof p.id);
    return p;
}
static esp_err_t read_bonds(void){
    int count=esp_ble_get_bond_device_num();
    if(count<0 || count>DD_HOSTS)return ESP_ERR_INVALID_SIZE;
    if(!count)return ESP_OK;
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
void disconnect_ble(void){host_disconnect();}
void dd_host_cancel(void){
    portENTER_CRITICAL(&hosts_mux);
    peers.mode=DD_AUTO;
    portEXIT_CRITICAL(&hosts_mux);
}
bool dd_host_wait(const dd_peer *target){
    portENTER_CRITICAL(&hosts_mux);
    bool accepted=host_wait(&peers,target,host_now());
    portEXIT_CRITICAL(&hosts_mux);
    if(!accepted)return false;
    if(host_disconnect())return true;
    dd_host_cancel();
    return false;
}
bool dd_host_remove(dd_peer peer){
    dd_hosts state;
    dd_hosts_read(&state);
    if(host_index(&state,peer)<0)return false;
    if(state.connected && same_host(state.active,peer)){
        dd_request_release();
        vTaskDelay(pdMS_TO_TICKS(60));
    }
    return esp_ble_remove_bond_device(peer.id)==ESP_OK;
}
