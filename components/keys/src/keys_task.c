/**
 * @file keys.c
 * @author ElectroNick (nick@dsd.dev)
 * @brief Component Freertos integration of the keys component.
 * @date 2023-10-19
 * @copyright Copyright (c) 2023
 *
 * MIT License
 * Copyright (c) 2023
 *
 * DeepDeck, a product by DeepSea Developments.
 * More info on DeepDeck @ www.deepdeck.co
 * DeepseaDev.com
 *
 */

#include <stdlib.h>

#include "keys.h"
#include "input_gate.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"

#include "keyboard_config.h"
#include "esp_log.h"
#include "esp_timer.h"


QueueHandle_t keys_q;
QueueHandle_t keys_config_q;

static uint32_t scan_epoch;

static void key_event_to_queue(keys_event_struct_t event)
{
    if (!keys_q || scan_epoch != dd_input_epoch()) return;
    event.epoch = scan_epoch;
    if (xQueueSend(keys_q, &event, 0) != pdPASS) {
        // A lost edge could be a release. Invalidate the whole burst, including
        // any stale event already dequeued, and let the consumer send neutral.
        dd_request_release();
        xQueueReset(keys_q);
    }
}

static void scan_keys(keys_config_struct_t *config)
{
    // Expire a diagnostic session even with no input, before tagging new keys.
    (void)dd_testing();
    uint32_t current = dd_input_epoch();
    config->reset_pending = current != scan_epoch;
    if (config->reset_pending) {
        config->general_mode = KEY_CONFIG_NORMAL_MODE;
        // Only this task produces events. Make room for the first new press
        // even if the previous session left a full queue behind.
        if (keys_q) xQueueReset(keys_q);
    }
    scan_epoch = current;
    scan_matrix(*config, key_event_to_queue);
}

void keys_task(void *pvParameters)
{
    keys_config_struct_t keys_config = {
        .mode_vector = {0},
        .general_mode = KEY_CONFIG_NORMAL_MODE,
        .interval_time = 150,
        .long_time = 500
    };

    while (1)
    {
        if (keys_config_q) xQueueReceive(keys_config_q, &keys_config, 0);
        scan_keys(&keys_config);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void init_keys_task(void)
{
    // Init the keys queue
    keys_q = xQueueCreate(KEYS_Q_SIZE, sizeof(keys_event_struct_t));

    keys_config_q = xQueueCreate(KEYS_CONFIG_Q_SIZE, sizeof(keys_config_struct_t));
    matrix_setup();
    xTaskCreate(keys_task, "Keys task", MEM_ENCODER_TASK, NULL, PRIOR_ENCODER_TASK, NULL);
	ESP_LOGI("Keys task", "initialized");

}
