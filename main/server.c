#include <string.h>
#include <stdlib.h>
#include "nvs.h"
#include "server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/projdefs.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "keymap.h"
#include "nvs_flash.h"
#include <sys/param.h>
#include "esp_netif.h"
#include "esp_http_server.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "cJSON.h"
#include "keyboard_config.h"
#include "nvs_keymaps.h"
#include "key_definitions.h"
#include "nvs_funcs.h"
#include "gesture_handles.h"
#include "wifi_handles.h"
#include "network_store.h"
#include "portal.h"
#include "server_nvs.h"

#include "keypress_handles.h"


#define ROWS 4
#define COLS 4

static const char *REST_TAG = "portal-api";
static const char *TAG = "webserver";
extern SemaphoreHandle_t Wifi_initSemaphore;

#define REST_CHECK(a, str, goto_tag, ...)                                              \
	do                                                                                 \
	{                                                                                  \
		if (!(a))                                                                      \
		{                                                                              \
			ESP_LOGE(REST_TAG, "%s(%d): " str, __FUNCTION__, __LINE__, ##__VA_ARGS__); \
			goto goto_tag;                                                             \
		}                                                                              \
	} while (0)

#include "beta_api.inc"
#include "display_api.inc"
#include "networks_api.inc"
static esp_err_t config_url_handler(httpd_req_t *req)
{
    cJSON *o=cJSON_CreateObject();
    cJSON_AddStringToObject(o,"ssid","ssid");
    cJSON_AddStringToObject(o,"FWVersion",FIRMWARE_VERSION);
    cJSON_AddStringToObject(o,"Mac","MAC");
    return respond_json(req,o);
}
// Keep the browser on the AP's numeric origin. Never serve the editor or
// set an approval cookie on a connectivity check's third-party hostname.
static esp_err_t portal_redirect(httpd_req_t *req)
{
    httpd_resp_set_status(req,"302 Found");
    httpd_resp_set_hdr(req,"Location","http://192.168.4.1/setup");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_send(req,NULL,0);
}

static bool local_origin(httpd_req_t *req)
{
    if (!wifi_ap_mode) return true;
    char host[32];
    return httpd_req_get_hdr_value_str(req,"Host",host,sizeof host)==ESP_OK &&
           (!strcmp(host,"192.168.4.1") || !strcmp(host,"192.168.4.1:80"));
}

static esp_err_t portal_missing(httpd_req_t *req,httpd_err_code_t code)
{
    if (req->method==HTTP_GET && dd_portal_path(wifi_ap_mode,req->uri))
        return portal_redirect(req);
    return httpd_resp_send_err(req,HTTPD_404_NOT_FOUND,"Not found");
}

static esp_err_t owner_pair(httpd_req_t *req)
{
    if (!local_origin(req))
        return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Open the local setup address");
    return pair_api(req);
}

// Serve one gzip payload for the root and both existing bookmarks.
static esp_err_t editor_get(httpd_req_t *req)
{
    if (!local_origin(req)) return portal_redirect(req);
    extern const uint8_t page[] asm("_binary_deepdeck_html_gz_start");
    extern const uint8_t end[] asm("_binary_deepdeck_html_gz_end");
    httpd_resp_set_type(req,"text/html; charset=utf-8");
    httpd_resp_set_hdr(req,"Content-Encoding","gzip");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_send(req,(const char *)page,end-page);
}

static esp_err_t private_api(httpd_req_t *req)
{
    const httpd_uri_t *route=req->user_ctx;
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    if(!local_origin(req)||!approved(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Sign in to the deck");
    if(req->method!=HTTP_GET && !matches_revision(req,profile_revision()))return revision_conflict(req);
    return route->handler(req);
}

httpd_handle_t start_webserver(void)
{
	httpd_handle_t server = NULL;
	httpd_config_t config = HTTPD_DEFAULT_CONFIG();
	config.max_uri_handlers = 48;
    config.lru_purge_enable=true;
	config.stack_size = 1024 * 14; // TODO: verify if its the correct size.

	// Start the httpd server
	// ESP_ERROR_CHECK(httpd_start(&server, &config));
	REST_CHECK(httpd_start(&server, &config) == ESP_OK, "Start server failed", err);

	ESP_LOGI(TAG, "Starting server on port: '%d'", config.server_port);

    static const httpd_uri_t endpoints[]={
        {.uri="/", .method=HTTP_GET, .handler=editor_get},
        {.uri="/setup", .method=HTTP_GET, .handler=editor_get},
        {.uri="/index.html", .method=HTTP_GET, .handler=editor_get},
        {.uri="/ahuyama.html", .method=HTTP_GET, .handler=editor_get},
        {.uri="/api/connect", .method=HTTP_POST, .handler=connect_url_handler},
        {.uri="/api/networks", .method=HTTP_GET, .handler=networks_api},
        {.uri="/api/networks", .method=HTTP_POST, .handler=networks_api},
        {.uri="/api/config", .method=HTTP_GET, .handler=config_url_handler},
        {.uri="/api/health", .method=HTTP_GET, .handler=health_api},
        {.uri="/api/pair", .method=HTTP_POST, .handler=owner_pair},
        {.uri="/api/lock", .method=HTTP_POST, .handler=profile_api},
        {.uri="/api/test", .method=HTTP_POST, .handler=profile_api},
        {.uri="/api/profile", .method=HTTP_GET, .handler=profile_api},
        {.uri="/api/profile", .method=HTTP_POST, .handler=profile_api},
        {.uri="/api/profile", .method=HTTP_PUT, .handler=profile_api},
        {.uri="/api/undo", .method=HTTP_POST, .handler=profile_api},
        {.uri="/api/layers/restore", .method=HTTP_PUT, .handler=profile_api},
        {.uri="/api/display", .method=HTTP_GET, .handler=display_api},
        {.uri="/api/display", .method=HTTP_POST, .handler=display_api},
        {.uri="/api/energy", .method=HTTP_GET, .handler=energy_api},
        {.uri="/api/energy", .method=HTTP_POST, .handler=energy_api},
        {.uri="/api/led", .method=HTTP_GET, .handler=led_api},
        {.uri="/api/led", .method=HTTP_POST, .handler=led_api},
        {.uri="/api/led/preview", .method=HTTP_POST, .handler=led_api},
        {.uri="/api/behaviors", .method=HTTP_GET, .handler=behavior_api},
        {.uri="/api/behaviors", .method=HTTP_POST, .handler=behavior_api},
        {.uri="/api/gestures", .method=HTTP_POST, .handler=gesture_api},
        {.uri="/api/proximity", .method=HTTP_GET, .handler=proximity_api},
        {.uri="/api/proximity", .method=HTTP_POST, .handler=proximity_api},
        {.uri="/api/layers/manage", .method=HTTP_POST, .handler=manage_layer_api},
        {.uri="/api/layers/layer_names", .method=HTTP_GET, .handler=layer_names},
        {.uri="/api/layers", .method=HTTP_GET, .handler=layer_api},
        {.uri="/api/layers", .method=HTTP_DELETE, .handler=layer_api},
        {.uri="/api/layers", .method=HTTP_PUT, .handler=save_layer_api},
        {.uri="/api/layers", .method=HTTP_POST, .handler=save_layer_api},
        {.uri="/api/macros", .method=HTTP_GET, .handler=macro_api},
        {.uri="/api/macros", .method=HTTP_PUT, .handler=macro_api},
        {.uri="/api/macros", .method=HTTP_POST, .handler=macro_api},
        {.uri="/api/leaderkey", .method=HTTP_GET, .handler=behavior_api},
        {.uri="/api/tapdance", .method=HTTP_GET, .handler=behavior_api},
        {.uri="/api/modtap", .method=HTTP_GET, .handler=behavior_api},
    };
    for(size_t i=0;i<sizeof endpoints/sizeof endpoints[0];i++){
        httpd_uri_t route=endpoints[i];
        if(route.handler!=editor_get && route.handler!=health_api && route.handler!=owner_pair && route.handler!=config_url_handler){
            route.user_ctx=(void *)&endpoints[i];
            route.handler=private_api;
        }
        if(httpd_register_uri_handler(server,&route)!=ESP_OK){
            httpd_stop(server);
            goto err;
        }
    }
    httpd_register_err_handler(server,HTTPD_404_NOT_FOUND,portal_missing);
    return server;
err:
	return NULL;
}
/**
 * @brief
 *
 * @param server
 */
void stop_webserver(httpd_handle_t server)
{
	// Stop the httpd server
	httpd_stop(server);
}
