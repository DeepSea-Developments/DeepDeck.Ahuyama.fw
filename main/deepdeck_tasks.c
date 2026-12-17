#include "esp_timer.h"
/**
 * @file deepdeck_tasks.c
 * @author ElectroNick (nick@dsd.dev)
 * @brief source file of the deepdeck tasks
 * @version 0.1
 * @date 2022-12-08
 *
 * @copyright Copyright (c) 2022
 *
 */

#include "deepdeck_tasks.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_sleep.h"

// MK32 functions
#include "keypress_handles.c"
#include "battery_monitor.h"
#include "nvs_funcs.h"

#include "esp_err.h"

#include "rotary_encoder.h"
#include "rgb_led.h"
#include "menu.h"

// HID Ble functions
#include "hal_ble.h"

#include "keycode_conv.h"

#include "gesture_handles.h"
#include "keys.h"
#include "server_nvs.h"

// static const char *TAG = "KeyReport";

// #define TRUNC_SIZE 20
#define USEC_TO_SEC 1000000
#define SEC_TO_MIN 60

#ifdef OLED_ENABLE
TaskHandle_t xOledTask;
#endif

TaskHandle_t xKeyreportTask;
volatile deepdeck_status_t deepdeck_status = S_NORMAL;

// extern SemaphoreHandle_t xSemaphore;

/**
 * @todo look a better way to handle the deepsleep flag.
 *
 */
bool DEEP_SLEEP = true; // flag to check if we need to go to deep sleep

/**
 * @brief Idle seconds before the OLED is blanked. 0 disables the screensaver.
 *
 * Seeded from SCREENSAVER_SECS, overwritten at boot with whatever is in NVS,
 * and changed at runtime from the OLED menu.
 */
#ifdef SCREENSAVER_SECS
uint16_t screensaver_timeout_sec = SCREENSAVER_SECS;
#else
uint16_t screensaver_timeout_sec = 0;
#endif

/** @brief Set by every input handler to tell the screensaver task "not idle". */
static volatile bool screensaver_activity = true;

void screensaver_notify_activity(void)
{
	screensaver_activity = true;
}

bool screensaver_is_blanked(void)
{
	return deepdeck_status == S_SCREENSAVER;
}

bool screensaver_wake(void)
{
	screensaver_notify_activity();

	if (deepdeck_status == S_SCREENSAVER)
	{
		deepdeck_status = S_NORMAL;
		return true;
	}

	return false;
}

void screensaver_set_timeout_sec(uint16_t seconds)
{
	screensaver_timeout_sec = seconds;
	screensaver_notify_activity();

	// Turning the screensaver off while the screen is already blanked has to
	// bring it back, otherwise nothing would ever un-blank it again.
	if (seconds == 0 && deepdeck_status == S_SCREENSAVER)
	{
		deepdeck_status = S_NORMAL;
	}
}

uint16_t screensaver_get_timeout_sec(void)
{
	return screensaver_timeout_sec;
}

void oled_task(void *pvParameters)
{
	deepdeck_status = S_NORMAL; // sSet the status of the screen.
	bool redraw = true;
	bool oled_powered_down = false;

	while (1)
	{
		bool was_online = oled_online();
		if (!oled_service(deepdeck_status == S_SCREENSAVER)) {
			// Never trap controls in an invisible settings menu.
			if (deepdeck_status == S_SETTINGS) deepdeck_status = S_NORMAL;
			redraw = true;
			vTaskDelay(pdMS_TO_TICKS(100));
			continue;
		}
		if (!was_online) {
			redraw = true;
			oled_powered_down = deepdeck_status == S_SCREENSAVER;
		}
		// The panel has to be awake before anything is drawn, whichever state
		// we are moving into - the menu and the "waiting for connection" screen
		// are just as invisible on a powered down OLED as the normal view.
		// Only the S_SCREENSAVER case below powers it back down.
		if (oled_powered_down && deepdeck_status != S_SCREENSAVER)
		{
			u8g2_SetPowerSave(&u8g2, 0);
			oled_powered_down = false;
			redraw = true;
		}

		switch (deepdeck_status)
		{
		case S_NORMAL: // Normal mode, showing the keys
			if (dd_pair_code() || dd_testing()) {
                char message[24];
                if(dd_testing())snprintf(message,sizeof message,"Input %02u",dd_test_event()&63u);
                else snprintf(message,sizeof message,"%06u",dd_pair_code());
                u8g2_ClearBuffer(&u8g2);
                u8g2_SetFont(&u8g2,u8g2_font_5x7_tf);
                u8g2_DrawStr(&u8g2,1,10,dd_testing()?"Testing / HID paused":"DeepDeck edit code");
                u8g2_SetFont(&u8g2,u8g2_font_courB18_tf);
                u8g2_DrawStr(&u8g2,1,42,message);
                u8g2_SendBuffer(&u8g2);
                redraw=true;
            }
            else
            {
                bool connected = halBLEIsConnected();
                if (!connected) DEEP_SLEEP = false;
                oled_dashboard(connected,redraw);
                redraw = false;
            }
			break;
		case S_SETTINGS: // Settings mode, showing the internal menu
			vTaskDelay(pdMS_TO_TICKS(200));
            menu_init(); // Discard the second long press that opened settings.

			menu_screen();
            dd_request_release();
			redraw = true;

			deepdeck_status = S_NORMAL;
			break;
		case S_SCREENSAVER:
			// Power the panel down once, not on every pass of the loop - each
			// call is an I2C transaction on the bus shared with the gesture sensor.
			if (oled_powered_down == false)
			{
				u8g2_SetPowerSave(&u8g2, 1);
				oled_powered_down = true;
			}
			break;
		}
		vTaskDelay(pdMS_TO_TICKS(100));
	}
}

