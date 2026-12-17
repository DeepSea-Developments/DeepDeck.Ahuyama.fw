/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA 02110-1301, USA.
 *
 * Copyright 2018 Gal Zaidenstein.
 */

#ifndef KEYPRESS_HANDLES_C
#define KEYPRESS_HANDLES_C
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "keymap.c"
#include "matrix.h"
#include "hal_ble.h"
#include "oled_tasks.h"
#include "nvs_keymaps.h"
#include "nvs_funcs.h"
#include "plugin_manager.h"
#include "rgb_led.h"
#include "gesture_handles.h"
#include "esp_timer.h"

#include "keys.h"
#include "server_nvs.h"
#include "macro_lookup.h"

static const char *TAG = "KEY_PRESS";

#define TRUNC_SIZE 20
// The keyboard queue has three producers. Serialize all keyboard reports,
// including both halves of a transient action. Media and mouse use other queues.
#include <sys/lock.h>
#include "report.h"
static _lock_t held_lock;
static dd_held active_keys;

#ifdef DD_BENCH_USB
// A private queue and a separate held state for the self-test task only.
// Never copy real keyboard traffic to UART or forward test-only data to BLE.
static TaskHandle_t bench_owner;
static QueueHandle_t bench_reports;
static dd_held bench_held;
static bool fixture_mode(void) { return xTaskGetCurrentTaskHandle()==bench_owner; }
#define INPUT_STATE (fixture_mode() ? &bench_held : &active_keys)
#define INPUT_QUEUE (fixture_mode() ? bench_reports : keyboard_q)
#else
#define INPUT_STATE (&active_keys)
#define INPUT_QUEUE keyboard_q
#endif
#include "program_playback.inc"
static void dd_press_or_release(uint8_t pos, uint16_t action, bool down, uint8_t *report)
{
    if (pos >= MATRIX_ROWS * MATRIX_COLS) return;
    _lock_acquire(&held_lock);
    if(down && dd_trigger_program(action)){_lock_release(&held_lock);return;}
    dd_chord saved = INPUT_STATE->slot[pos];
    profile_read_begin();
    INPUT_STATE->slot[pos] = down ? dd_resolve(action, nvs_get_macros_lst()) : (dd_chord){0};
    profile_read_end();
    if (!dd_compose(INPUT_STATE, NULL, report))
    {
        // Never send a partial chord if there is no room.
        INPUT_STATE->slot[pos] = saved;
        dd_compose(INPUT_STATE, NULL, report);
    }
    // Never hold the report lock indefinitely if the transport is congested.
    QueueHandle_t queue = INPUT_QUEUE;
    if (queue && xQueueSend(queue, report, pdMS_TO_TICKS(10)) != pdPASS
        && queue == keyboard_q)
        dd_request_release();
    _lock_release(&held_lock);
}
void dd_keyboard_tap(uint16_t action)
{
    _lock_acquire(&held_lock);
    if(dd_trigger_program(action)){_lock_release(&held_lock);return;}
    profile_read_begin();
    dd_chord extra = dd_resolve(action, nvs_get_macros_lst());
    profile_read_end();
    uint8_t press[REPORT_LEN], release[REPORT_LEN];
    if (INPUT_QUEUE && extra.length && dd_compose(INPUT_STATE, &extra, press)
        && dd_compose(INPUT_STATE, NULL, release) && memcmp(press, release, REPORT_LEN)
        && uxQueueSpacesAvailable(INPUT_QUEUE) >= 2)
    {
        xQueueSend(INPUT_QUEUE, press, 0);
        xQueueSend(INPUT_QUEUE, release, 0);
    }
    _lock_release(&held_lock);
}


/*
 * Current state of the keymap,each cell will hold the location of the key in the key report,
 *if a key is not in the report it will be set to 0
 */

uint8_t KEY_STATE[MATRIX_ROWS][KEYMAP_COLS] = {0};
uint16_t led_status = 0;
uint8_t modifier = 0;
uint16_t keycode = 0;

// Sizing the report for N-key rollover
uint8_t current_report[REPORT_LEN] = {0};

// Array to send when releasing macros
uint8_t macro_release[3] = {0};

// Flag in order to know when to ignore layer change on layer hold
uint8_t layer_hold_flag = 0;
uint8_t prev_layout = 0;

// checking if a modifier key was pressed
uint16_t check_modifier(uint16_t key)
{

	uint8_t cur_mod = 0;
	// these are the modifier keys
	if ((KC_LCTRL <= key) && (key <= KC_RGUI))
	{
		cur_mod = (1 << (key - KC_LCTRL));
		return cur_mod;
	}
	return 0;
}

