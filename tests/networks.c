// Host simulation of the production Wi-Fi worker. All SSIDs and keys are fake.
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "network_store.h"
#include "wifi_retry.h"
#include "portal.h"

#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NVS_NOT_FOUND -2
#define NVS_READONLY 0
#define NVS_READWRITE 1
typedef int nvs_handle_t, esp_err_t;
static dd_saved disk, staged;
static bool legacy=true, fail_commit;
static char saved_label[17];
static int nvs_open(const char *ns, int mode, int *h)
{
    assert(!strcmp(ns,"wifiCreds"));
    *h=1;
    staged=disk;
    return ESP_OK;
}
static int nvs_get_str(int h, const char *key, char *out, size_t *len)
{
    const char *s=!strcmp(key,"hostname") ? saved_label :
                  !legacy ? "" : !strcmp(key,"ssid") ? "First" : "samplekey";
    if (!*s || strlen(s)>=*len) return ESP_ERR_NVS_NOT_FOUND;
    strcpy(out,s);
    return ESP_OK;
}
static int nvs_set_str(int h, const char *key, const char *label)
{
    assert(!strcmp(key,"hostname"));
    strcpy(saved_label,label);
    return ESP_OK;
}
static int nvs_get_blob(int h, const char *key, dd_saved *out, size_t *len)
{
    if (!disk.version) return ESP_ERR_NVS_NOT_FOUND;
    *out=disk;
    return ESP_OK;
}
static int nvs_set_blob(int h, const char *key, const dd_saved *in, size_t len)
{
    assert(len==sizeof staged && !strcmp(key,"saved"));
    staged=*in;
    return ESP_OK;
}
static int nvs_commit(int h)
{
    if (fail_commit) return ESP_FAIL;
    disk=staged;
    return ESP_OK;
}
static int nvs_erase_key(int h, const char *key) { legacy=false; return ESP_OK; }
static void nvs_close(int h) {}

typedef int cJSON;
#define cJSON_AddStringToObject(o,k,v) assert(!strstr(v,"samplekey"))
#define cJSON_AddNumberToObject(...) ((void)0)
#define cJSON_AddBoolToObject(...) ((void)0)
#define cJSON_AddArrayToObject(...) NULL
#define cJSON_AddItemToArray(...) ((void)0)
#define cJSON_CreateObject() NULL

static int64_t clock_ms;
static bool wifi_ap_mode;
static unsigned changes, server=1;
static const char *association;
typedef int esp_netif_t, TickType_t;
typedef struct { unsigned addr; } esp_ip4_addr_t;
typedef struct { esp_ip4_addr_t ip; } esp_netif_ip_info_t;
typedef struct { uint8_t ssid[33]; int8_t rssi; } wifi_ap_record_t;
typedef struct { struct { struct {int authmode;} threshold;
                          int sae_pwe_h2e; char ssid[32], password[64]; } sta; } wifi_config_t;
typedef struct { const char *key, *value; } mdns_txt_item_t;
static char actual[65];
static int mdns_init(void) { return ESP_OK; }
static void mdns_free(void) { actual[0]=0; }
static int mdns_hostname_set(const char *host) { snprintf(actual,sizeof actual,"%s-2",host); return ESP_OK; }
static int mdns_hostname_get(char *out) { strcpy(out,actual); return ESP_OK; }
static int mdns_service_add(const char *instance, const char *service, const char *proto,
                            int port, mdns_txt_item_t *data, int count)
{
    assert(!strcmp(service,"_http") && !strcmp(proto,"_tcp") && port==80);
    assert(count==1 && !strcmp(data->key,"path") && !strcmp(data->value,"/"));
    return ESP_OK;
}
static int esp_wifi_scan_start(void *unused, bool wait) { return ESP_OK; }
static int esp_wifi_scan_get_ap_records(uint16_t *count, wifi_ap_record_t *records)
{
    const wifi_ap_record_t data[]={{"First",-45},{"First",-66},{"",-67},{"\xff",-68},{"Second",-70}};
    *count=sizeof data/sizeof data[0];
    memcpy(records,data,sizeof data);
    return ESP_OK;
}
#define esp_wifi_clear_ap_list() ((void)0)
#define vTaskDelay(ms) (clock_ms+=(ms))
#define pdMS_TO_TICKS(ms) (ms)
#define esp_timer_get_time() (clock_ms*1000)
#define MIN(x,y) ((x)<(y)?(x):(y))
#define IPSTR "%u"
#define IP2STR(p) ((p)->addr)
#define wifi_connected_oled(message) ((void)0)
#define serve_editor() ((void)0)
#include "networks.inc"

