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
#include "freertos/timers.h"
// HID Ble functions
#include "hal_ble.h"
#include "keypress_handles.h"
#include "keyboard_config.h"
#include "server_nvs.h"
#include "macro_lookup.h"
#include "deepdeck_tasks.h"

TaskHandle_t xGesture;

i2c_bus_handle_t i2c_bus = NULL;
apds9960_handle_t apds9960 = NULL;
TimerHandle_t xTimer;
int timerID = 1;
bool flag = false;

///////////////////////////////////
void vTimerCallback(TimerHandle_t pxTimer)
{
	//	ESP_LOGI(".", "vTimerCallback");
	flag = true;
}

//////////////////////////////////
esp_err_t set_timer(void)
{
	xTimer = xTimerCreate("Timer",				// Just a text name, not used by the kernel.
						  (pdMS_TO_TICKS(750)), // The timer period in ticks.
						  pdFALSE,				// pdTRUE The timers will auto-reload themselves when they expire.
						  (void *)timerID,		// Assign each timer a unique id equal to its array index.
						  vTimerCallback		// Each timer calls the same callback when it expires.
	);

	if (xTimer == NULL)
	{
		ESP_LOGI(".", "The timer was not created");
		// The timer was not created.
	}
	else
	{
		// Start the timer.  No block time is specified, and even if one was
		// it would be ignored because the scheduler has not yet been
		// started.
		if (xTimerStart(xTimer, 0) != pdPASS)
		{
			ESP_LOGI(".", "The timer could not be set into the Active state");
			// The timer could not be set into the Active state.
		}
	}
	return ESP_OK;
}
///////////////////////////////////
void IRAM_ATTR gesture_isr_handler(void *arg)
{
	BaseType_t task_woken = pdFALSE;
	//	uint32_t gpio_num = (uint32_t) arg;
	//	gpio_intr_disable(gpio_num);

	xSemaphoreGiveFromISR(xSemaphore, &task_woken);

	if (task_woken)
		portYIELD_FROM_ISR();
}
///////////////////////////////////

/**
 * @brief i2c master initialization
 */
void apds9960_init(i2c_bus_handle_t *i2cbus)
{

	set_timer();
	config_interrup_pin();
	i2c_bus = *i2cbus;
	apds9960 = apds9960_create(i2c_bus, APDS9960_I2C_ADDRESS);

	apds9960_gesture_init(apds9960);
	proximity_wake_load();
}

void apds9960_deinit()
{
	apds9960_delete(&apds9960);
	i2c_bus_delete(&i2c_bus);
}

void apds9960_free()
{
	apds9960_gesture_init(apds9960);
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
	static bool armed = false;
	static uint8_t consecutive = 0;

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

	if (apds9960 == NULL)
	{
		return;
	}

	uint8_t proximity = apds9960_read_proximity(apds9960);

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

	//			ESP_LOGI("Gesture", "Read Gesture start .......");
	gesture = apds9960_read_gesture(apds9960);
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
		else
			dd_keyboard_tap(action);
	}

	vTaskDelay(5 / portTICK_PERIOD_MS);
}

////Config Interrup PIN
void config_interrup_pin(void)
{

	gpio_num_t interrupt_pin = (gpio_num_t)INTERRUPT_GPIO;
	gpio_config_t io_conf;
	io_conf.intr_type = GPIO_INTR_NEGEDGE; // GPIO_INTR_ANYEDGE;//
	io_conf.pin_bit_mask = (1ULL << INTERRUPT_GPIO);
	io_conf.mode = GPIO_MODE_INPUT;
	io_conf.pull_up_en = GPIO_PULLUP_ENABLE; // (gpio_pullup_t) 0;
	io_conf.pull_down_en = (gpio_pulldown_t)0;
	gpio_config(&io_conf);

	// install gpio isr service
	gpio_install_isr_service(ESP_INTR_FLAG_DEFAULT);
	// hook isr handler for specific gpio pin
	gpio_isr_handler_add(interrupt_pin, gesture_isr_handler,
						 (void *)interrupt_pin);
}

void disable_interrup_pin(void)
{
	gpio_num_t interrupt_pin = (gpio_num_t)INTERRUPT_GPIO;
	// zero-initialize the config structure.
	gpio_config_t io_conf = {};
	// disable interrupt
	io_conf.intr_type = GPIO_INTR_DISABLE;
	// set as output mode
	io_conf.mode = GPIO_MODE_DEF_DISABLE;
	// bit mask of the pins that you want to set,e.g.GPIO18/19
	io_conf.pin_bit_mask = (1ULL << INTERRUPT_GPIO);
	// disable pull-down mode
	io_conf.pull_down_en = 0;
	// disable pull-up mode
	io_conf.pull_up_en = 0;
	// configure GPIO with the given settings
	gpio_config(&io_conf);
	gpio_isr_handler_remove(interrupt_pin);
	gpio_uninstall_isr_service();
}