// checking if a led status key was pressed, returning current led status
uint16_t check_led_status(uint16_t key)
{

	switch (key)
	{
	case KC_NLCK:
		return 1;

	case KC_CAPS:
		return 2;

	case KC_SLCK:
		return 3;
	}
	return 0;
}

// what to do on a media key press
void media_control_send(uint16_t keycode)
{

	uint8_t media_state[2] = {0};
	if (keycode == KC_MEDIA_NEXT_TRACK)
	{
		media_state[1] = 10;
	}
	if (keycode == KC_MEDIA_PREV_TRACK)
	{
		media_state[1] = 11;
	}
	if (keycode == KC_MEDIA_STOP)
	{
		media_state[1] = 12;
	}
	if (keycode == KC_MEDIA_PLAY_PAUSE)
	{
		media_state[1] = 5;
	}
	if (keycode == KC_AUDIO_MUTE)
	{
		media_state[1] = 1;
	}
	if (keycode == KC_AUDIO_VOL_UP)
	{
		SET_BIT(media_state[0], 6);
	}
	if (keycode == KC_AUDIO_VOL_DOWN)
	{
		SET_BIT(media_state[0], 7);
	}

	if (xQueueSend(media_q, (void *)&media_state, (TickType_t)0) == pdTRUE) {
        const char *label = keycode==KC_AUDIO_VOL_UP ? "Volume +" :
            keycode==KC_AUDIO_VOL_DOWN ? "Volume -" :
            keycode==KC_AUDIO_MUTE ? "Mute toggle" : NULL;
        if(label)oled_feedback(label,650);
    }
}

void media_control_release(void)
{
	uint8_t media_state[2] = {0};
	xQueueSend(media_q, (void *)&media_state, (TickType_t)0);
}

#include "mouse_report.h"
_Static_assert(HID_MOUSE_IN_RPT_LEN==DD_MOUSE_BYTES,"Mouse report width");
static _lock_t mouse_lock;
static dd_mouse pointer;

static void mouse_action(unsigned pos, uint16_t action)
{
#ifdef DD_BENCH_USB
    if(fixture_mode())return;
#endif
    uint8_t reports[2][DD_MOUSE_BYTES];
    _lock_acquire(&mouse_lock);
    unsigned count=dd_mouse_event(&pointer,pos,action,reports);
    if(count && mouse_q){
        // All producers share this lock. Never enqueue half of a click.
        // If motion fills the queue, favor a physical button state change.
        if(count==1 && (!action || (action>=KC_MS_BTN1 && action<=KC_MS_BTN5)) &&
           !uxQueueSpacesAvailable(mouse_q))xQueueReset(mouse_q);
        if(uxQueueSpacesAvailable(mouse_q)>=count)
            for(unsigned i=0;i<count;i++)xQueueSend(mouse_q,reports[i],0);
    }
    _lock_release(&mouse_lock);
}

void dd_mouse_tap(uint16_t action)
{
    mouse_action(DD_MOUSE_TAP,action);
}

static void mouse_reset(void)
{
    uint8_t neutral[DD_MOUSE_BYTES]={0};
    _lock_acquire(&mouse_lock);
    memset(&pointer,0,sizeof pointer);
    if(mouse_q){xQueueReset(mouse_q);xQueueSend(mouse_q,neutral,0);}
    _lock_release(&mouse_lock);
}

// Matrix scanning always emits raw edges. The consumer reads position modes
// from one consistent layer snapshot and never queues a stale mode vector.
void keyboard_config(void) {}

// adjust current layer
void layer_adjust(uint16_t keycode)
{
    if (layer_hold_flag) return;
    if (keycode!=DEFAULT && keycode!=LOWER && keycode!=RAISE) return;
    profile_step(keycode==DEFAULT ? 0 : keycode==LOWER ? -1 : 1);
    if(layer_recieve_q) xQueueSend(layer_recieve_q,&current_layout,0);
    // The LED task observes layer changes without canceling an active preview.
}

#include "behavior_engine.h"

static dd_behavior_state pending_behavior;
static dd_behavior_bank definitions;
static uint32_t definition_epoch,behavior_input;
static uint16_t light_held,media_held;

static uint16_t choices;
static uint8_t next_hint;
static uint32_t hint_time;

