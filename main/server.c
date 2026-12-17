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
// #include "mdns.h"
#include "esp_vfs.h"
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

#define CHECK_FILE_EXTENSION(filename, ext) (strcasecmp(&filename[strlen(filename) - strlen(ext)], ext) == 0)

typedef struct rest_server_context
{
	char base_path[ESP_VFS_PATH_MAX + 1];
} rest_server_context_t;

esp_err_t connect_url_handler(httpd_req_t *req)
{
    // Do not accept network changes from other clients on the home LAN.
    if (!wifi_ap_mode)
        return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use setup mode");
    char buffer[384];
    if (!req->content_len || req->content_len >= sizeof(buffer))
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid length");
    size_t used = 0;
    while (used < req->content_len)
    {
        int n = httpd_req_recv(req, buffer + used, req->content_len - used);
        if (n <= 0)
            return ESP_FAIL;
        used += (size_t)n;
    }
    buffer[used] = 0;
    cJSON *payload = cJSON_Parse(buffer);
    cJSON *ssid = cJSON_GetObjectItemCaseSensitive(payload, "ssid");
    cJSON *pass = cJSON_GetObjectItemCaseSensitive(payload, "pass");
    if (!cJSON_IsString(ssid) || !cJSON_IsString(pass) ||
        !strlen(ssid->valuestring) || strlen(ssid->valuestring) >= 32 ||
        strlen(pass->valuestring) < 8 || strlen(pass->valuestring) >= 64)
    {
        cJSON_Delete(payload);
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Check network settings");
    }
    nvs_handle_t nvs;
    esp_err_t ret = nvs_open("wifiCreds", NVS_READWRITE, &nvs);
    if (ret == ESP_OK)
    {
        ret = nvs_set_str(nvs, "ssid", ssid->valuestring);
        if (ret == ESP_OK)
            ret = nvs_set_str(nvs, "pass", pass->valuestring);
        if (ret == ESP_OK)
            ret = nvs_commit(nvs);
        nvs_close(nvs);
    }
    cJSON_Delete(payload);
    if (ret != ESP_OK)
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Settings failed");
    httpd_resp_set_type(req, "application/json");
    ret = httpd_resp_sendstr(req, "{\"saved\":true}");
    wifi_reset = true;
    xSemaphoreGive(Wifi_initSemaphore);
    return ret;
}

