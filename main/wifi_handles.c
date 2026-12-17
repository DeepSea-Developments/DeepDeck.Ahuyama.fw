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


extern SemaphoreHandle_t Wifi_initSemaphore;
_Atomic bool wifi_ap_mode;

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
static SemaphoreHandle_t stopped;

// STA_STOP fences any queued disconnect events from the old station. Never
// let a late callback from the previous network reject the new candidate.
static void stop_radio(void)
{
    xSemaphoreTake(stopped,0);
    ESP_ERROR_CHECK(esp_wifi_stop());
    xSemaphoreTake(stopped,pdMS_TO_TICKS(1500));
}
static httpd_handle_t server;

static void serve_editor(void)
{
    if(server) return;
    server=start_webserver();
    printf("DD WIFI SERVER %d\n",server!=NULL);
}

static void on_link(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base==WIFI_EVENT && id==WIFI_EVENT_AP_STACONNECTED) {
        dd_setup_activity();
        return;
    }
    link_status status={0};
    if(base==WIFI_EVENT && id==WIFI_EVENT_STA_STOP) {
        xSemaphoreGive(stopped);
        return;
    }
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

#include "networks.inc"
#include "portal.inc"

typedef enum { USE_SETUP, USE_SAVED, USE_TEST, USE_OFFLINE } dd_target;
static char preferred[32];
static esp_netif_t *station;

static dd_target next_target(void)
{
    _lock_acquire(&network_lock);
    dd_target next=saved.count ? USE_SAVED : USE_SETUP;
    if (operation==SWITCH) {
        operation=TESTING;
        next=USE_TEST;
    } else if (operation==OPEN_SETUP || operation==STOP_SETUP) {
        next=operation==OPEN_SETUP ? USE_SETUP : saved.count ? USE_SAVED : USE_OFFLINE;
        operation=IDLE;
    } else if (operation==REJOIN) {
        operation=IDLE;
        preferred[0]=0;
    }
    _lock_release(&network_lock);
    return next;
}

static int64_t now_ms(void) { return esp_timer_get_time()/1000; }

static void attempt(dd_net *state, const dd_network *network)
{
    wifi_connected_oled("Wi-Fi connecting");
    dd_join(state,now_ms());
    wifi_config_t config={.sta={.threshold.authmode=WIFI_AUTH_WPA_PSK,
                               .sae_pwe_h2e=WPA3_SAE_PWE_BOTH}};
    memcpy(config.sta.ssid,network->name,sizeof network->name);
    memcpy(config.sta.password,network->pass,sizeof network->pass);
    esp_err_t err=esp_wifi_set_config(WIFI_IF_STA,&config);
#ifdef DD_BENCH_USB
    if (reject_count) {
        --reject_count;
        err=ESP_FAIL;
    } else
#endif
    if (err==ESP_OK) err=esp_wifi_connect();
    printf("DD WIFI START %d\n",err);
    if (err!=ESP_OK) {
        wifi_connected_oled("Wi-Fi offline");
        dd_failed(state,now_ms());
    }
}

// Ignore stale IP events from the previous interface or an abandoned attempt.
static bool verified_lease(const dd_network *network, esp_ip4_addr_t ip)
{
    wifi_ap_record_t ap;
    esp_netif_ip_info_t lease;
    return ip.addr && esp_wifi_sta_get_ap_info(&ap)==ESP_OK &&
           !strncmp((const char *)ap.ssid,network->name,sizeof network->name) &&
           esp_netif_get_ip_info(station,&lease)==ESP_OK && lease.ip.addr==ip.addr;
}

