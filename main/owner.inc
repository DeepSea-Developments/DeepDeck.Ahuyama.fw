#include "esp_random.h"
#include "esp_timer.h"
#include "hal_ble.h"
static portMUX_TYPE control_mux=portMUX_INITIALIZER_UNLOCKED;
static unsigned pair_pin, tries, last_input;
static int64_t pin_until, edit_until, test_until;
static char session[48];

void dd_pair_start(void)
{
    unsigned pin=100000+esp_random()%900000;
    portENTER_CRITICAL(&control_mux);
    pair_pin=pin;
    tries=5;
    pin_until=esp_timer_get_time()+120000000LL;
    edit_until=test_until=0;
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
    test_until=active?esp_timer_get_time()+60000000LL:0;
    portEXIT_CRITICAL(&control_mux);
    dd_request_release();
    screensaver_wake();
}
bool dd_input_test(unsigned id)
{
    portENTER_CRITICAL(&control_mux);
    int64_t now=esp_timer_get_time();
    bool capture=now<test_until && now<edit_until;
    if(capture && id && id<=32)last_input=((last_input&~63U)+64U)|id;
    portEXIT_CRITICAL(&control_mux);
    return capture;
}
bool dd_testing(void){return dd_input_test(0);}
unsigned dd_test_event(void){return dd_testing()?last_input:0;}

static bool approved(httpd_req_t *req)
{
    char cookies[384];
    if(httpd_req_get_hdr_value_str(req,"Cookie",cookies,sizeof cookies)!=ESP_OK)return false;
    portENTER_CRITICAL(&control_mux);
    bool valid=esp_timer_get_time()<edit_until;
    portEXIT_CRITICAL(&control_mux);
    if(!valid || !session[0])return false;
    char *save=NULL;
    for(char *t=strtok_r(cookies,"; ",&save);t;t=strtok_r(NULL,"; ",&save))
        if(!strcmp(t,session))return true;
    return false;
}
static esp_err_t pair_api(httpd_req_t *req)
{
    cJSON *obj=read_object(req,64);
    cJSON *code=cJSON_GetObjectItem(obj,"code");
    int value=in_range(code,100000,999999)?code->valueint:0;
    cJSON_Delete(obj);
    portENTER_CRITICAL(&control_mux);
    bool ok=tries && esp_timer_get_time()<pin_until && value==(int)pair_pin && value;
    if(tries)tries--;
    if(ok){tries=0;pin_until=0;edit_until=esp_timer_get_time()+900000000LL;}
    portEXIT_CRITICAL(&control_mux);
    if(!ok)return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use Edit code on the deck");
    snprintf(session,sizeof session,"dd=%08lx%08lx%08lx%08lx",(unsigned long)esp_random(),
        (unsigned long)esp_random(),(unsigned long)esp_random(),(unsigned long)esp_random());
    char cookie[120];
    snprintf(cookie,sizeof cookie,"%s; HttpOnly; SameSite=Strict; Path=/api; Max-Age=900",session);
    httpd_resp_set_hdr(req,"Set-Cookie",cookie);
    httpd_resp_set_type(req,"application/json");
    return httpd_resp_sendstr(req,"{\"unlocked\":true}");
}
static esp_err_t health_api(httpd_req_t *req)
{
    bool allowed=approved(req);
    cJSON *o=cJSON_CreateObject();
    cJSON_AddStringToObject(o,"version",FIRMWARE_VERSION);
    cJSON_AddBoolToObject(o,"unlocked",allowed);
    cJSON_AddBoolToObject(o,"bluetooth",halBLEIsConnected());
    cJSON_AddBoolToObject(o,"hotspot",wifi_ap_mode);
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
    cJSON_AddBoolToObject(o,"testing",allowed && dd_testing());
    cJSON_AddNumberToObject(o,"event",allowed?dd_test_event():0);
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return respond_json(req,o);
}
static esp_err_t apply_result(httpd_req_t *req,esp_err_t e,const char *uuid)
{
    if(e==ESP_ERR_INVALID_ARG || e==ESP_ERR_NOT_FOUND)
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid mapping, missing undo or no active layer");
    if(e!=ESP_OK)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Profile not saved. Reload and check storage.");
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
    bool applied=keyled_q && xQueueOverwrite(keyled_q,&mode);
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
        session[0]=0;dd_test_begin(false);
        return health_api(req);
    }
    if(!strcmp(req->uri,"/api/test")){
        cJSON *obj=read_object(req,64);
        bool start=cJSON_IsTrue(cJSON_GetObjectItem(obj,"start"));
        cJSON_Delete(obj);
        dd_test_begin(start);
        return health_api(req);
    }
    if(!strcmp(req->uri,"/api/undo"))return apply_result(req,profile_undo(),NULL);
    dd_profile *p=profile_copy();
    if(!p)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
    if(req->method==HTTP_GET){
        httpd_resp_set_type(req,"application/octet-stream");
        httpd_resp_set_hdr(req,"Cache-Control","no-store");
        httpd_resp_set_hdr(req,"Content-Disposition","attachment; filename=DeepDeck-v1.ddp");
        esp_err_t e=httpd_resp_send(req,(const char *)p,sizeof *p); free(p); return e;
    }
    if(!strcmp(req->uri,"/api/layers/restore")){
        cJSON *obj=read_object(req,64);
        bool confirm=cJSON_IsTrue(cJSON_GetObjectItem(obj,"confirm"));
        cJSON_Delete(obj);
        if(!confirm)goto invalid;
        profile_defaults(p);
    }else{
        if(req->content_len!=sizeof *p)goto invalid;
        uint32_t revision=p->generation;
        size_t n=0;
        while(n<sizeof *p){
            int got=httpd_req_recv(req,(char *)p+n,sizeof(*p)-n);
            if(got<=0)goto invalid;
            n+=got;
        }
        if(!dd_valid(p))goto invalid;
        if(req->method==HTTP_POST){
            cJSON *o=cJSON_CreateObject();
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
    esp_err_t e=profile_commit(p);
    free(p);return apply_result(req,e,NULL);
invalid:
    free(p);return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid backup or missing confirmation");
}
