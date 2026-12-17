/**
 * @file wifi_handles.h
 * @author Mauro (mauriciop@dsd.dev)
 * @brief
 * @version 0.1
 * @date April 2023
 *
 * @copyright Copyright (c) 2022
 *
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/projdefs.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "wifi_retry.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "esp_event.h"
#include "esp_log.h"
#include "keymap.h"
#include "nvs_flash.h"

#include <sys/param.h>

#include "esp_netif.h"
#include "esp_http_server.h"
#include "lwip/err.h"
#include "lwip/sys.h"

#include "wifi_handles.h"
#include "cJSON.h"
#include "menu.h"

#include "keyboard_config.h"
#include "nvs_keymaps.h"
#include "key_definitions.h"
#include "nvs_funcs.h"
#include "esp_vfs.h"
#include "server.h"
#include "esp_mac.h"

#include "mdns.h"

#define MDNS_INSTANCE "DeepG Web Server"
#define MDNS_HOST_NAME "Ahuyama"

extern SemaphoreHandle_t Wifi_initSemaphore;
bool wifi_ap_mode = false;

#include "esp_attr.h"
// Only a physical menu confirmation requests this one-boot setup window.
#define DD_SETUP_ONCE 0x57494649u
static RTC_NOINIT_ATTR uint32_t setup_request;
void dd_setup_wifi_once(void)
{
    setup_request=DD_SETUP_ONCE;
    esp_restart();
}

#ifdef DD_BENCH_USB
#include "esp_attr.h"
// A software reset can exercise first-run provisioning without clearing NVS.
static RTC_NOINIT_ATTR uint32_t once_ap;
#define AP_TEST_MAGIC 0x44444150u
#define NET_REJECT_MAGIC 0x4444524au
#define NET_LEASE_MAGIC 0x44444c53u
static unsigned reject_count;
static bool drop_lease;
void bench_net_fault(bool lease)
{
    once_ap=lease ? NET_LEASE_MAGIC : NET_REJECT_MAGIC;
    esp_restart();
}
void bench_start_hotspot(void)
{
    once_ap = AP_TEST_MAGIC;
    esp_restart();
}
#endif

// One event subscriber for the whole boot. Only the latest link state matters.
// Use the same deadlines for startup, retry after fallback and later link loss.
typedef enum { LINK_UP, LINK_DOWN, LEASE_READY, LEASE_LOST } link_event;
typedef struct { link_event type; esp_ip4_addr_t address; } link_status;
static QueueHandle_t changes;
static httpd_handle_t server;

static void serve_editor(void)
{
    if(server) return;
    server=start_webserver();
    printf("DD WIFI SERVER %d\n",server!=NULL);
}

static void on_link(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    link_status status={0};
    if(base==WIFI_EVENT && id==WIFI_EVENT_STA_CONNECTED) {
        status.type=LINK_UP;
        printf("DD WIFI JOINED\n");
    } else if(base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) {
        status.type=LINK_DOWN;
        printf("DD WIFI DOWN %u\n",(unsigned)((wifi_event_sta_disconnected_t *)data)->reason);
#ifdef DD_BENCH_USB
        printf("DD LINK DOWN\n");
#endif
    } else if(base==IP_EVENT && id==IP_EVENT_STA_GOT_IP) {
        status.type=LEASE_READY;
        status.address=((ip_event_got_ip_t *)data)->ip_info.ip;
    } else if(base==IP_EVENT && id==IP_EVENT_STA_LOST_IP) {
        status.type=LEASE_LOST;
    } else return;
    xQueueOverwrite(changes,&status);
}

static int64_t now_ms(void) { return esp_timer_get_time()/1000; }

static void attempt(dd_net *state)
{
    wifi_connected_oled("Wi-Fi connecting");
    dd_join(state,now_ms());
    esp_err_t err;
#ifdef DD_BENCH_USB
    if (reject_count) {
        --reject_count;
        err=ESP_FAIL;
    } else
#endif
    err=esp_wifi_connect();
    printf("DD WIFI START %d\n",err);
    if(err!=ESP_OK) {
        wifi_connected_oled("Wi-Fi offline");
        dd_failed(state,now_ms());
    }
}

// Return to setup only after repeated failures before the first lease.
// After a successful connection, keep recovering on the saved network.
static void run_station(const wifi_config_t *saved)
{
    static esp_netif_t *station;
    if(!station) station=esp_netif_create_default_wifi_sta();
    wifi_ap_mode=false;
    wifi_config_t config=*saved;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA,&config));
    xQueueReset(changes);
    ESP_ERROR_CHECK(esp_wifi_start());
    dd_net state={0};
    attempt(&state);
    while(state.phase!=DD_SETUP) {
        int64_t remaining=state.deadline-now_ms();
        TickType_t wait=state.phase==DD_ONLINE ? (server ? portMAX_DELAY : pdMS_TO_TICKS(2000)) :
                        remaining<=0 ? 0 : pdMS_TO_TICKS(remaining)+1;
        link_status event;
        if(!xQueueReceive(changes,&event,wait)) {
            if(state.phase==DD_ONLINE) {
                serve_editor();
            } else if(state.phase==DD_PAUSE) {
                attempt(&state);
            } else {
                wifi_connected_oled("Wi-Fi offline");
                printf("DD WIFI TIMEOUT %d\n",state.phase);
                esp_wifi_disconnect();
                dd_failed(&state,now_ms());
            }
            continue;
        }
        switch(event.type) {
        case LINK_UP:
            dd_associated(&state,now_ms());
            break;
        case LEASE_READY: {
#ifdef DD_BENCH_USB
            if(drop_lease) {
                drop_lease=false;
                printf("DD WIFI DROPPED\n");
                break;
            }
#endif
            if(state.phase==DD_PAUSE) break;
            dd_online(&state);
            char address[16];
            snprintf(address,sizeof address,IPSTR,IP2STR(&event.address));
            wifi_connected_oled(address);
            printf("DD station %s\n",address);
            serve_editor();
            break;
        }
        case LEASE_LOST:
            if(state.phase!=DD_ONLINE) break;
            wifi_connected_oled("Wi-Fi offline");
            esp_wifi_disconnect();
            dd_failed(&state,now_ms());
            break;
        case LINK_DOWN:
            wifi_connected_oled("Wi-Fi offline");
            dd_failed(&state,now_ms());
            break;
        }
    }
    ESP_ERROR_CHECK(esp_wifi_stop());
}

static void wifi_init_softap(void)
{
	wifi_config_t wifi_config = {
		.ap = {.ssid = EXAMPLE_ESP_WIFI_SSID,
			   .ssid_len = strlen(EXAMPLE_ESP_WIFI_SSID),
			   .channel =
				   EXAMPLE_ESP_WIFI_CHANNEL,
			   .password = EXAMPLE_ESP_WIFI_PASS,
			   .max_connection = EXAMPLE_MAX_STA_CONN,
			   .authmode =
				   WIFI_AUTH_WPA_WPA2_PSK},
	};
	if (strlen(EXAMPLE_ESP_WIFI_PASS) == 0)
	{
		wifi_config.ap.authmode = WIFI_AUTH_OPEN;
	}

	ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
	ESP_ERROR_CHECK(esp_wifi_start());

	wifi_ap_mode = true;
	printf("DD WIFI AP\n");
	wifi_connected_oled("AP 192.168.4.1");
}
//////////////////////////////////////////////////////////////////////////

static char *getAuthModeName(wifi_auth_mode_t auth_mode)
{
	char *names[] = {"OPEN", "WEP", "WPA PSK", "WPA2 PSK", "WPA WPA2 PSK", "MAX"};
	return names[auth_mode];
}

void wifi_scan_sta(void)
{
	wifi_scan_config_t scan_config = {
		.ssid = 0,
		.bssid = 0,
		.channel = 0,
		.show_hidden = true};

	ESP_ERROR_CHECK(esp_wifi_scan_start(&scan_config, true));

	wifi_ap_record_t wifi_records[MAX_APs];

	uint16_t maxRecods = MAX_APs;
	ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&maxRecods, wifi_records));

	printf("Found %d access points:\n", maxRecods);
	printf("\n");
	printf("               SSID              | Channel | RSSI |   Auth Mode \n");
	printf("----------------------------------------------------------------\n");
	for (int i = 0; i < maxRecods; i++)
		printf("%32s | %7d | %4d | %12s\n", (char *)wifi_records[i].ssid, wifi_records[i].primary, wifi_records[i].rssi, getAuthModeName(wifi_records[i].authmode));
	printf("----------------------------------------------------------------\n");
}
///////////////////////////////////////////////////////////////////////////////////

#ifdef USE_MDNS
static void initialise_mdns(void)
{

	// initialize mDNS
	ESP_ERROR_CHECK(mdns_init());
	// set mDNS hostname (required if you want to advertise services)
	ESP_ERROR_CHECK(mdns_hostname_set(MDNS_HOST_NAME));
	ESP_LOGI("wifi", "mdns hostname set to: [%s]", MDNS_HOST_NAME);
	// set default mDNS instance name
	ESP_ERROR_CHECK(mdns_instance_name_set(MDNS_INSTANCE));

	// structure with TXT records
	mdns_txt_item_t serviceTxtData[3] = {
		{"board", "esp32"},
		{"u", "user"},
		{"p", "password"}};

	// initialize service
	ESP_ERROR_CHECK(mdns_service_add("ESP32-WebServer", "_http", "_tcp", 80, serviceTxtData, 3));

	// add another TXT item
	ESP_ERROR_CHECK(mdns_service_txt_item_set("_http", "_tcp", "path", "/foobar"));
	// change TXT item value
	ESP_ERROR_CHECK(mdns_service_txt_item_set_with_explicit_value_len("_http", "_tcp", "u", "admin", strlen("admin")));
}
#endif

// Read provisioning data once. No retries or temporary failures write to flash.
static bool saved_station(wifi_config_t *cfg)
{
    nvs_handle_t nvs;
    if(nvs_open("wifiCreds",NVS_READONLY,&nvs)!=ESP_OK) return false;
    size_t name=sizeof cfg->sta.ssid, pass=sizeof cfg->sta.password;
    bool ok=nvs_get_str(nvs,"ssid",(char *)cfg->sta.ssid,&name)==ESP_OK &&
            name>1 && nvs_get_str(nvs,"pass",(char *)cfg->sta.password,&pass)==ESP_OK;
    nvs_close(nvs);
    return ok;
}

// The setup interface is never enabled alongside the saved network.
// Leave it up indefinitely on first use or while someone is setting up.
static void setup_window(bool retry)
{
    static esp_netif_t *ap;
    if(!ap) ap=esp_netif_create_default_wifi_ap();
    wifi_init_softap();
    serve_editor();
    for(;;) {
        TickType_t window=server ? pdMS_TO_TICKS(60000) : pdMS_TO_TICKS(2000);
        if(xSemaphoreTake(Wifi_initSemaphore,window)) esp_restart();
        if(!server) { serve_editor(); continue; }
        if(!retry) continue;
        wifi_sta_list_t clients;
        if(esp_wifi_ap_get_sta_list(&clients)!=ESP_OK || clients.num) continue;
        wifi_ap_mode=false;
        ESP_ERROR_CHECK(esp_wifi_stop());
        printf("DD WIFI RESUME\n");
        wifi_connected_oled("Wi-Fi connecting");
        return;
    }
}

void wifiInit(void *params)
{
    xSemaphoreTake(Wifi_initSemaphore,portMAX_DELAY);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
#ifdef USE_MDNS
    initialise_mdns();
#endif
    wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    changes=xQueueCreate(1,sizeof(link_status));
    ESP_ERROR_CHECK(changes ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,on_link,NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,on_link,NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_LOST_IP,on_link,NULL));

    wifi_config_t saved={.sta={.threshold.authmode=ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD,
                               .sae_pwe_h2e=WPA3_SAE_PWE_BOTH}};
    bool configured=saved_station(&saved);
    bool requested=esp_reset_reason()==ESP_RST_SW && setup_request==DD_SETUP_ONCE;
    setup_request=0;
    if(requested && configured) setup_window(true);
#ifdef DD_BENCH_USB
    if(esp_reset_reason()==ESP_RST_SW) {
        if(once_ap==AP_TEST_MAGIC) configured=false;
        if(once_ap==NET_REJECT_MAGIC) reject_count=6;
        if(once_ap==NET_LEASE_MAGIC) drop_lease=true;
    }
    once_ap=0;
#endif
    printf("DD WIFI CONFIG %d\n",configured);
    for(;;) {
        if(configured) run_station(&saved);
        setup_window(configured);
    }
}
