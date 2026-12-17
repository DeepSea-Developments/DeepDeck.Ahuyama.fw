/*
 * gesture_test.c
 *
 *  Created on: Feb 4, 2023
 *      Author: mauro
 */

// Copyright 2015-2016 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
#include "gesture_handles.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <stdatomic.h>
// HID Ble functions
#include "hal_ble.h"
#include "keypress_handles.h"
#include "keyboard_config.h"
#include "server_nvs.h"
#include "macro_lookup.h"
#include "deepdeck_tasks.h"
#include "menu.h"

TaskHandle_t xGesture;

static i2c_bus_handle_t sensor_bus;
static apds9960_handle_t apds9960;
static atomic_bool sensor_online;
static TickType_t sensor_last_check;
static bool interrupt_ready, armed;
static uint8_t consecutive;

static void IRAM_ATTR gesture_isr_handler(void *arg)
{
	BaseType_t task_woken = pdFALSE;
	xSemaphoreGiveFromISR(xSemaphore, &task_woken);
	if (task_woken) portYIELD_FROM_ISR();
}

static bool config_interrupt(void)
{
	gpio_config_t config = {
		.intr_type = GPIO_INTR_NEGEDGE,
		.pin_bit_mask = 1ULL << INTERRUPT_GPIO,
		.mode = GPIO_MODE_INPUT,
		.pull_up_en = GPIO_PULLUP_ENABLE,
	};
	if (gpio_config(&config) != ESP_OK) return false;
	esp_err_t ret = gpio_install_isr_service(ESP_INTR_FLAG_DEFAULT);
	if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) return false;
	return gpio_isr_handler_add(INTERRUPT_GPIO, gesture_isr_handler, NULL) == ESP_OK;
}

bool gesture_online(void)
{
	return atomic_load(&sensor_online);
}

static void sensor_offline(void)
{
	atomic_store(&sensor_online, false);
	sensor_last_check = xTaskGetTickCount();
	armed = false;
	consecutive = 0;
}

static void sensor_start(void)
{
	if (!apds9960 && sensor_bus)
		apds9960 = apds9960_create(sensor_bus, APDS9960_I2C_ADDRESS);
	if (!xSemaphore) xSemaphore = xSemaphoreCreateBinary();
	if (!interrupt_ready && xSemaphore) interrupt_ready = config_interrupt();
	if (!interrupt_ready || !apds9960 || apds9960_gesture_init(apds9960) != ESP_OK) {
		sensor_offline();
		return;
	}
	// Discard any edge from before the reconfiguration.
	xSemaphoreTake(xSemaphore, 0);
	// A pending active-low IRQ may not generate another edge. Drain its
	// FIFO without dispatching input that predates the recovery.
	if (!gpio_get_level(INTERRUPT_GPIO)) {
		apds9960_suppress_next_gesture();
		xSemaphoreGive(xSemaphore);
	}
	sensor_last_check = xTaskGetTickCount();
	atomic_store(&sensor_online, true);
}

void apds9960_init(i2c_bus_handle_t *i2cbus)
{
	sensor_bus = *i2cbus;
#ifdef PROXIMITY_WAKE
	proximity_wake_load();
#endif
	sensor_start();
}

bool gesture_service(void)
{
	TickType_t now = xTaskGetTickCount();
	if (now - sensor_last_check >= pdMS_TO_TICKS(1000)) {
		sensor_last_check = now;
		if (!gesture_online()) sensor_start();
		else if (!apds9960_gesture_ready(apds9960)) sensor_offline();
	}
	return gesture_online();
}

#ifdef PROXIMITY_WAKE
/* Runtime settings. Seeded from keyboard_config.h, overridden by NVS at startup,
 * and adjustable over the API - the useful threshold depends on the sensor's
 * crosstalk, which varies with the cover it sits behind, so it is not something
 * a compiled-in constant can get right for every unit. */
static bool proximity_enabled = true;
static uint8_t proximity_threshold = PROXIMITY_WAKE_THRESHOLD;

void proximity_wake_set(bool enabled, uint8_t threshold)
{
	proximity_enabled = enabled;

	/* 0 would wake on the noise floor and never let the panel blank at all. */
	if (threshold > 0)
	{
		proximity_threshold = threshold;
	}

	ESP_LOGI("Proximity", "wake %s, threshold %u",
			 proximity_enabled ? "on" : "off", proximity_threshold);
}

void proximity_wake_get(bool *enabled, uint8_t *threshold)
{
	if (enabled != NULL)
	{
		*enabled = proximity_enabled;
	}
	if (threshold != NULL)
	{
		*threshold = proximity_threshold;
	}
}

