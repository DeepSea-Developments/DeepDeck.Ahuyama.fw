// Called from the menu, GAP callbacks and ESP timer task. Do not call
// controller functions under the spinlock or wait inside callbacks.
typedef enum {ADV_IDLE,ADV_STARTING,ADV_RUNNING,ADV_STOPPING} dd_adv_state;
static dd_adv_state adv_state;
static bool adv_ready;

static esp_err_t start_if_enabled(void){
    portENTER_CRITICAL(&hosts_mux);
    host_expire(&peers,host_now());
    bool want=host_listening(&peers);
    bool change=adv_ready && !linking && !peers.connected &&
        (want ? adv_state==ADV_IDLE : adv_state==ADV_RUNNING);
    dd_adv_state pending=want?ADV_STARTING:ADV_STOPPING;
    if(change)adv_state=pending;
    portEXIT_CRITICAL(&hosts_mux);
    if(!change)return ESP_OK;
    esp_err_t result=want ? esp_ble_gap_start_advertising(&hidd_adv_params)
                          : esp_ble_gap_stop_advertising();
    if(result!=ESP_OK){
        portENTER_CRITICAL(&hosts_mux);
        if(adv_state==pending)adv_state=want?ADV_IDLE:ADV_RUNNING;
        portEXIT_CRITICAL(&hosts_mux);
    }
    return result;
}

static void adv_complete(dd_adv_state pending,bool success){
    portENTER_CRITICAL(&hosts_mux);
    if(adv_state==pending)
        adv_state=((pending==ADV_STARTING)==success)?ADV_RUNNING:ADV_IDLE;
    portEXIT_CRITICAL(&hosts_mux);
    // Retry failures on the timer, never in a tight GAP callback loop.
    if(success)start_if_enabled();
}

static void host_watchdog(void *unused){
    portENTER_CRITICAL(&hosts_mux);
    uint32_t now=host_now();
    host_expire(&peers,now);
    dd_peer peer=link_peer;
    // A peer may open a link and never finish authentication, blocking
    // all later reconnects. Leave a full pairing window for new devices.
    bool stalled=linking && !peers.connected &&
        (!host_allowed(&peers,peer,now) ||
         now-link_started >= (host_index(&peers,peer)<0?45000u:12000u));
    portEXIT_CRITICAL(&hosts_mux);
    if(stalled)esp_ble_gap_disconnect(peer.id);
    else start_if_enabled();
}
