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

/**
 * @brief Send the current keyboard config based on the parameters and the selected layer.
 *
 */
void keyboard_config(void)
{
	keys_config_struct_t keys_config = {
		.mode_vector = {0},
		.general_mode = KEY_CONFIG_NORMAL_MODE,
		.interval_time = INTERVAL_TIMEOUT,
		.long_time = LONG_PRESS_TIMEOUT};

	dd_layer selected;
    profile_current(&selected);

	for (uint8_t i = 0; i < MATRIX_ROWS; i++)
	{
		for (uint8_t j = 0; j < MATRIX_COLS; j++)
		{
			uint16_t keycode = selected.key_map[i][j];

			if (keycode >= TAPDANCE_BASE_VAL && keycode < TAPDANCE_MAX_VAL)
			{
				keys_config.mode_vector[i * MATRIX_COLS + j] = MODE_V_TAPDANCE_ENABLE;
			}
			else if (keycode >= MODTAP_BASE_VAL && keycode < MODTAP_MAX_VAL)
			{
				keys_config.mode_vector[i * MATRIX_COLS + j] = MODE_V_MODTAP_ENABLE;
			}
		}
	}

	xQueueSend(keys_config_q, &keys_config, 0);
}

// adjust current layer
void layer_adjust(uint16_t keycode)
{
    if (layer_hold_flag) return;
    if (keycode!=DEFAULT && keycode!=LOWER && keycode!=RAISE) return;
    profile_step(keycode==DEFAULT ? 0 : keycode==LOWER ? -1 : 1);
    if(layer_recieve_q) xQueueSend(layer_recieve_q,&current_layout,0);
    // The LED task observes layer changes without canceling an active preview.
}

uint8_t matrix_prev_state[MATRIX_ROWS][MATRIX_COLS] = {0};

typedef enum
{
	/** Press event issued */
	NO_ITERATION = 0,
	TAPDANCE_ITERATION,
	MODTAP_ITERATION,
	LEADERKEY_ITERATION
} iteration_mode_t;

/**
 * @brief Finite state machine states for key hevaviour
 *
 */
typedef enum
{
	S_IDLE = 0,
	S_PRESSED,
	S_RELEASED,
	S_LONG_P,
	S_TAPDANCE
} keys_lk_fsm_t;