typedef enum { LINK_UP, LINK_DOWN, LEASE_READY, LEASE_LOST } link_event;
typedef struct { link_event type; esp_ip4_addr_t address; } link_status;
#define xQueueReset(q) ((void)0)
#define WIFI_AUTH_WPA_PSK 1
#define WPA3_SAE_PWE_BOTH 1
#define WIFI_MODE_STA 1
#define WIFI_IF_STA 1
#define esp_wifi_start() ESP_OK
#define esp_netif_set_hostname(s,label) ((void)0)
#define stop_radio() ((void)0)
#define esp_wifi_set_mode(m) ESP_OK
#define ESP_ERROR_CHECK(e) assert((e)==ESP_OK)
#define esp_wifi_disconnect() ((void)0)
static char connecting[32];
static unsigned started, received;
enum scenario { GOOD, MISSING, WRONG_KEY, NO_DHCP, STALE_IP, FALLBACK, OUTAGE };
static enum scenario scenario;
static int esp_wifi_set_config(int id, wifi_config_t *conf)
{
    assert(conf->sta.threshold.authmode==WIFI_AUTH_WPA_PSK);
    strcpy(connecting,conf->sta.ssid);
    return ESP_OK;
}
static int esp_wifi_connect(void)
{
    received=0;
    ++started;
    if (scenario==OUTAGE) {
        assert(started<=12);
        if (started>=2 && (started<9 || strcmp(connecting,"Second"))) return ESP_FAIL;
    }
    if (scenario==MISSING || (scenario==FALLBACK && !strcmp(connecting,"Second"))) return ESP_FAIL;
    association=scenario==STALE_IP ? "Other" : connecting;
    return ESP_OK;
}
static int esp_wifi_sta_get_ap_info(wifi_ap_record_t *ap)
{
    strcpy((char *)ap->ssid,association);
    return ESP_OK;
}
static int esp_netif_get_ip_info(esp_netif_t *station, esp_netif_ip_info_t *info)
{
    info->ip.addr=1;
    return ESP_OK;
}
static int xQueueReceive(unsigned queue, link_status *event, int wait)
{
    assert(++received<200);
    clock_ms+=wait;
    if (scenario==WRONG_KEY) { event->type=LINK_DOWN; return 1; }
    if (received==1) { event->type=LINK_UP; return 1; }
    if (received==2 && scenario!=NO_DHCP) {
        event->type=LEASE_READY;
        event->address.addr=1;
        return 1;
    }
    if (scenario==OUTAGE && started==1 && current_ip[0]) {
        event->type=LINK_DOWN;
        return 1;
    }
    // End successful runs via the same route as an approved owner switch.
    if (current_ip[0]) operation=REJOIN;
    return 0;
}
#include "station.inc"

static void try_network(const char *name, const char *pass, enum scenario result)
{
    assert(dd_wifi_try(name,pass) && !dd_wifi_try(name,pass));
    assert(next_target()==USE_TEST);
    scenario=result;
    assert(run_station(true)==USE_SAVED);
    assert(operation==IDLE && !candidate.pass[0]);
}

static void check_portal(void)
{
    uint8_t query[]={0xab,0xcd,1,0,0,1,0,0,0,0,0,1,3,'a','p','i',3,'l','a','n',0,0,1,0,1};
    uint8_t packet[512]={0};
    for (size_t n=0;n<sizeof query;n++) {
        memcpy(packet,query,sizeof query);
        assert(!dd_dns_reply(packet,n,sizeof packet));
    }
    memcpy(packet,query,sizeof query);
    assert(!dd_dns_reply(packet,sizeof query,sizeof query));
    assert(dd_dns_reply(packet,sizeof query,sizeof packet)==sizeof query+16);
    assert(packet[0]==0xab && packet[1]==0xcd && packet[2]==0x85 && packet[7]==1 && !packet[11]);
    assert(!memcmp(packet+sizeof query+12,(uint8_t[]){192,168,4,1},4));
    memcpy(packet,query,sizeof query);
    packet[22]=28; // AAAA probes get an empty answer, never an invalid IPv4 record.
    assert(dd_dns_reply(packet,sizeof query,sizeof packet)==sizeof query && packet[7]==0);
    memcpy(packet,query,sizeof query);
    packet[12]=0xc0;
    assert(!dd_dns_reply(packet,sizeof query,sizeof packet));
    assert(!dd_portal_path(false,"/generate_204") && !dd_portal_path(true,"/api/unknown"));
    assert(dd_portal_path(true,"/connecttest.txt") && dd_portal_path(true,"/hotspot-detect.html"));
    assert(dd_setup_control(true) && !dd_setup_control(true) && next_target()==USE_SETUP);
    wifi_ap_mode=true;
    assert(dd_setup_active() && !dd_setup_available() && !setup_expired(500000));
    assert(dd_setup_control(false) && next_target()==USE_OFFLINE);
    wifi_ap_mode=false;
}

