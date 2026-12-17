#pragma once
#include <stdbool.h>

#define EXAMPLE_ESP_WIFI_SSID "AHUYAMA"
#define EXAMPLE_ESP_WIFI_PASS "DeepDeck"
#define EXAMPLE_ESP_WIFI_CHANNEL 11
#define EXAMPLE_MAX_STA_CONN 4


// Only hotspot details are shown in the on-device setup flow.
bool dd_setup_active(void);
bool dd_setup_available(void);
bool dd_setup_control(bool open);
void dd_setup_activity(void);
