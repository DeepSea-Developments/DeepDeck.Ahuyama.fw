#include "esp_random.h"
#include "esp_timer.h"
#include "hal_ble.h"
#include "ble_hosts.h"
static portMUX_TYPE control_mux=portMUX_INITIALIZER_UNLOCKED;
static unsigned pair_pin, tries, last_input;
static uint32_t tested_inputs;
static int64_t pin_until, test_until;
static uint16_t wave_events[8];
static unsigned wave_count;
void dd_wave_log(unsigned event)
{
    portENTER_CRITICAL(&control_mux);
    if(esp_timer_get_time()<test_until){
        if(wave_count==8){
            memmove(wave_events,wave_events+1,7*sizeof *wave_events);
            wave_count--;
        }
        wave_events[wave_count++]=event;
    }
    portEXIT_CRITICAL(&control_mux);
}
#include "browser_trust.inc"

void dd_pair_start(void)
{
    unsigned pin=100000+esp_random()%900000;
    portENTER_CRITICAL(&control_mux);
    pair_pin=pin;
    tries=5;
    pin_until=esp_timer_get_time()+120000000LL;
    if (test_until) dd_request_release();
    test_until=0;
    portEXIT_CRITICAL(&control_mux);
}
unsigned dd_pair_code(void)
{
    portENTER_CRITICAL(&control_mux);
    unsigned pin=(tries && esp_timer_get_time()<pin_until)?pair_pin:0;
    portEXIT_CRITICAL(&control_mux);
    return pin;
}
void dd_test_begin(bool active)
{
    portENTER_CRITICAL(&control_mux);
    last_input=0;
    tested_inputs=0;
    wave_count=0;
    test_until=active?esp_timer_get_time()+60000000LL:0;
    dd_request_release();
    portEXIT_CRITICAL(&control_mux);
    screensaver_wake();
}
bool dd_input_test(unsigned id)
{
    portENTER_CRITICAL(&control_mux);
    int64_t now=esp_timer_get_time();
    if (test_until && now >= test_until) {
        test_until = 0;
        dd_request_release();
    }
    bool capture=now<test_until;
    if(capture && id && id<=32){
        last_input=((last_input&~63U)+64U)|id;
        tested_inputs|=UINT32_C(1)<<(id-1);
    }
    portEXIT_CRITICAL(&control_mux);
    return capture;
}
bool dd_testing(void){return dd_input_test(0);}
unsigned dd_test_event(void){return dd_testing()?last_input:0;}

