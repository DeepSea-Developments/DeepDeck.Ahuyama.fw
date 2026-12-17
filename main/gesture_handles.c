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
#include "oled_tasks.h"
#include "esp_timer.h"
#include "input_gate.h"

TaskHandle_t xGesture;

static i2c_bus_handle_t sensor_bus;
static apds9960_handle_t apds9960;
static atomic_bool sensor_online, sensor_blocked;
static uint8_t clear_samples;
#ifdef DD_BENCH_USB
static atomic_uint last_proximity, stalled_fifo, sensor_failures;
#endif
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

bool gesture_blocked(void)
{
    return atomic_load(&sensor_blocked);
}
#ifdef DD_BENCH_USB
unsigned gesture_probe(void)
{
    return (unsigned)atomic_load(&last_proximity) | ((atomic_load(&stalled_fifo)&255)<<8)
        | ((atomic_load(&sensor_failures)&255)<<16) | (gesture_blocked()<<24);
}
#endif

static void sensor_offline(void)
{
#ifdef DD_BENCH_USB
    atomic_fetch_add(&sensor_failures,1);
#endif
    atomic_store(&sensor_blocked,false);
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
    // A stationary object can keep GVALID set indefinitely. Leave proximity
    // running on its own until the field clears, without dispatching old data.
    if (gesture_blocked()) {
        uint8_t sample;
        if (apds9960_try_proximity(apds9960,&sample)!=ESP_OK) {
            sensor_offline();
            return false;
        }
#ifdef DD_BENCH_USB
        atomic_store(&last_proximity,sample);
#endif
        clear_samples=sample<DEFAULT_GEXTH ? clear_samples+1 : 0;
        if (clear_samples>=2) {
            atomic_store(&sensor_blocked,false);
            sensor_start();
        }
        return false;
    }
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

// Only the gesture task owns this state. Other tasks invalidate pending work
// by advancing an epoch. A reconnect or a layer change away and back counts.
static dd_wave_state wave;
static atomic_uint knob_epoch;
static struct {
    unsigned input,profile,knob;
    bool menu,test,online;
    dd_wave_options options;
} context;

static uint32_t wave_now(void){return (uint32_t)(esp_timer_get_time()/1000);}
void gesture_knob(void){atomic_fetch_add(&knob_epoch,1);}

static void report_wave(dd_wave_event event)
{
    if(!event.status)return;
    if(context.test && dd_testing())dd_wave_log(event.status*100+event.first*10+event.last);
    if(event.status==WAVE_FIRST && context.options.feedback){
        static const char *const prompt[]={"","Return Up","Return Down","Return Left","Return Right"};
        oled_feedback(prompt[dd_opposite(event.first)],context.options.window);
    }else if(event.first && event.status!=WAVE_SIMPLE && context.options.feedback){
        oled_feedback(NULL,0);
    }
}

static bool sync_context(void)
{
    bool test=dd_testing(), menu=deepdeck_status==S_SETTINGS, online=gesture_online();
    unsigned input=dd_input_epoch(), knob=atomic_load(&knob_epoch);
    dd_wave_options options;
    unsigned profile=profile_waves(&options);
    if(input==context.input && profile==context.profile && knob==context.knob &&
       menu==context.menu && test==context.test && online==context.online)return true;
    if(wave.first)report_wave(dd_wave_finish(&wave,wave_now(),WAVE_CANCEL,0));
    // No return pass can cross a profile, mode, connection or input boundary.
    if(test!=context.test || !online || !options.compound)wave=(dd_wave_state){0};
    context.profile=profile;
    context.options=options;
    context.input=input;
    context.knob=knob;
    context.test=test;
    context.menu=menu;
    context.online=online;
    return false;
}

static void accept_pass(uint8_t direction,uint32_t now,bool synthetic)
{
    if(!direction || direction>GESTURE_SIZE || context.menu)return;
    bool captured=dd_input_test(26+direction);
    if(!sync_context() || context.test!=captured || (synthetic&&!captured))return;
    dd_wave_event event=dd_wave_pass(&wave,context.options,now,direction);
    report_wave(event);
    if(!synthetic && (event.status==WAVE_OK || event.status==WAVE_SIMPLE))rgb_input_activity();
    if(synthetic || captured || (event.status!=WAVE_OK && event.status!=WAVE_SIMPLE))return;
    dd_layer selected;
    profile_current(&selected);
    if(sync_context() && !dd_testing() && keyboard_q)
        gesture_command(event.first,selected.gesture_map);
}

#ifdef DD_BENCH_USB
static atomic_uint simulated;
bool gesture_simulate(unsigned direction)
{
    if(!dd_testing() || direction<1 || direction>GESTURE_SIZE)return false;
    unsigned empty=0;
    unsigned command=(dd_input_epoch()<<3)|direction;
    return atomic_compare_exchange_strong(&simulated,&empty,command);
}
#endif

void gesture_tick(void)
{
    // A queued interrupt can predate an input boundary. Drain its FIFO without
    // issuing a shortcut even if the diagnostic gate has just closed.
    if(!sync_context() && context.online && !gpio_get_level(INTERRUPT_GPIO))
        apds9960_suppress_next_gesture();
    uint32_t now=wave_now();
    bool clear=false;
    if(wave.cooling && context.online){
        uint8_t proximity;
        if(apds9960_try_proximity(apds9960,&proximity)!=ESP_OK){
            sensor_offline();
            sync_context();
            return;
        }
        // This is deliberately independent of the user's display wake threshold.
        clear=proximity<12 && gpio_get_level(INTERRUPT_GPIO);
    }
    report_wave(dd_wave_tick(&wave,context.options,now,clear));
#ifdef DD_BENCH_USB
    unsigned command=atomic_exchange(&simulated,0);
    if(command && context.test && (command&~7u)==(context.input<<3))
        accept_pass(command&7,now,true);
#endif
}

void read_gesture(void)
{
    if(!gesture_online())return;
    bool unchanged=sync_context();
    static const uint8_t thresholds[]={65,50,35};
    apds_wave trace;
    esp_err_t result=apds9960_try_wave(apds9960,&trace,thresholds[context.options.sensitivity],context.options.compound);
    if(result==ESP_ERR_TIMEOUT && apds9960_enable_gesture_engine(apds9960,false)==ESP_OK){
        // Timeout here means two seconds of continuous samples, not an I2C error.
#ifdef DD_BENCH_USB
        atomic_fetch_add(&stalled_fifo,1);
#endif
        atomic_store(&sensor_blocked,true);
        clear_samples=0;
        wave=(dd_wave_state){0};
        return;
    }
    if(result!=ESP_OK){
        sensor_offline();
        sync_context();
        return;
    }
    if(!sync_context() || !unchanged || context.menu || !trace.first)return;
    screensaver_wake();
    uint32_t now=wave_now();
    accept_pass(trace.first,now-trace.elapsed,false);
    if(trace.second && sync_context())accept_pass(trace.second,now,false);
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