void keys_get_report_from_event(dd_layer *keymap, keys_event_struct_t key_event, uint8_t *report_state)
{
	// Send RGB notification on key changed.
	if (key_event.key_pos >= MATRIX_ROWS*MATRIX_COLS) return;
    uint8_t row = key_event.key_pos / MATRIX_COLS;
	uint8_t col = key_event.key_pos % MATRIX_COLS;

	iteration_mode_t iteration_type = NO_ITERATION;
	uint8_t iteration_times = 1; // Aux variable to iterate several times

#ifdef RGB_LEDS
	if (key_event.event == KEY_PRESSED) rgb_key_led_press(row, col);
#endif

	if (key_event.key_pos >= MATRIX_ROWS * MATRIX_COLS) return;
	keycode = keymap->key_map[row][col];

#ifdef DEBUG_REPORT // print the report
	printf("Keyboard Report complete: ");
	for (int i = 0; i < REPORT_LEN; i++)
	{
		printf("%02x ", report_state[i]);
	}
	printf("\n");
#endif

	// led_status = check_led_status(keycode); ----> ToDo: To be checked

	// Check if is on the special conditions (TAPDANCE, MODTAP, SEQUENCE_MACRO)
	// ToDo: verification of

	// Check if it is tapdance
	if ((keycode >= TAPDANCE_BASE_VAL) && (keycode <= TAPDANCE_MAX_VAL) && key_event.event == KEY_TAP_DANCE)
	{
		ESP_LOGE(TAG, "TAPDANCE EVENT with keycode %d", keycode);

		uint8_t found_flag = 0;
		// Check if specific tapdance is registered
		dd_tapdance tapdance_aux;

		dd_tapdance_lst_t dd_tapdance_lst = nvs_get_tapdance_lst();
		for (int i = 0; i < dd_tapdance_lst.size; i++)
		{
			if (dd_tapdance_lst.item[i].keycode == keycode)
			{
				tapdance_aux = dd_tapdance_lst.item[i];
				found_flag = 1;
				break;
				/* code */
			}
		}
		if (!found_flag)
		{
			keycode = KC_NO;
			return;
		}

		found_flag = 0;

		for (uint8_t i = 0; i < TAPDANCE_LEN; i++)
		{
			if (tapdance_aux.tap_list[i] == key_event.counter)
			{
				// Valid tapdance action. Set first the variables
				iteration_type = TAPDANCE_ITERATION;
				iteration_times = 2; // Just need 2 iterations. one for key set, other for key reset.
				// Change the keycode to desired action. Act as it was a single pressed event
				keycode = tapdance_aux.keycode_list[i];
				key_event.event = KEY_PRESSED;
				found_flag = 1;

				break;
			}
			else if (tapdance_aux.tap_list[i] == 0)
			{
				break;
			}
		}
		if (!found_flag)
		{
			keycode = KC_NO;
			return;
		}
		ESP_LOGE(TAG, "REDO TO TAPDANCE EVENT with keycode %d and iterations %d", keycode, iteration_times);
	}
	// Check if its modtap
	else if ((keycode >= MODTAP_BASE_VAL) && (keycode <= MODTAP_MAX_VAL))
	{
		ESP_LOGE(TAG, "MODTAP EVENT with keycode %d", keycode); // TODO: test

		uint8_t i;
		uint8_t found_f = 0;

		dd_modtap_lst_t dd_modtap_lst = nvs_get_modtap_lst();
		for (i = 0; i < dd_modtap_lst.size; i++)
		{
			if (dd_modtap_lst.item[i].keycode == keycode)
			{
				found_f = 1;
				break;
			}
		}
		if (found_f)
		{
			switch (key_event.event)
			{
			case KEY_MT_SHORT:
				iteration_type = MODTAP_ITERATION;
				iteration_times = 2; // Just need 2 iterations. one for key set, other for key reset.
				// Change the keycode to desired action. Act as it was a single pressed event
				keycode = dd_modtap_lst.item[i].keycode_short;
				key_event.event = KEY_PRESSED;
				break;
			case KEY_MT_LONG_TIMEOUT:
				keycode = dd_modtap_lst.item[i].keycode_long;
				;
				key_event.event = KEY_PRESSED;
				break;
			case KEY_MT_LONG:
				keycode = dd_modtap_lst.item[i].keycode_long;
				;
				key_event.event = KEY_RELEASED;
				break;

			default:
				ESP_LOGE(TAG, "Why am i here?");
				break;
			}
		}
		else
		{
			keycode = KC_NO;
		}
	}
	// Leader key is pressed. Will activate Leader key mode.
	else if (keycode == KC_LK)
	{
		if (key_event.event == KEY_RELEASED)
		{
			keys_config_struct_t lk_key_config;
			leaderkey_config_struct_init(&lk_key_config);

			xQueueSend(keys_config_q, &lk_key_config, 0);
			ESP_LOGW(TAG, "LEADER KEY config sent in queue. it should start now");
		}
		// Nothing elese to do here
		return;
	}
	
	else if (key_event.event == KEY_LEADER)
	{
		// TODO: Change
		// Init dummy events to be reviewed. ToDo take this into other place and NVS.
		// uint8_t dummy_sequences[3][LK_MAX_KEYS] = {{0, 1, 2, 3},
		// 										   {0, 5, 10, 15, 15},
		// 										   {12, 12, 13, 13, 14, 14, 15, 15}};
		// uint8_t dummy_sequences_len[3] = {4, 5, 8};
		// uint8_t dummy_seq_keycodes[3] = {KC_1, KC_2, KC_3};

		dd_leaderkey_lst_t dd_leaderkey_lst = nvs_get_leaderkey_lst();

		ESP_LOGW(TAG, "KEY_LEADER! leaderkey sequences number: %u", dd_leaderkey_lst.size);

		// Check if one sequence goes acording to the event done
		if (key_event.counter < LK_MAX_KEYS)
		{
			uint8_t sequence_found = 0;
			for (uint8_t i = 0; i < dd_leaderkey_lst.size; i++)
			{
				ESP_LOG_BUFFER_HEX_LEVEL(TAG, key_event.lk_seq_array, LK_MAX_KEYS, ESP_LOG_WARN);
				ESP_LOG_BUFFER_HEX_LEVEL(TAG, dd_leaderkey_lst.item[i].sequence, dd_leaderkey_lst.item[i].sequence_len, ESP_LOG_WARN);
				if (memcmp(key_event.lk_seq_array, dd_leaderkey_lst.item[i].sequence, dd_leaderkey_lst.item[i].sequence_len) == 0)
				{
					keycode = dd_leaderkey_lst.item[i].keycode;
					ESP_LOGW(TAG, "Sequence found! i: %d, keycode = %d", i, keycode);
					sequence_found = 1;
					break;
				}
			}
			if (sequence_found == 0)
			{
				keycode = KC_NO;
			}
		}

		// If so, start iteration mode on the keycode corresponding.
		iteration_type = LEADERKEY_ITERATION;
		iteration_times = 2; // Just need 2 iterations. one for key set, other for key reset.
		key_event.event = KEY_PRESSED;
	}

	// else
	// {
	// 	//Todo Add assert and error here!
	// 	ESP_LOGE(TAG,"Tapdance Action but no corresponding key. Should never arrive here!");
	// 	keycode = KC_NO;
	// }

	do
	{
		// First check the iterations and prepare if needed
		iteration_times--;
		if ((iteration_type == TAPDANCE_ITERATION || iteration_type == MODTAP_ITERATION || iteration_type == LEADERKEY_ITERATION) && iteration_times == 0)
		{
			key_event.event = KEY_RELEASED; // On the second iteration act as a key release.
		}

        static uint16_t light_held;
        if((key_event.event==KEY_PRESSED || key_event.event==KEY_RELEASED) &&
#ifdef DD_BENCH_USB
           !fixture_mode() &&
#endif
           dd_light_key(&light_held,key_event.key_pos,keycode,key_event.event==KEY_PRESSED)){
            if(key_event.event==KEY_PRESSED)rgb_shortcut(keycode);
            continue;
        }
		// Check whether state is pressed or unpressed
		// if pressed:
		if (key_event.event == KEY_PRESSED)
		{
			// Check if layer hold (ToDo)

			// Check if keycode is layer adjust
			if ((keycode >= LAYER_ADJUST_MIN) && (keycode < LAYER_ADJUST_MAX))
			{
				layer_adjust(keycode);
				keyboard_config();
				return;
			}

			// Review mouse actions
        	else if (keycode >= KC_MS_UP && keycode <= KC_MS_ACCEL2)
			{
				mouse_action(key_event.key_pos,keycode);
			}

			else if (keycode >= KC_MEDIA_NEXT_TRACK && keycode <= KC_AUDIO_VOL_DOWN)
				media_control_send(keycode);
			else
				dd_press_or_release(key_event.key_pos, keycode, true, report_state);
		}
		if (key_event.event == KEY_RELEASED)
		{
			if (keycode >= KC_MEDIA_NEXT_TRACK && keycode <= KC_AUDIO_VOL_DOWN)
				media_control_release();
			mouse_action(key_event.key_pos,0);
			dd_press_or_release(key_event.key_pos, keycode, false, report_state);
		}

		// While there are still iterations pending, add a delay
		if (iteration_times > 0)
		{
			vTaskDelay(pdMS_TO_TICKS(40));
		}

	} while (iteration_times > 0);

	// After doing the leaderkey, send the key configuration back to normal
	if (iteration_type == LEADERKEY_ITERATION)
	{
		keys_config_struct_t keys_config = {
			.mode_vector = {0},
			.general_mode = KEY_CONFIG_NORMAL_MODE,
			.interval_time = 150,
			.long_time = 500};

		keys_config.mode_vector[12] = MODE_V_TAPDANCE_ENABLE;
		keys_config.mode_vector[13] = MODE_V_MODTAP_ENABLE;
		keys_config.mode_vector[14] = MODE_V_MODTAP_ENABLE | MODE_V_LONG_P_SIMPLE;

		xQueueSend(keys_config_q, &keys_config, 0);
		ESP_LOGW(TAG, "LEADER KEY: Return to normal, dummy config");
		// Nothing elese to do here
		return;
	}
}

#endif
