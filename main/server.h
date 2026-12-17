/**
 * @file server.h
 * @author Mauro (mauriciop@dsd.dev)
 * @brief 
 * @version 0.1
 * @date April 2023
 * 
 * @copyright Copyright (c) 2022
 * 
 */
#ifndef SERVER_H
#define SERVER_H

#include "esp_netif.h"
// #include <esp_http_server.h>
#include "esp_http_server.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "rgb_led.h"
#include "keyboard_config.h"

#define MAX_APs 20
#define FILE_PATH_MAX (ESP_VFS_PATH_MAX + 128)
#define SCRATCH_BUFSIZE (1024)


extern bool myflag;
extern bool wifi_reset;
extern bool wifi_connected;
extern bool wifi_ap_mode;

#define CONFIG_EXAMPLE_WEB_MOUNT_POINT "/spiffs"

void stop_webserver(httpd_handle_t server);
httpd_handle_t start_webserver(const char *base_path);
#endif
