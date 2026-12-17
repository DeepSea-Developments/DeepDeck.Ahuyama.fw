// HTTP handlers request an operation. Only the Wi-Fi task touches the radio,
// DHCP state, AP and mDNS. The active candidate never goes into NVS.
#include <sys/lock.h>
#include "network_store.h"
#include "network_store.inc"

#define DD_NEARBY 12
typedef struct { char ssid[32]; int8_t rssi; } dd_nearby;
typedef enum { IDLE, SWITCH, TESTING, REJOIN, OPEN_SETUP, STOP_SETUP } dd_operation;
static _lock_t network_lock;
static dd_saved saved;
static dd_network candidate;
static dd_operation operation;
static char current_ssid[32], current_ip[16], hostname[DD_HOST_LABEL+1], effective[65];
static bool rename_pending, scan_pending, scan_failed;
static dd_nearby nearby[DD_NEARBY];
static unsigned found;
static const char *last_result="";
static bool discovery;
static int64_t setup_until;

bool dd_setup_active(void) { return wifi_ap_mode; }

bool dd_setup_available(void)
{
    _lock_acquire(&network_lock);
    bool known=saved.count!=0;
    _lock_release(&network_lock);
    return known;
}

// Idle setup returns to saved Wi-Fi after one minute. Give a user configuring
// the device a fresh three minutes on each interaction. Passive link status,
// OS connectivity probes and periodic health checks don't renew the window.
void dd_setup_activity(void)
{
    _lock_acquire(&network_lock);
    if (wifi_ap_mode) setup_until=esp_timer_get_time()/1000+180000;
    _lock_release(&network_lock);
}

bool dd_setup_control(bool open)
{
    _lock_acquire(&network_lock);
    bool ok=operation==IDLE && !scan_pending && open!=wifi_ap_mode;
    if (ok) operation=open ? OPEN_SETUP : STOP_SETUP;
    _lock_release(&network_lock);
    return ok;
}

static bool setup_expired(int64_t now)
{
    _lock_acquire(&network_lock);
    bool expired=saved.count && !scan_pending && operation==IDLE && now>=setup_until;
    if (expired) operation=STOP_SETUP;
    _lock_release(&network_lock);
    return expired;
}

void dd_wifi_display(char *name, char *address, char *local)
{
    _lock_acquire(&network_lock);
    strcpy(name, current_ssid[0] ? current_ssid : "Wi-Fi offline");
    strcpy(address, current_ip[0] ? current_ip : "No address");
    strcpy(local,effective);
    _lock_release(&network_lock);
}

void dd_wifi_info(cJSON *o)
{
    _lock_acquire(&network_lock);
    cJSON_AddBoolToObject(o,"setupControl",true);
    cJSON_AddStringToObject(o,"hostname",hostname);
    cJSON_AddStringToObject(o,"effective",effective);
    cJSON_AddStringToObject(o,"current",current_ssid);
    cJSON_AddNumberToObject(o,"limit",DD_NETWORKS);
    cJSON_AddBoolToObject(o,"scanning",scan_pending);
    cJSON_AddBoolToObject(o,"scanFailed",scan_failed);
    cJSON_AddStringToObject(o,"result",last_result);
    cJSON *known=cJSON_AddArrayToObject(o,"saved");
    for (int i=0;i<saved.count;++i)
        cJSON_AddItemToArray(known,cJSON_CreateString(saved.items[i].name));
    cJSON *list=cJSON_AddArrayToObject(o,"nearby");
    for (int i=0;i<found;++i) {
        cJSON *item=cJSON_CreateObject();
        cJSON_AddStringToObject(item,"ssid",nearby[i].ssid);
        cJSON_AddNumberToObject(item,"rssi",nearby[i].rssi);
        cJSON_AddItemToArray(list,item);
    }
    _lock_release(&network_lock);
}

bool dd_wifi_try(const char *ssid, const char *pass)
{
    _lock_acquire(&network_lock);
    bool ok=operation==IDLE && !scan_pending && dd_candidate(&saved,ssid,pass,&candidate);
    if (ok) {
        operation=SWITCH;
        last_result="testing";
    }
    _lock_release(&network_lock);
    return ok;
}

#ifdef DEEPDECK_USB_SETUP
// Temporary serial setup follows the same verification path as the browser.
// Called by app_main before the Wi-Fi task starts.
bool dd_wifi_stage_usb(const char *ssid, const char *password)
{
    load_saved(&saved,hostname);
    return dd_wifi_try(ssid,password);
}
#endif

bool dd_wifi_forget(const char *ssid, bool *switching)
{
    _lock_acquire(&network_lock);
    dd_saved next=saved;
    bool ok=operation==IDLE && !scan_pending && dd_forget(&next,ssid) && store_saved(&next);
    if (ok) {
        saved=next;
        last_result="";
        *switching=!wifi_ap_mode && !strcmp(current_ssid,ssid);
        if (*switching) operation=REJOIN;
    }
    _lock_release(&network_lock);
    return ok;
}

