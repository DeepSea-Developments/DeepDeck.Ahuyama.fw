// Called from the menu, GAP callbacks and ESP timer task. Do not call
// controller functions under the spinlock or wait inside callbacks.
typedef enum {ADV_IDLE,ADV_STARTING,ADV_RUNNING,ADV_STOPPING} dd_adv_state;
static dd_adv_state adv_state;
static bool adv_ready,adv_directed;
static dd_peer adv_peer;

static esp_err_t start_if_enabled(void){
    portENTER_CRITICAL(&hosts_mux);
    uint32_t now=host_now();
    host_expire(&peers,now);
    bool want=host_listening(&peers);
    bool direct=peers.mode==DD_SWITCH && directed_type>=0 &&
        (int32_t)(directed_until-now)>0;
    bool different=direct!=adv_directed || (direct && !same_host(adv_peer,peers.target));
    bool start=want && adv_state==ADV_IDLE;
    bool stop=adv_state==ADV_RUNNING && (!want || different);
    if(!adv_ready || linking || peers.connected || (!start && !stop)){
        portEXIT_CRITICAL(&hosts_mux);
        return ESP_OK;
    }
    dd_adv_state pending=start?ADV_STARTING:ADV_STOPPING;
    adv_state=pending;
    esp_ble_adv_params_t params=hidd_adv_params;
    if(start){
        adv_directed=direct;
        adv_peer=peers.target;
        if(direct){
            params.adv_type=ADV_TYPE_DIRECT_IND_LOW;
            params.peer_addr_type=directed_type;
            memcpy(params.peer_addr,adv_peer.id,6);
        }
    }
    portEXIT_CRITICAL(&hosts_mux);
    esp_err_t result=start ? esp_ble_gap_start_advertising(&params)
                           : esp_ble_gap_stop_advertising();
    if(result!=ESP_OK){
        portENTER_CRITICAL(&hosts_mux);
        if(adv_state==pending){
            adv_state=start?ADV_IDLE:ADV_RUNNING;
            if(start && direct)directed_type=-1;
        }
        portEXIT_CRITICAL(&hosts_mux);
    }
    return result;
}

static void adv_complete(dd_adv_state pending,bool success){
    portENTER_CRITICAL(&hosts_mux);
    if(adv_state==pending){
        adv_state=((pending==ADV_STARTING)==success)?ADV_RUNNING:ADV_IDLE;
        if(!success && pending==ADV_STARTING && adv_directed)directed_type=-1;
    }
    portEXIT_CRITICAL(&hosts_mux);
    // Retry failures on the timer, never in a tight GAP callback loop.
    if(success)start_if_enabled();
}

// A central can finish encryption before GATT reports its connection.
// Confirm the current link directly, never reuse a past auth event.
// Only existing bonds qualify. First pairing always needs GAP success.
static void check_saved_link(void){
    portENTER_CRITICAL(&hosts_mux);
    dd_peer peer=link_peer;
    uint32_t serial=link_serial;
    bool check=linking && !peers.connected && !rejecting &&
        host_index(&peers,peer)>=0 && host_allowed(&peers,peer,host_now());
    portEXIT_CRITICAL(&hosts_mux);
    if(!check || !dd_bond_encrypted(peer.id))return;
    portENTER_CRITICAL(&hosts_mux);
    if(linking && link_serial==serial && !rejecting && !peers.connected &&
       host_index(&peers,peer)>=0 && host_allowed(&peers,peer,host_now())){
        dd_request_release();
        host_connected(&peers,peer);
        sec_conn=true;
    }
    portEXIT_CRITICAL(&hosts_mux);
}

static void host_watchdog(void *unused){
    check_saved_link();
    portENTER_CRITICAL(&hosts_mux);
    uint32_t now=host_now();
    host_expire(&peers,now);
    dd_peer peer=link_peer;
    // A peer may open a link and never finish authentication, blocking
    // all later reconnects. Leave a full pairing window for new devices.
    bool stalled=linking && !peers.connected &&
        (rejecting || !host_allowed(&peers,peer,now) ||
         now-link_started >= (host_index(&peers,peer)<0?45000u:12000u));
    portEXIT_CRITICAL(&hosts_mux);
    if(stalled)esp_ble_gap_disconnect(peer.id);
    else start_if_enabled();
}