static void show_choices(uint32_t now,unsigned duration)
{
    if(!choices){oled_feedback(NULL,0);return;}
    char message[19]="Leader";
    unsigned len=6;
    if(!(choices>>next_hint))next_hint=0;
    for(;next_hint<16 && len<18;next_hint++){
        if(!(choices&(1u<<next_hint)))continue;
        message[len++]=' ';
        message[len++]='0'+(next_hint+1)/10;
        message[len++]='0'+(next_hint+1)%10;
    }
    oled_feedback(message,duration);
    hint_time=now;
}

static void behavior_output(void *arg,dd_behavior_op op,unsigned pos,uint16_t action)
{
    if(op==BEH_HINT){
        choices=action;
        next_hint=0;
        show_choices(pending_behavior.leader_at,definitions.timeout);
        return;
    }
    if(dd_testing() || dd_input_epoch()!=behavior_input)return;
    if(op==BEH_UP || op==BEH_DOWN){
        dd_press_or_release(pos,action,op==BEH_DOWN,arg);
        return;
    }
    if(profile_waves(NULL)!=definition_epoch)return;
    if(action>=KC_MEDIA_NEXT_TRACK && action<=KC_AUDIO_VOL_DOWN){
        if(media_q && uxQueueSpacesAvailable(media_q)>=2){
            media_control_send(action);
            media_control_release();
        }
    }else dd_keyboard_tap(action);
}

static void behavior_reset(void)
{
    if(pending_behavior.candidates)oled_feedback(NULL,0);
    choices=0;
    pending_behavior=(dd_behavior_state){0};
    light_held=media_held=0;
}
static void behavior_sync(unsigned pos,uint16_t *code,uint8_t *report)
{
    uint32_t epoch=profile_behaviors(definition_epoch,&definitions,pos,code);
    if(epoch!=definition_epoch){
        dd_cancel_behaviors(&pending_behavior,behavior_output,report);
        definition_epoch=epoch;
    }
}
static uint32_t behavior_now(void){return (uint32_t)(esp_timer_get_time()/1000);}
static void behavior_idle(uint8_t *report)
{
    if(!pending_behavior.consumed && !pending_behavior.dance_index && !pending_behavior.candidates)return;
    if(dd_testing() || dd_input_epoch()!=behavior_input)return;
    behavior_sync(0,NULL,report);
    uint32_t now=behavior_now();
    dd_behavior_tick(&pending_behavior,&definitions,now,false,behavior_output,report);
    // The display fits four two-digit positions at a time. Cycle when more
    // are valid, retaining the original entry deadline.
    if(pending_behavior.candidates && now-hint_time>=400 && __builtin_popcount(choices)>4)
        show_choices(now,definitions.timeout-(now-pending_behavior.leader_at));
}

void keys_get_report_from_event(dd_layer *keymap,keys_event_struct_t e,uint8_t *report)
{
    if(e.key_pos>=MATRIX_ROWS*MATRIX_COLS || (e.event!=KEY_PRESSED && e.event!=KEY_RELEASED))return;
    unsigned pos=e.key_pos;
    uint16_t code=keymap->key_map[pos/MATRIX_COLS][pos%MATRIX_COLS];
    bool down=e.event==KEY_PRESSED;
#ifdef RGB_LEDS
    if(down)rgb_key_led_press(pos/MATRIX_COLS,pos%MATRIX_COLS);
#endif
    behavior_input=e.epoch;
    behavior_sync(pos,&code,report);
    if(dd_testing() || dd_input_epoch()!=e.epoch ||
       dd_behavior_key(&pending_behavior,&definitions,pos,code,down,behavior_now(),behavior_output,report) ||
       dd_input_epoch()!=e.epoch)return;
    if(dd_light_key(&light_held,pos,code,down)){
        if(down)rgb_shortcut(code);
        return;
    }
    if(down){
        if(code>=LAYER_ADJUST_MIN && code<LAYER_ADJUST_MAX)layer_adjust(code);
        else if(code>=KC_MS_UP && code<=KC_MS_ACCEL2)mouse_action(pos,code);
        else if(code>=KC_MEDIA_NEXT_TRACK && code<=KC_AUDIO_VOL_DOWN){
            media_held|=1u<<pos;
            media_control_send(code);
        }else dd_press_or_release(pos,code,true,report);
    }else{
        if(media_held&(1u<<pos)){
            media_held&=~(1u<<pos);
            media_control_release();
        }
        mouse_action(pos,0);
        dd_press_or_release(pos,code,false,report);
    }
}

#endif