bool dd_wifi_rename(const char *host)
{
    if (!dd_hostname_valid(host)) return false;
    _lock_acquire(&network_lock);
    nvs_handle_t h;
    bool ok=operation==IDLE && nvs_open("wifiCreds",NVS_READWRITE,&h)==ESP_OK;
    if (ok) {
        ok=nvs_set_str(h,"hostname",host)==ESP_OK && nvs_commit(h)==ESP_OK;
        nvs_close(h);
        if (ok) {
            strcpy(hostname,host);
            effective[0]=0;
            rename_pending=true;
        }
    }
    _lock_release(&network_lock);
    return ok;
}

bool dd_wifi_scan(void)
{
    _lock_acquire(&network_lock);
    bool ok=operation==IDLE && !scan_pending;
    if (ok) {
        scan_pending=true;
        scan_failed=false;
        found=0;
    }
    _lock_release(&network_lock);
    return ok;
}

// SSIDs are arbitrary bytes, unlike JSON strings. Ignore malformed UTF-8,
// hidden names and names longer than the editor's provisionable limit.
static bool visible_name(const uint8_t *s)
{
    if (!s[0] || strnlen((const char *)s,32)>=32) return false;
    while (*s) {
        uint8_t c=*s++;
        if (c<32 || c==127) return false;
        if (c<128) continue;
        if (c<194 || c>244 || (c==224 && *s<160) || (c==237 && *s>159) ||
            (c==240 && *s<144) || (c==244 && *s>143)) return false;
        int rest=c<224 ? 1 : c<240 ? 2 : 3;
        while (rest--) if ((*s++ & 192)!=128) return false;
    }
    return true;
}

static void scan_networks(void)
{
    dd_nearby results[DD_NEARBY]={0};
    unsigned count=0;
    uint16_t n=DD_NEARBY;
    wifi_ap_record_t *records=calloc(n,sizeof *records);
    bool ok=records && esp_wifi_scan_start(NULL,true)==ESP_OK &&
            esp_wifi_scan_get_ap_records(&n,records)==ESP_OK;
    if (ok) {
        for (unsigned i=0;i<n && count<DD_NEARBY;++i) {
            wifi_ap_record_t ap=records[i];
            if (!visible_name(ap.ssid)) continue;
            unsigned j=0;
            while (j<count && strcmp(results[j].ssid,(char *)ap.ssid)) ++j;
            if (j!=count) continue;
            strcpy(results[count].ssid,(char *)ap.ssid);
            results[count++].rssi=ap.rssi;
        }
    } else esp_wifi_clear_ap_list();
    free(records);
    _lock_acquire(&network_lock);
    memcpy(nearby,results,sizeof nearby);
    found=count;
    scan_pending=false;
    scan_failed=!ok;
    _lock_release(&network_lock);
}

static void stop_discovery(void)
{
    if (discovery) mdns_free();
    discovery=false;
    _lock_acquire(&network_lock);
    effective[0]=0;
    _lock_release(&network_lock);
}

static void advertise(void)
{
    char label[DD_HOST_LABEL+1];
    _lock_acquire(&network_lock);
    strcpy(label,hostname);
    rename_pending=false;
    _lock_release(&network_lock);
    // The component handles interface and address changes, and resolves
    // duplicate names by appending/incrementing a numeric suffix.
    mdns_txt_item_t path={"path","/"};
    if (!discovery) {
        if (mdns_init()!=ESP_OK) return;
        discovery=true;
        if (mdns_hostname_set(label)!=ESP_OK ||
            mdns_service_add(NULL,"_http","_tcp",80,&path,1)!=ESP_OK) stop_discovery();
    } else if (mdns_hostname_set(label)!=ESP_OK) stop_discovery();
}

// Respond to changes without a long poll or delaying the HTTP response.
// An in-flight candidate must first finish or time out.
static bool pending_change(bool online)
{
    _lock_acquire(&network_lock);
    bool changing=operation==SWITCH || operation==REJOIN || operation==OPEN_SETUP || operation==STOP_SETUP;
    bool scan=scan_pending, rename=rename_pending;
    _lock_release(&network_lock);
    if (changing) {
        vTaskDelay(pdMS_TO_TICKS(450));
        return true;
    }
    if (scan && (online || wifi_ap_mode)) scan_networks();
    if (rename && online && server) advertise();
    if (discovery) {
        char label[65]={0};
        if (mdns_hostname_get(label)==ESP_OK) {
            _lock_acquire(&network_lock);
            if (!rename_pending) strcpy(effective,label);
            _lock_release(&network_lock);
        }
    }
    return false;
}

static void set_display(const char *ssid, const char *ip)
{
    _lock_acquire(&network_lock);
    strcpy(current_ssid,ssid);
    strcpy(current_ip,ip);
    _lock_release(&network_lock);
}

// Keep the previous RAM and NVS copies unchanged on failure. On rollback
// prioritize the network that was actually working, even if not slot 0.
static bool finish_test(bool joined)
{
    _lock_acquire(&network_lock);
    bool stored=false;
    if (joined) {
        dd_saved next=saved;
        stored=dd_promote(&next,&candidate) &&
               (!memcmp(&next,&saved,sizeof next) || store_saved(&next));
        if (stored) saved=next;
    }
    last_result=stored ? "saved" : joined ? "storage" : "rejected";
    memset(&candidate,0,sizeof candidate);
    operation=IDLE;
    _lock_release(&network_lock);
    return stored;
}