void gesture_task(void *pvParameters)
{

	while (true)
	{

		bool sensor_ok=gesture_service();
		gesture_tick();
		if (!sensor_ok) {
			vTaskDelay(pdMS_TO_TICKS(100));
			continue;
		}
		if (xSemaphoreTake(xSemaphore, 10) == pdTRUE)
		{

			// Drain the sensor in the menu too, but never issue a shortcut.
			vTaskDelay(pdMS_TO_TICKS(10));
			read_gesture();
		}
		else
		{
#ifdef PROXIMITY_WAKE
			/* Roughly every 70ms. Each pass of this loop is about 35ms, and
			 * the check itself does nothing unless the panel is blanked - at
			 * which point the OLED is powered down and not using the I2C bus,
			 * so this contends with nothing. Polling faster costs nothing real
			 * and shortens the delay before the screen comes back. */
			static uint8_t proximity_tick = 0;

			if (++proximity_tick >= 2)
			{
				proximity_tick = 0;
				gesture_proximity_wake_check();
			}
#endif
			vTaskDelay(pdMS_TO_TICKS(10));
		}

		vTaskDelay(pdMS_TO_TICKS(10));
	}
}

void battery_reports(void *pvParameters)
{
	// uint8_t past_battery_report[1] = { 0 };

	while (1)
	{
		uint32_t bat_level = get_battery_level();
		// if battery level is above 100, we're charging
		if (bat_level > 100)
		{
			bat_level = 100;
			// if charging, do not enter deepsleep
			DEEP_SLEEP = false;
		}
		void *pReport = (void *)&bat_level;

		ESP_LOGI("Battery Monitor", "battery level %d", bat_level);
		if (BLE_EN == 1)
		{
			xQueueSend(battery_q, pReport, (TickType_t)0);
		}
		if (input_str_q != NULL)
		{
			xQueueSend(input_str_q, pReport, (TickType_t)0);
		}
		vTaskDelay(60 * 1000 / portTICK_PERIOD_MS);
	}
}

#ifdef DD_BENCH_USB
#include "bench_usb.inc"
#endif
static void process_key_events(uint8_t report_state[REPORT_LEN])
{
    // One full sweep per pass keeps up with a simultaneous matrix change.
    // The hard limit also prevents a busy producer starving the other tasks.
    for (unsigned n = 0; n < MATRIX_ROWS * MATRIX_COLS; ++n) {
        keys_event_struct_t key_event;
        bool queued = keys_q && xQueueReceive(keys_q, &key_event, 0) == pdTRUE;
        if (dd_take_release()) {
            uint8_t neutral[REPORT_LEN]={0};
            _lock_acquire(&held_lock);
            memset(&active_keys,0,sizeof active_keys);
            if (keyboard_q) {
                xQueueReset(keyboard_q);
                xQueueSend(keyboard_q,neutral,0);
            }
            _lock_release(&held_lock);
            if (media_q) {xQueueReset(media_q);xQueueSend(media_q,neutral,0);}
            mouse_reset();
            behavior_reset();
        }
        if (!queued) break;
        if (key_event.epoch != dd_input_epoch() || deepdeck_status == S_SETTINGS) continue;
        bool down = key_event.event == KEY_PRESSED;
        if (down) screensaver_wake();
        if (dd_input_test(down ? key_event.key_pos + 1 : 0)) {
#ifdef RGB_LEDS
            if (down) rgb_key_led_press(key_event.key_pos / MATRIX_COLS, key_event.key_pos % MATRIX_COLS);
#endif
            continue;
        }
        if(dd_cancel_press(key_event.key_pos,down))continue;
        dd_layer selected;
        profile_current(&selected);
        // A test timeout or disconnect can race the profile read.
        if (key_event.epoch == dd_input_epoch())
            keys_get_report_from_event(&selected, key_event, report_state);
    }
}