void proximity_wake_load(void)
{
	nvs_load_proximity_wake(&proximity_enabled, &proximity_threshold);
	ESP_LOGI("Proximity", "wake %s, threshold %u",
			 proximity_enabled ? "on" : "off", proximity_threshold);
}

void gesture_proximity_wake_check(void)
{
	/* Not armed until proximity has been seen BELOW the threshold at least once
	 * since the panel blanked. Without this, anything already sitting in front
	 * of the sensor when the screensaver kicks in - a hand still resting there,
	 * a mug, a stack of paper - would wake the screen again immediately and go
	 * on doing it forever, so the screensaver could never take effect.
	 *
	 * It also means no baseline tracking is needed: something parked in front of
	 * the sensor simply never arms, and is ignored until it moves away. */

	if (!proximity_enabled)
	{
		return;
	}

	if (!screensaver_is_blanked())
	{
		/* Awake: nothing to do, and nothing sampled. Reset so the next blank
		 * starts from a known state. */
		armed = false;
		consecutive = 0;
		return;
	}

	uint8_t proximity;
	if (!gesture_online()) return;
	if (apds9960_try_proximity(apds9960, &proximity) != ESP_OK) {
		sensor_offline();
		return;
	}

#ifdef PROXIMITY_WAKE_DEBUG
	/* TEMPORARY. Quiet on an empty desk, since idle sits at 0-2. */
	if (proximity >= PROXIMITY_WAKE_DEBUG)
	{
		ESP_LOGI("Proximity", "ramp %u (threshold %u, armed %d)",
				 proximity, proximity_threshold, (int)armed);
	}
#endif

	if (proximity < proximity_threshold)
	{
		armed = true;
		consecutive = 0;
		return;
	}

	if (!armed)
	{
		return;
	}

	/* Two consecutive samples, so a single noisy reading cannot wake the panel. */
	if (++consecutive < 2)
	{
		return;
	}

	ESP_LOGI("Proximity", "proximity %u, waking the screen", proximity);
	armed = false;
	consecutive = 0;

	/* Note this deliberately does NOT run gesture_command() - approaching is not
	 * input, it just means "look alive". Nothing is typed. */
	screensaver_wake();
}
#endif /* PROXIMITY_WAKE */

void read_gesture()
{
	uint8_t gesture = 0;

	if (!gesture_online()) return;
	bool in_menu = deepdeck_status == S_SETTINGS;
	if (apds9960_try_gesture(apds9960, &gesture) != ESP_OK) {
		sensor_offline();
		return;
	}
	if (in_menu || deepdeck_status == S_SETTINGS || !keyboard_q || !joystick_q) return;
	if (gesture != APDS9960_NONE)
	{
		screensaver_wake();
		if (gesture == APDS9960_DOWN)
		{
			ESP_LOGD("Gesture", "_DOWN");
		}
		else if (gesture == APDS9960_UP)
		{
			ESP_LOGD("Gesture", "_UP");
		}
		else if (gesture == APDS9960_LEFT)
		{
			ESP_LOGD("Gesture", "_LEFT");
		}
		else if (gesture == APDS9960_RIGHT)
		{
			ESP_LOGD("Gesture", "_RIGHT");
		}
		else if (gesture == APDS9960_FAR)
		{
			ESP_LOGD("Gesture", "_FAR");
		}
		else if (gesture == APDS9960_NEAR)
		{
			ESP_LOGD("Gesture", "_NEAR");
		}

		dd_layer selected; profile_current(&selected);
		if (!dd_input_test(26+gesture)) gesture_command(gesture,
						selected.gesture_map);
	}
	else
	{
		// ESP_LOGD("Gesture", "_NONE");
	}
}

// How to process gesture activity
void gesture_command(uint8_t command, uint16_t gesture_commands[GESTURE_SIZE])
{
	uint16_t action;

	if (command != 0 && command <= GESTURE_SIZE)
	{
		action = gesture_commands[command - 1]; // Have to substract 1 as IDLE is the state 0.

		// checking for layer adjust keycodes
		if ((action >= LAYER_ADJUST_MIN) && (action < LAYER_ADJUST_MAX))
		{
			ESP_LOGI("gesture", "Layer Adjust: %d", action);
			layer_adjust(action);
			// continue;
		}

		else if (action >= KC_MEDIA_NEXT_TRACK && action <= KC_MEDIA_REWIND)
		{
			media_control_send(action);
			media_control_release();
		}
		else if (action >= KC_MS_UP && action <= KC_MS_ACCEL2)
			dd_mouse_tap(action);
		else if (dd_is_light(action))
			rgb_shortcut(action);
		else
			dd_keyboard_tap(action);
	}

	vTaskDelay(5 / portTICK_PERIOD_MS);
}