int main(void)
{
    check_portal();
    assert(load_saved(&saved,hostname) && saved.count==1 && !strcmp(hostname,"deepdeck"));
    wifi_ap_mode=true;
    dd_setup_activity();
    assert(dd_setup_available() && !setup_expired(clock_ms+179999));
    clock_ms+=20000;
    dd_setup_activity();
    assert(!setup_expired(clock_ms+170000));
    assert(setup_expired(clock_ms+180000) && next_target()==USE_SAVED);
    wifi_ap_mode=false;
    assert(!strcmp(saved.items[0].name,"First") && !disk.version);
    // Power loss before a verdict leaves the old pair intact.
    assert(dd_wifi_try("Second","samplekey2"));
    assert(load_saved(&saved,hostname) && saved.count==1 && !disk.version);
    operation=IDLE;
    try_network("Second","samplekey2",GOOD);
    assert(saved.count==2 && !legacy && !strcmp(last_result,"saved"));
    assert(load_saved(&saved,hostname) && !strcmp(saved.items[0].name,"Second"));
    dd_saved original=saved;
    for (int failure=MISSING;failure<=STALE_IP;++failure) {
        try_network("Second","notcorrect",failure);
        assert(!strcmp(last_result,"rejected"));
        assert(!memcmp(&saved,&original,sizeof saved) && !memcmp(&disk,&saved,sizeof disk));
    }
    fail_commit=true;
    try_network("Third","samplekey3",GOOD);
    assert(!strcmp(last_result,"storage") && saved.count==2 && disk.count==2);
    fail_commit=false;
    // Simulate reboot with preferred AP absent, then restore order explicitly.
    assert(load_saved(&saved,hostname));
    scenario=FALLBACK;
    started=0;
    assert(run_station(false)==USE_SAVED && started==2 && !strcmp(current_ssid,"First"));
    try_network("First",NULL,GOOD);
    assert(!strcmp(saved.items[0].name,"First"));
    // Retry backoff saturates at six failures. Selection must keep cycling.
    started=0;
    scenario=OUTAGE;
    assert(run_station(false)==USE_SAVED && started>=9 && !strcmp(current_ssid,"Second"));
    try_network("Third","samplekey3",GOOD);
    try_network("Fourth","samplekey4",GOOD);
    assert(!dd_wifi_try("Fifth","samplekey5") && saved.count==4);
    assert(!dd_wifi_try("Missing",NULL) && !dd_wifi_try("First","short"));
    assert(dd_wifi_scan());
    assert(!pending_change(true) && found==2 && nearby[0].rssi==-45 && !scan_pending);
    assert(!dd_wifi_rename("bad.local") && !dd_wifi_rename("-abc") && !dd_wifi_rename("a-"));
    assert(!dd_wifi_rename("A") && !dd_wifi_rename("123") && !dd_wifi_rename("longlonglonglonglong"));
    assert(dd_wifi_rename("deepdeck-office"));
    assert(!pending_change(true) && discovery && !strcmp(effective,"deepdeck-office-2"));
    stop_discovery();
    assert(!*effective);
    assert(load_saved(&saved,hostname) && !strcmp(hostname,"deepdeck-office"));
    dd_wifi_info(NULL);
    bool switching=false;
    assert(!dd_wifi_forget("Unknown",&switching));
    assert(dd_wifi_forget("Fourth",&switching) && switching && next_target()==USE_SAVED);
    assert(dd_wifi_forget("Third",&switching) && !switching);
    assert(dd_wifi_forget("Second",&switching));
    set_display("First","1");
    assert(dd_wifi_forget("First",&switching) && switching && next_target()==USE_SETUP);
    legacy=true;
    assert(!load_saved(&saved,hostname) && !saved.count);
    assert(dd_wifi_try("New","samplekey"));
    assert(next_target()==USE_TEST);
    scenario=WRONG_KEY;
    assert(run_station(true)==USE_SETUP);
    puts("PASS portal DNS, setup timeout, cancellation, migration, scan, DHCP, rollback, saved networks and mDNS");
}
