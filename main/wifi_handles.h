#pragma once
#include "wifi_setup.h"
#include "cJSON.h"
#include <stdbool.h>
void wifiInit(void *params);
#ifdef DEEPDECK_USB_SETUP
bool dd_wifi_stage_usb(const char *ssid, const char *password);
#endif
void dd_wifi_info(cJSON *o);
bool dd_wifi_scan(void);
bool dd_wifi_try(const char *ssid, const char *password);
bool dd_wifi_forget(const char *ssid, bool *switching);
bool dd_wifi_rename(const char *host);
void dd_wifi_display(char *ssid, char *ip, char *host);