uint32_t dd_playback_event(void)
{
    return __atomic_load_n(&program_event,__ATOMIC_ACQUIRE);
}

void main_task(void *pvParameters)
{
#ifdef DD_BENCH_USB
    xTaskCreate(bench_task, "fixture", 6144, NULL, 2, NULL);
#endif
    uint8_t report_state[REPORT_LEN] = {0};
    ESP_LOGI("MAIN_TASK", "INTO MAIN TASK");
    while (1) {
        process_key_events(report_state);
        behavior_idle(report_state);
        dd_program_tick(esp_timer_get_time(),deepdeck_status==S_NORMAL);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void rgb_leds_task(void *pvParameters)
{

	rgb_key_led_init();
    rgb_notification_led_init();
    rgb_mode_t initial;
    nvs_load_led_mode(&initial);
    if (!rgb_publish(&initial, false)) { ESP_LOGE("LED","No queue"); vTaskDelete(NULL); return; }
#ifdef DD_BENCH_USB
    atomic_store(&bench_rgb_task,xTaskGetCurrentTaskHandle());
#endif
    key_led_modes();
#ifdef DD_BENCH_USB
    atomic_store(&bench_rgb_task,NULL);
#endif
    vTaskDelete(NULL);
}
void encoder_report(void *pvParameters)
{
	uint8_t encoder1_status = 0;
	uint8_t encoder2_status = 0;
	uint8_t past_encoder1_state = 0;
	uint8_t past_encoder2_state = 0;

	rotary_encoder_t *encoder_a = NULL;
	rotary_encoder_t *encoder_b = NULL;

	//--------------------Start encoder 1---------------
	// Rotary encoder underlying device is represented by a PCNT unit in this example
	uint32_t pcnt_unit_a = 0;

	// Create rotary encoder instance
	rotary_encoder_config_t config_a =
		ROTARY_ENCODER_DEFAULT_CONFIG((rotary_encoder_dev_t)pcnt_unit_a, ENCODER1_A_PIN, ENCODER1_B_PIN, ENCODER1_S_PIN, ENCODER1_S_ACTIVE_LOW);
	ESP_ERROR_CHECK(rotary_encoder_new_ec11(&config_a, &encoder_a));

	// Filter out glitch (1us)
	ESP_ERROR_CHECK(encoder_a->set_glitch_filter(encoder_a, 1));

	// Start encoder
	ESP_ERROR_CHECK(encoder_a->start(encoder_a));

	//--------------------Start encoder 2---------------
	uint32_t pcnt_unit_b = 1;

	// Create rotary encoder instance
	rotary_encoder_config_t config_b =
		ROTARY_ENCODER_DEFAULT_CONFIG((rotary_encoder_dev_t)pcnt_unit_b, ENCODER2_A_PIN, ENCODER2_B_PIN, ENCODER2_S_PIN, ENCODER2_S_ACTIVE_LOW);
	ESP_ERROR_CHECK(rotary_encoder_new_ec11(&config_b, &encoder_b));

	// Filter out glitch (1us)
	ESP_ERROR_CHECK(encoder_b->set_glitch_filter(encoder_b, 1));

	// Start encoder
	ESP_ERROR_CHECK(encoder_b->start(encoder_b));

	while (1)
	{
		encoder1_status = encoder_state(encoder_a);

		if (encoder1_status != past_encoder1_state)
		{
			if (encoder1_status != ENC_IDLE) {gesture_knob();screensaver_wake();}
			// EEP_SLEEP = false;
			//  Check if both encoder are pushed, to enter settings mode.

			if (encoder1_status && dd_input_test(16+encoder1_status)) {
                // Identification mode never dispatches the mapped action.
            }
            else if (deepdeck_status == S_SETTINGS)
            {
                menu_command((encoder_state_t)encoder1_status,false);
			}
			else if (encoder1_status == ENC_BUT_LONG_PRESS && encoder_push_state(encoder_b))
			{
				// Enter Setting mode.
				deepdeck_status = S_SETTINGS;
                dd_request_release();
				ESP_LOGI("Encoder 1", "setting mode");
			}
			else
			{
				dd_layer selected; profile_current(&selected);
				encoder_command(encoder1_status,
								selected.left_encoder_map);
			}
			past_encoder1_state = encoder1_status;
		}

		encoder2_status = encoder_state(encoder_b);

		if (encoder2_status != past_encoder2_state)
		{
			if (encoder2_status != ENC_IDLE) {gesture_knob();screensaver_wake();}

			if (encoder2_status != ENC_IDLE)
			{
				ESP_LOGI("Encoder 2", "USED");
				apds9960_suppress_next_gesture();
			}

			DEEP_SLEEP = false;

			// Check if both encoder are pushed, to enter settings mode.
			if (encoder2_status && dd_input_test(21+encoder2_status)) {}
            else if (deepdeck_status == S_SETTINGS)menu_command((encoder_state_t)encoder2_status,true);
            else if (encoder2_status == ENC_BUT_LONG_PRESS && encoder_push_state(encoder_a))
			{
				// Enter Setting mode.
				deepdeck_status = S_SETTINGS;
                dd_request_release();
				ESP_LOGI("Encoder 2", "setting mode");
			}
			else
			{
				dd_layer selected; profile_current(&selected);
				encoder_command(encoder2_status,
								selected.right_encoder_map);
			}

			past_encoder2_state = encoder2_status;
		}
		vTaskDelay(1);
	}
}

/*If no key press has been recieved in SLEEP_MINS amount of minutes, put device into deep sleep
 *  wake up on touch on GPIO pin 2
 *  */
#ifdef SLEEP_MINS
void deep_sleep(void *pvParameters)
{

	uint64_t initial_time = esp_timer_get_time(); // notice that timer returns time passed in microseconds!
	uint64_t current_time_passed = 0;
	uint8_t force_sleep = false;
	while (1)
	{
		current_time_passed = (esp_timer_get_time() - initial_time);

		if (DEEP_SLEEP == false)
		{
			current_time_passed = 0;
			initial_time = esp_timer_get_time();
			DEEP_SLEEP = true;
		}
		if (menu_get_goto_sleep())
		{
			force_sleep = true;
			DEEP_SLEEP = true;
		}

		if ((((double)current_time_passed / USEC_TO_SEC) >= (double)(SEC_TO_MIN * SLEEP_MINS)) || force_sleep)
		{
			if (DEEP_SLEEP == true)
			{
				force_sleep = false;
				ESP_LOGE(SYSTEM_REPORT_TAG, "going to sleep!");
#ifdef OLED_ENABLE
				vTaskDelay(20 / portTICK_PERIOD_MS);
				vTaskSuspend(xOledTask);
				deinit_oled();
#endif
				// wake up esp32 using rtc gpio
				rtc_matrix_setup();
				esp_sleep_enable_touchpad_wakeup();
				esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
				esp_deep_sleep_start();
			}
			if (DEEP_SLEEP == false)
			{
				current_time_passed = 0;
				initial_time = esp_timer_get_time();
				DEEP_SLEEP = true;
			}
		}

		vTaskDelay(pdMS_TO_TICKS(10));
	}
}
#endif

#define SCREENSAVER_TAG "screensaver"
/* Blank the OLED after screensaver_timeout_sec seconds without input.
 * Any key press or knob movement wakes it back up, via screensaver_wake().
 *  */
#ifdef SCREENSAVER_SECS
#ifdef OLED_ENABLE
void screensaver(void *pvParameters)
{
	uint64_t last_activity = esp_timer_get_time(); // the timer returns microseconds
	uint64_t idle_time = 0;

	// A saved value overrides the SCREENSAVER_SECS default; if nothing has ever
	// been saved, nvs_load_screensaver_secs leaves the variable alone.
	nvs_load_screensaver_secs(&screensaver_timeout_sec);
	ESP_LOGI(SCREENSAVER_TAG, "timeout is %d sec", screensaver_timeout_sec);

	while (1)
	{
		if (screensaver_activity == true)
		{
			screensaver_activity = false;
			last_activity = esp_timer_get_time();
		}

		// Only count idle time in the normal view: 0 means the user turned the
		// screensaver off, and blanking the screen out from under the settings
		// menu would leave them navigating blind.
		if (screensaver_timeout_sec > 0 && deepdeck_status == S_NORMAL)
		{
			idle_time = esp_timer_get_time() - last_activity;

			if (idle_time >= (uint64_t)screensaver_timeout_sec * USEC_TO_SEC)
			{
				ESP_LOGI(SCREENSAVER_TAG, "enabling screensaver");
				deepdeck_status = S_SCREENSAVER;
			}
		}

		vTaskDelay(pdMS_TO_TICKS(100));
	}
}
#endif
#endif