static void display_health(cJSON *o);
static esp_err_t health_api(httpd_req_t *req)
{
    int access=browser_access(req);
    bool allowed=access>=0;
    cJSON *o=cJSON_CreateObject();
    cJSON_AddStringToObject(o,"version",FIRMWARE_VERSION);
    cJSON_AddBoolToObject(o,"unlocked",allowed);
    cJSON_AddBoolToObject(o,"trusted",access>=0 && access<TRUST_LIMIT);
    cJSON_AddBoolToObject(o,"loginRequired",true);
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    if(!allowed)return respond_json(req,o);
    display_health(o);
    cJSON_AddBoolToObject(o,"energySettings",true);
    cJSON_AddBoolToObject(o,"oledOnline",oled_online());
    cJSON_AddBoolToObject(o,"gestureOnline",gesture_online());
    cJSON_AddBoolToObject(o,"gestureBlocked",gesture_blocked());
    dd_wave_options options;
    profile_waves(&options);
    cJSON *gestures=cJSON_AddObjectToObject(o,"gestures");
    cJSON_AddBoolToObject(gestures,"compound",options.compound);
    cJSON_AddBoolToObject(gestures,"feedback",options.feedback);
    cJSON_AddNumberToObject(gestures,"sensitivity",options.sensitivity);
    cJSON_AddNumberToObject(gestures,"window",options.window);
    cJSON_AddNumberToObject(gestures,"cooldown",options.cooldown);
    dd_hosts roster;
    dd_hosts_read(&roster);
    cJSON_AddNumberToObject(o,"bondCount",roster.count);
    cJSON_AddBoolToObject(o,"bluetooth",halBLEIsConnected());
    cJSON_AddBoolToObject(o,"bluetoothEnabled",roster.mode!=DD_OFF);
    cJSON_AddStringToObject(o,"bluetoothState",
        roster.mode==DD_OFF?"off":roster.mode==DD_PAUSED?"idle":
        roster.mode==DD_PAIR?"pairing":roster.mode==DD_SWITCH?"switching":
        roster.mode==DD_WAITING?"waiting":roster.connected?"connected":"available");
    cJSON_AddBoolToObject(o,"hotspot",wifi_ap_mode);
    cJSON_AddBoolToObject(o,"wifiSetupMenu",true);
    cJSON_AddBoolToObject(o,"wifiNetworks",true);
    cJSON_AddBoolToObject(o,"mouseV2",true);
    cJSON_AddBoolToObject(o,"behaviors",true);
    cJSON_AddBoolToObject(o,"lightingShortcuts",rgb_shortcuts_available());
    cJSON_AddNumberToObject(o,"programEvent",dd_playback_event());
    esp_netif_t *net=esp_netif_get_handle_from_ifkey(wifi_ap_mode?"WIFI_AP_DEF":"WIFI_STA_DEF");
    esp_netif_ip_info_t ip;
    if(net && esp_netif_get_ip_info(net,&ip)==ESP_OK) {
        char address[16];
        snprintf(address,sizeof address,IPSTR,IP2STR(&ip.ip));
        cJSON_AddStringToObject(o,"ip",address);
    }
    wifi_ap_record_t ap;
    if(!wifi_ap_mode && esp_wifi_sta_get_ap_info(&ap)==ESP_OK) {
        ap.ssid[sizeof(ap.ssid)-1]=0;
        cJSON_AddStringToObject(o,"network",(const char *)ap.ssid);
        cJSON_AddNumberToObject(o,"rssi",ap.rssi);
        cJSON_AddNumberToObject(o,"channel",ap.primary);
    }
    cJSON_AddNumberToObject(o,"uptime",esp_timer_get_time()/1000000);
    cJSON_AddNumberToObject(o,"freeHeap",esp_get_free_heap_size());
    cJSON_AddNumberToObject(o,"lowHeap",esp_get_minimum_free_heap_size());
    cJSON_AddNumberToObject(o,"largest",heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    cJSON_AddNumberToObject(o,"reset",esp_reset_reason());
    cJSON_AddNumberToObject(o,"revision",profile_revision());
    cJSON_AddNumberToObject(o,"errors",profile_failures());
    cJSON_AddBoolToObject(o,"recovery",profile_recovered());
    cJSON_AddNumberToObject(o,"layer",current_layout);
    cJSON_AddNumberToObject(o,"layers",nvs_get_layer_lst().size);
    cJSON_AddNumberToObject(o,"macros",nvs_get_macros_lst().size);
    cJSON_AddNumberToObject(o,"profileBytes",sizeof(dd_profile));
    // Sample in one critical section. The mask keeps fast events between polls.
    portENTER_CRITICAL(&control_mux);
    int64_t remaining=test_until-esp_timer_get_time();
    uint32_t event=last_input, seen=tested_inputs;
    uint16_t events[8];
    unsigned count=wave_count;
    memcpy(events,wave_events,count*sizeof *events);
    portEXIT_CRITICAL(&control_mux);
    if(remaining>0){
        cJSON *list=cJSON_AddArrayToObject(o,"waves");
        for(unsigned i=0;i<count;i++)cJSON_AddItemToArray(list,cJSON_CreateNumber(events[i]));
    }
    cJSON_AddBoolToObject(o,"testing",remaining>0);
    cJSON_AddNumberToObject(o,"event",remaining>0?event:0);
    cJSON_AddNumberToObject(o,"seen",remaining>0?seen:0);
    cJSON_AddNumberToObject(o,"testSeconds",remaining>0?(remaining+999999)/1000000:0);
    return respond_json(req,o);
}
static esp_err_t gesture_api(httpd_req_t *req)
{
    cJSON *obj=read_object(req,192);
    cJSON *mode=cJSON_GetObjectItemCaseSensitive(obj,"compound");
    cJSON *sensitivity=cJSON_GetObjectItemCaseSensitive(obj,"sensitivity");
    cJSON *window=cJSON_GetObjectItemCaseSensitive(obj,"window");
    cJSON *cooldown=cJSON_GetObjectItemCaseSensitive(obj,"cooldown");
    cJSON *feedback=cJSON_GetObjectItemCaseSensitive(obj,"feedback");
    if(!cJSON_IsBool(mode) || !cJSON_IsBool(feedback) || !in_range(sensitivity,0,2) ||
       !in_range(window,300,2000) || !in_range(cooldown,100,1500) ||
       window->valueint%100 || cooldown->valueint%100){
        cJSON_Delete(obj);
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Check gesture settings");
    }
    dd_wave_options v={cJSON_IsTrue(mode),cJSON_IsTrue(feedback),sensitivity->valueint,
                       window->valueint,cooldown->valueint};
    cJSON_Delete(obj);
    dd_profile *p=profile_copy();
    if(!p)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
    uint32_t value=dd_wave_pack(v);
    esp_err_t result=ESP_OK;
    if(p->gestures!=value){
        p->gestures=value;
        result=profile_write(req,p);
    }
    free(p);
    if(result==ESP_ERR_INVALID_STATE)return revision_conflict(req);
    if(result!=ESP_OK)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Save failed");
    return health_api(req);
}
static esp_err_t apply_result(httpd_req_t *req,esp_err_t e,const char *uuid)
{
    if(e==ESP_ERR_INVALID_STATE)return revision_conflict(req);
    if(e==ESP_ERR_INVALID_ARG || e==ESP_ERR_NOT_FOUND)
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid mapping, missing undo or no active layer");
    if(e!=ESP_OK)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Profile not saved. Reload and check storage.");
    oled_contrast_preview(0);
    keyboard_config();
    if(layer_recieve_q)xQueueSend(layer_recieve_q,&current_layout,0);
    rgb_mode_t mode;
    bool enabled;
    uint8_t threshold;
    uint16_t timeout;
    nvs_load_led_mode(&mode);
    nvs_load_proximity_wake(&enabled,&threshold);
    nvs_load_screensaver_secs(&timeout);
    proximity_wake_set(enabled,threshold);
    screensaver_set_timeout_sec(timeout);
    bool applied=rgb_sync_profile(&mode);
    cJSON *o=cJSON_CreateObject();
    cJSON_AddBoolToObject(o,"saved",true);
    cJSON_AddBoolToObject(o,"lightingQueued",applied);
    if(uuid)cJSON_AddStringToObject(o,"uuid",uuid);
    return respond_json(req,o);
}
static esp_err_t profile_api(httpd_req_t *req)
{
    if(!approved(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Unlock editing on the deck");
    if(!strcmp(req->uri,"/api/lock")){
        return sign_out(req);
    }
    if(!strcmp(req->uri,"/api/test")){
        cJSON *obj=read_object(req,64);
        bool start=cJSON_IsTrue(cJSON_GetObjectItem(obj,"start"));
        cJSON_Delete(obj);
        dd_test_begin(start);
        return health_api(req);
    }
    if(!strcmp(req->uri,"/api/undo")){
        uint32_t revision=profile_revision();
        if(!matches_revision(req,revision))return revision_conflict(req);
        return apply_result(req,profile_undo_at(revision),NULL);
    }
    if(req->method==HTTP_GET){
        httpd_resp_set_type(req,"application/octet-stream");
        httpd_resp_set_hdr(req,"Cache-Control","no-store");
        httpd_resp_set_hdr(req,"Content-Disposition","attachment; filename=DeepDeck-v4.ddp");
        char chunk[1024];
        uint32_t generation=profile_revision();
        for(size_t off=0;off<sizeof(dd_profile);off+=sizeof chunk){
            size_t n=sizeof(dd_profile)-off;
            if(n>sizeof chunk)n=sizeof chunk;
            if(!profile_slice(generation,off,chunk,n) ||
               httpd_resp_send_chunk(req,chunk,n)!=ESP_OK)return ESP_FAIL;
        }
        return httpd_resp_send_chunk(req,NULL,0);
    }
    dd_profile *p=profile_copy();
    if(!p)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
    if(!strcmp(req->uri,"/api/layers/restore")){
        cJSON *obj=read_object(req,64);
        bool confirm=cJSON_IsTrue(cJSON_GetObjectItem(obj,"confirm"));
        cJSON_Delete(obj);
        if(!confirm)goto invalid;
        profile_defaults(p);
    }else{
        if(req->content_len!=sizeof *p && req->content_len!=DD_V3_BYTES && req->content_len!=DD_V2_BYTES && req->content_len!=DD_V1_BYTES)goto invalid;
        uint32_t revision=p->generation;
        size_t n=0;
        while(n<req->content_len){
            int got=httpd_req_recv(req,(char *)p+n,req->content_len-n);
            if(got<=0)goto invalid;
            n+=got;
        }
        if(!dd_decode(p,n))goto invalid;
        if(req->method==HTTP_POST){
            cJSON *o=cJSON_CreateObject();
            cJSON_AddNumberToObject(o,"version",n==DD_V1_BYTES?1:n==DD_V2_BYTES?2:n==DD_V3_BYTES?3:4);
            cJSON_AddNumberToObject(o,"revision",p->generation);
            cJSON_AddNumberToObject(o,"layers",p->count);
            cJSON_AddNumberToObject(o,"macros",p->macros);
            cJSON_AddNumberToObject(o,"brightness",p->led.brightness);
            cJSON *names=cJSON_AddArrayToObject(o,"names");
            for(int i=0;i<p->count;i++)cJSON_AddItemToArray(names,cJSON_CreateString(p->layer[i].name));
            free(p);
            return respond_json(req,o);
        }
        p->generation=revision;
    }
    esp_err_t e=profile_write(req,p);
    free(p);return apply_result(req,e,NULL);
invalid:
    free(p);return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid backup or missing confirmation");
}