static dd_target run_station(bool testing)
{
    wifi_ap_mode=false;
    set_display("","");
    // Some Windows networks resolve DHCP names but have no working mDNS
    // client. Also register the requested name with the router on each join.
    _lock_acquire(&network_lock);
    char label[DD_HOST_LABEL+1];
    strcpy(label,hostname);
    _lock_release(&network_lock);
    esp_netif_set_hostname(station,label);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    xQueueReset(changes);
    ESP_ERROR_CHECK(esp_wifi_start());
    dd_net state={.phase=DD_PAUSE};
    dd_target next=USE_SETUP;
    dd_network network={0};
    unsigned attempt_index=0;
    while (state.phase!=DD_SETUP) {
        if (testing && state.failures) break; // A candidate gets one bounded attempt.
        if (pending_change(state.phase==DD_ONLINE)) {
            next=next_target();
            break;
        }
        if (state.phase==DD_PAUSE && now_ms()>=state.deadline) {
            _lock_acquire(&network_lock);
            if (!testing && !saved.count) {
                _lock_release(&network_lock);
                break;
            }
            if (testing) network=candidate;
            else {
                // Retry counters saturate after six failures. Selection must
                // continue cycling independently after a long outage.
                int first=dd_network_index(&saved,preferred);
                unsigned slot=((first<0 ? 0 : first)+attempt_index++)%saved.count;
                network=saved.items[slot];
            }
            _lock_release(&network_lock);
            attempt(&state,&network);
            continue;
        }
        link_status event;
        int64_t remaining=state.phase==DD_ONLINE ? 500 : state.deadline-now_ms();
        TickType_t wait=remaining<=0 ? 0 : pdMS_TO_TICKS(MIN(remaining,500))+1;
        if (!xQueueReceive(changes,&event,wait)) {
            if (state.phase==DD_ONLINE) {
                if (!server) { serve_editor(); if (server) advertise(); }
                continue;
            }
            if (state.phase==DD_PAUSE || now_ms()<state.deadline) continue;
            printf("DD WIFI TIMEOUT %d\n",state.phase);
            esp_wifi_disconnect();
            dd_failed(&state,now_ms());
            continue;
        }
        if (event.type==LINK_UP) {
            dd_associated(&state,now_ms());
        } else if (event.type==LEASE_READY) {
#ifdef DD_BENCH_USB
            if (drop_lease) {
                drop_lease=false;
                printf("DD WIFI DROPPED\n");
                continue;
            }
#endif
            if (state.phase==DD_PAUSE || !verified_lease(&network,event.address)) continue;
            if (testing) {
                testing=false;
                if (!finish_test(true)) { next=next_target(); break; }
            }
            strcpy(preferred,network.name);
            attempt_index=0;
            dd_online(&state);
            char address[16];
            snprintf(address,sizeof address,IPSTR,IP2STR(&event.address));
            set_display(network.name,address);
            wifi_connected_oled(address);
            printf("DD station %s\n",address);
            serve_editor();
            if (server && !discovery) advertise();
        } else {
            if (event.type==LEASE_LOST) {
                if (state.phase!=DD_ONLINE) continue;
                esp_wifi_disconnect();
            }
            set_display("","");
            wifi_connected_oled("Wi-Fi offline");
            stop_discovery();
            dd_failed(&state,now_ms());
        }
    }
    if (testing) {
        finish_test(false);
        next=next_target();
    }
    stop_discovery();
    stop_radio();
    return next;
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

	// The station radio can scan in setup, but never joins a LAN while the AP is up.
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
	ESP_ERROR_CHECK(esp_wifi_start());

	_lock_acquire(&network_lock);
    setup_until=now_ms()+60000;
    wifi_ap_mode=true;
    _lock_release(&network_lock);
    set_display(EXAMPLE_ESP_WIFI_SSID,"192.168.4.1");
	printf("DD WIFI AP\n");
	wifi_connected_oled("AP 192.168.4.1");
}
//////////////////////////////////////////////////////////////////////////

static dd_target setup_window(bool retry)
{
    static esp_netif_t *ap;
    if (!ap) ap=esp_netif_create_default_wifi_ap();
    wifi_init_softap();
    serve_editor();
    int dns=open_portal();
    int64_t retry_server=0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(40));
        if (dns>=0) poll_portal(dns);
        if (pending_change(false)) break;
        if ((!server || dns<0) && now_ms()>=retry_server) {
            retry_server=now_ms()+2000;
            if (!server) serve_editor();
            if (dns<0) dns=open_portal();
        }
        if (retry && setup_expired(now_ms())) {
            printf("DD WIFI RESUME\n");
            break;
        }
    }
    if (dns>=0) close(dns);
    wifi_ap_mode=false;
    stop_radio();
    return next_target();
}

void wifiInit(void *params)
{
    xSemaphoreTake(Wifi_initSemaphore,portMAX_DELAY);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    changes=xQueueCreate(1,sizeof(link_status));
    stopped=xSemaphoreCreateBinary();
    ESP_ERROR_CHECK(changes && stopped ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,on_link,NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,on_link,NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_LOST_IP,on_link,NULL));

    station=esp_netif_create_default_wifi_sta();
    bool configured=load_saved(&saved,hostname);
#ifdef DD_BENCH_USB
    if(esp_reset_reason()==ESP_RST_SW) {
        if(once_ap==AP_TEST_MAGIC) configured=false;
        if(once_ap==NET_REJECT_MAGIC) reject_count=6;
        if(once_ap==NET_LEASE_MAGIC) drop_lease=true;
    }
    once_ap=0;
#endif
    printf("DD WIFI CONFIG %d\n",configured);
    dd_target target=configured ? USE_SAVED : USE_SETUP;
#ifdef DEEPDECK_USB_SETUP
    if (operation==SWITCH) target=next_target();
#endif
    for (;;) {
        if (target==USE_SETUP) {
            target=setup_window(configured);
        } else if (target==USE_OFFLINE) {
            // An explicit stop without a saved network leaves Wi-Fi off.
            // The physical menu or next boot can always reopen first-use setup.
            set_display("Wi-Fi off","");
            wifi_connected_oled("Wi-Fi off");
            while (!pending_change(false)) vTaskDelay(pdMS_TO_TICKS(200));
            target=next_target();
        } else {
            target=run_station(target==USE_TEST);
            _lock_acquire(&network_lock);
            configured=saved.count>0;
            _lock_release(&network_lock);
        }
    }
}