#include "beta_api.inc"
static esp_err_t config_url_handler(httpd_req_t *req)
{
    cJSON *o=cJSON_CreateObject();
    cJSON_AddStringToObject(o,"ssid","ssid");
    cJSON_AddStringToObject(o,"FWVersion",FIRMWARE_VERSION);
    cJSON_AddStringToObject(o,"Mac","MAC");
    return respond_json(req,o);
}
esp_err_t get_leaderkey_url_handler(httpd_req_t *req)
{
	ESP_LOGW("", "Free memory: %d bytes", esp_get_free_heap_size());

	ESP_LOGI(TAG, "HTTP GET LEADERKEY INFO --> /api/leaderkey");
	ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type"));

	int index = 0;
	cJSON *leaderkey_data = NULL;
	cJSON *leaderkey_name = NULL;
	cJSON *leaderkey_keycode = NULL;
	cJSON *leaderkey_sequence = NULL;

	cJSON *leaderkey_object = cJSON_CreateObject();
	if (leaderkey_object == NULL)
	{
		// return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");

		const char *err = cJSON_GetErrorPtr();
		if (err != NULL)
		{
			ESP_LOGE(TAG, "Error parsing json before %s", err);
			cJSON_Delete(leaderkey_object);
			httpd_resp_set_status(req, "500");
			httpd_resp_send(req, NULL, 0);
			return -1;
		}
	}

	cJSON *array = cJSON_CreateArray();
	if (array == NULL)
	{
		// return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");

		const char *err_ = cJSON_GetErrorPtr();
		if (err_ != NULL)
		{
			ESP_LOGE(TAG, "Error parsing json before %s", err_);
			cJSON_Delete(leaderkey_object);
			httpd_resp_set_status(req, "500");
			httpd_resp_send(req, NULL, 0);
			return -1;
		}
	}

	cJSON_AddItemToObject(leaderkey_object, "leaderkey", array);
	dd_leaderkey_lst_t dd_leaderkey_lst = nvs_get_leaderkey_lst();
	for (index = 0; index < dd_leaderkey_lst.size; ++index)
	{
		leaderkey_data = cJSON_CreateObject();
		if (leaderkey_data == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToArray(array, leaderkey_data);

		leaderkey_name = cJSON_CreateString((dd_leaderkey_lst.item[index].name));
		if (leaderkey_name == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(leaderkey_data, "name", leaderkey_name);

		leaderkey_keycode = cJSON_CreateNumber(dd_leaderkey_lst.item[index].keycode);
		if (leaderkey_keycode == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(leaderkey_data, "keycode", leaderkey_keycode);

		leaderkey_sequence = cJSON_CreateArray();
		if (leaderkey_sequence == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(leaderkey_data, "sequence", leaderkey_sequence);
		for (int i = 0; i < dd_leaderkey_lst.item[index].sequence_len; i++)
		{
			cJSON_AddItemToArray(leaderkey_sequence, cJSON_CreateNumber(dd_leaderkey_lst.item[index].sequence[i]));
		}
	}

	char *string = NULL;
	// string = malloc(strlen(cJSON_Print(leaderkey_object)) + 1);
	string = cJSON_Print(leaderkey_object);
	if (string == NULL)
		return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");

	httpd_resp_set_type(req, "application/json");
	httpd_resp_sendstr(req, string);

	vPortFree(string);
	cJSON_Delete(leaderkey_object);

	return ESP_OK;
}

esp_err_t get_tapdance_url_handler(httpd_req_t *req)
{
	ESP_LOGI(TAG, "HTTP GET TAPDANCE INFO --> /api/tapdance");
	ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type"));

	ESP_LOGI("", "Free memory: %d bytes", esp_get_free_heap_size());

	int index = 0;
	cJSON *tapdance_data = NULL;
	cJSON *tapdance_name = NULL;
	cJSON *tapdance_keycode = NULL;
	cJSON *tapdance_tap_list = NULL;
	cJSON *tapdance_keycode_list = NULL;

	cJSON *tapdance_object = cJSON_CreateObject();
	if (tapdance_object == NULL)
	{
		const char *err = cJSON_GetErrorPtr();
		if (err != NULL)
		{
			ESP_LOGE(TAG, "Error parsing json before %s", err);
			cJSON_Delete(tapdance_object);
			httpd_resp_set_status(req, "500");
			httpd_resp_send(req, NULL, 0);
			return -1;
		}
	}

	cJSON *array = cJSON_CreateArray();
	if (array == NULL)
	{
		const char *err_ = cJSON_GetErrorPtr();
		if (err_ != NULL)
		{
			ESP_LOGE(TAG, "Error parsing json before %s", err_);
			cJSON_Delete(tapdance_object);
			httpd_resp_set_status(req, "500");
			httpd_resp_send(req, NULL, 0);
			return -1;
		}
	}

	cJSON_AddItemToObject(tapdance_object, "tapdance", array);

	dd_tapdance_lst_t dd_tapdance_lst = nvs_get_tapdance_lst();

	for (index = 0; index < dd_tapdance_lst.size; ++index)
	{
		tapdance_data = cJSON_CreateObject();
		if (tapdance_data == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToArray(array, tapdance_data);

		tapdance_name = cJSON_CreateString((dd_tapdance_lst.item[index].name));
		if (tapdance_name == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(tapdance_data, "name", tapdance_name);

		tapdance_keycode = cJSON_CreateNumber(dd_tapdance_lst.item[index].keycode);
		if (tapdance_keycode == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(tapdance_data, "keycode", tapdance_keycode);

		tapdance_keycode_list = cJSON_CreateArray();
		if (tapdance_keycode_list == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(tapdance_data, "keycode_list", tapdance_keycode_list);

		tapdance_tap_list = cJSON_CreateArray();
		if (tapdance_tap_list == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(tapdance_data, "tap_list", tapdance_tap_list);

		for (int i = 0; i < TAPDANCE_LEN; i++)
		{
			if (dd_tapdance_lst.item[index].keycode_list[i] == 0 ||
				dd_tapdance_lst.item[index].tap_list[i] == 0)
			{
				break;
			}
			cJSON_AddItemToArray(tapdance_keycode_list, cJSON_CreateNumber(dd_tapdance_lst.item[index].keycode_list[i]));
			cJSON_AddItemToArray(tapdance_tap_list, cJSON_CreateNumber(dd_tapdance_lst.item[index].tap_list[i]));
		}
	}

	char *string = NULL;
	// string = pvPortMalloc(strlen(cJSON_Print(tapdance_object)) + 1); //TODO: check if this is needed or not.
	string = cJSON_Print(tapdance_object);
	if (string == NULL)
		return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");

	httpd_resp_set_type(req, "application/json");
	httpd_resp_sendstr(req, string);

	vPortFree(string);
	cJSON_Delete(tapdance_object);

	return ESP_OK;
}

esp_err_t get_modtap_url_handler(httpd_req_t *req)
{
	ESP_LOGI(TAG, "HTTP GET MODTAP INFO --> /api/modtap");
	ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type"));

	ESP_LOGI("", "Free memory: %d bytes", esp_get_free_heap_size());

	int index = 0;
	cJSON *modtap_data = NULL;
	cJSON *modtap_name = NULL;
	cJSON *modtap_keycode = NULL;
	cJSON *modtap_keycode_short = NULL;
	cJSON *modtap_keycode_long = NULL;

	cJSON *modtap_object = cJSON_CreateObject();
	if (modtap_object == NULL)
	{
		const char *err = cJSON_GetErrorPtr();
		if (err != NULL)
		{
			ESP_LOGE(TAG, "Error parsing json before %s", err);
			cJSON_Delete(modtap_object);
			httpd_resp_set_status(req, "500");
			httpd_resp_send(req, NULL, 0);
			return -1;
		}
	}

	cJSON *array = cJSON_CreateArray();
	if (array == NULL)
	{
		const char *err_ = cJSON_GetErrorPtr();
		if (err_ != NULL)
		{
			ESP_LOGE(TAG, "Error parsing json before %s", err_);
			cJSON_Delete(modtap_object);
			httpd_resp_set_status(req, "500");
			httpd_resp_send(req, NULL, 0);
			return -1;
		}
	}

	dd_modtap_lst_t dd_modtap_lst = nvs_get_modtap_lst();

	cJSON_AddItemToObject(modtap_object, "modtap", array);

	for (index = 0; index < dd_modtap_lst.size; ++index)
	{
		modtap_data = cJSON_CreateObject();
		if (modtap_data == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToArray(array, modtap_data);

		modtap_name = cJSON_CreateString((dd_modtap_lst.item[index].name));
		if (modtap_name == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(modtap_data, "name", modtap_name);

		modtap_keycode = cJSON_CreateNumber(dd_modtap_lst.item[index].keycode);
		if (modtap_keycode == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(modtap_data, "keycode", modtap_keycode);

		modtap_keycode_short = cJSON_CreateNumber(dd_modtap_lst.item[index].keycode_short);
		if (modtap_keycode_short == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(modtap_data, "keycode_short", modtap_keycode_short);

		modtap_keycode_long = cJSON_CreateNumber(dd_modtap_lst.item[index].keycode_long);
		if (modtap_keycode_long == NULL)
			return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
		cJSON_AddItemToObject(modtap_data, "keycode_long", modtap_keycode_long);
	}

	char *string = NULL;
	// string = pvPortMalloc(strlen(cJSON_Print(modtap_object)) + 1); //TODO: check if this is needed or not.
	string = cJSON_Print(modtap_object);
	if (string == NULL)
		return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");

	httpd_resp_set_type(req, "application/json");
	httpd_resp_sendstr(req, string);

	vPortFree(string);
	cJSON_Delete(modtap_object);

	return ESP_OK;
}

// The editor travels inside the app so an app-only rollback restores the old UI.
static esp_err_t rest_common_get_handler(httpd_req_t *req)
{
    extern const uint8_t web[] asm("_binary_beta_web_bin_start");
    static const struct {const char *path, *type; size_t start,len; bool gzip;} files[]={
        #include "web_files.inc"
    };
    const char *path = req->uri;
    size_t len=strcspn(path,"?");
    if(len==1 || (!memchr(path,'.',len) && strncmp(path,"/api/",5))) {
        path="/index.html";
        len=strlen(path);
    }
    for(size_t i=0;i<sizeof(files)/sizeof(files[0]);++i){
        if(strlen(files[i].path)!=len || strncmp(files[i].path,path,len)) continue;
        if(files[i].gzip) httpd_resp_set_hdr(req,"Content-Encoding","gzip");
        httpd_resp_set_hdr(req,"Cache-Control","no-cache");
        httpd_resp_set_type(req,files[i].type);
        return httpd_resp_send(req,(const char*)web+files[i].start,files[i].len);
    }
    return httpd_resp_send_err(req,HTTPD_404_NOT_FOUND,"File not found");
}

static esp_err_t private_api(httpd_req_t *req)
{
    const httpd_uri_t *route=req->user_ctx;
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    if(!approved(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Sign in to the deck");
    return route->handler(req);
}

httpd_handle_t start_webserver(const char *base_path)
{
	REST_CHECK(base_path, "wrong base path", err);
	rest_server_context_t *rest_context = calloc(1, sizeof(rest_server_context_t));
	REST_CHECK(rest_context, "No memory for rest context", err);
	strlcpy(rest_context->base_path, base_path, sizeof(rest_context->base_path));

	httpd_handle_t server = NULL;
	httpd_config_t config = HTTPD_DEFAULT_CONFIG();
	config.max_uri_handlers = 32;
    config.lru_purge_enable=true;
	config.stack_size = 1024 * 14; // TODO: verify if its the correct size.
	config.uri_match_fn = httpd_uri_match_wildcard;

	// Start the httpd server
	// ESP_ERROR_CHECK(httpd_start(&server, &config));
	REST_CHECK(httpd_start(&server, &config) == ESP_OK, "Start server failed", err_start);

	ESP_LOGI(TAG, "Starting server on port: '%d'", config.server_port);

    static const httpd_uri_t endpoints[]={
        {.uri="/api/connect", .method=HTTP_POST, .handler=connect_url_handler},
        {.uri="/api/config", .method=HTTP_GET, .handler=config_url_handler},
        {.uri="/api/health", .method=HTTP_GET, .handler=health_api},
        {.uri="/api/pair", .method=HTTP_POST, .handler=pair_api},
        {.uri="/api/lock", .method=HTTP_POST, .handler=profile_api},
        {.uri="/api/test", .method=HTTP_POST, .handler=profile_api},
        {.uri="/api/profile", .method=HTTP_GET, .handler=profile_api},
        {.uri="/api/profile", .method=HTTP_POST, .handler=profile_api},
        {.uri="/api/profile", .method=HTTP_PUT, .handler=profile_api},
        {.uri="/api/undo", .method=HTTP_POST, .handler=profile_api},
        {.uri="/api/layers/restore", .method=HTTP_PUT, .handler=profile_api},
        {.uri="/api/led", .method=HTTP_GET, .handler=led_api},
        {.uri="/api/led", .method=HTTP_POST, .handler=led_api},
        {.uri="/api/led/preview", .method=HTTP_POST, .handler=led_api},
        {.uri="/api/proximity", .method=HTTP_GET, .handler=proximity_api},
        {.uri="/api/proximity", .method=HTTP_POST, .handler=proximity_api},
        {.uri="/api/layers/layer_names", .method=HTTP_GET, .handler=layer_names},
        {.uri="/api/layers", .method=HTTP_GET, .handler=layer_api},
        {.uri="/api/layers", .method=HTTP_DELETE, .handler=layer_api},
        {.uri="/api/layers", .method=HTTP_PUT, .handler=save_layer_api},
        {.uri="/api/layers", .method=HTTP_POST, .handler=save_layer_api},
        {.uri="/api/macros", .method=HTTP_GET, .handler=macro_api},
        {.uri="/api/macros", .method=HTTP_PUT, .handler=macro_api},
        {.uri="/api/macros", .method=HTTP_POST, .handler=macro_api},
        {.uri="/api/leaderkey", .method=HTTP_GET, .handler=get_leaderkey_url_handler},
        {.uri="/api/tapdance", .method=HTTP_GET, .handler=get_tapdance_url_handler},
        {.uri="/api/modtap", .method=HTTP_GET, .handler=get_modtap_url_handler},
    };
    for(size_t i=0;i<sizeof endpoints/sizeof endpoints[0];i++){
        httpd_uri_t route=endpoints[i];
        if(route.handler!=health_api && route.handler!=pair_api && route.handler!=config_url_handler){
            route.user_ctx=(void *)&endpoints[i];
            route.handler=private_api;
        }
        if(httpd_register_uri_handler(server,&route)!=ESP_OK){
            httpd_stop(server);
            goto err_start;
        }
    }
    /* URI handler for getting web server files */
	httpd_uri_t common_get_uri = {
		.uri = "/*",
		//.uri = "/esp-portal/*",
		.method = HTTP_GET,
		.handler = rest_common_get_handler,
		.user_ctx = rest_context};
	httpd_register_uri_handler(server, &common_get_uri);

	return server;
err_start:
	vPortFree(rest_context);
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
