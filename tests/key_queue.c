// Exercise the ESP32 input pipeline with a virtual key matrix and bounded queues.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/lock.h>
#include "input_gate.h"
#define SHORT_UUID_STR_LEN 7
#include "model.h"
typedef struct {dd_macros *item; size_t size;} dd_macros_lst_t;
#include "macro_lookup.h"

typedef struct {
    unsigned capacity, width, count;
    uint8_t items[32][64];
} queue;
typedef queue *QueueHandle_t;
#include "keys.h"
#define pdTRUE 1
#define pdPASS 1
#define pdMS_TO_TICKS(ms) (ms)
static queue keys = {KEYS_Q_SIZE, sizeof(keys_event_struct_t)};
static queue keyboard = {32, REPORT_LEN};
QueueHandle_t keys_q = &keys, keyboard_q = &keyboard, media_q, mouse_q;
static int xQueueSend(queue *q, const void *item, unsigned wait)
{
    assert(wait <= 10 && q->width <= sizeof q->items[0]);
    if (q->count == q->capacity) return 0;
    memcpy(q->items[q->count++], item, q->width);
    return pdPASS;
}
static int xQueueReceive(queue *q, void *item, unsigned wait)
{
    assert(!wait);
    if (!q->count) return 0;
    memcpy(item, q->items[0], q->width);
    memmove(q->items, q->items + 1, --q->count * sizeof q->items[0]);
    return pdTRUE;
}
static void xQueueReset(queue *q) { q->count = 0; }

static uint16_t physical;
static unsigned column;
static const int MATRIX_ROWS_PINS[] = {0, 1, 2, 3}, MATRIX_COLS_PINS[] = {0, 1, 2, 3};
static void gpio_set_level(unsigned col, int value) { if (value) column = col; }
static int gpio_get_level(unsigned row) { return physical >> (row * MATRIX_COLS + column) & 1; }

static int64_t now, test_until;
static uint32_t tested_inputs;
static unsigned wave_count;
static unsigned last_input, delivered;
static int64_t esp_timer_get_time(void) { return now; }
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
#define portENTER_CRITICAL(x) ((void)0)
#define portEXIT_CRITICAL(x) ((void)0)
#define screensaver_wake() ((void)0)
static int deepdeck_status;
#define S_SETTINGS 1
#define mouse_reset() ((void)0)
#define profile_read_begin() ((void)0)
#define profile_read_end() ((void)0)
#define profile_current(x) ((void)0)
#define nvs_get_macros_lst() ((dd_macros_lst_t){0})
#include "report.h"
static _lock_t held_lock;
static dd_held active_keys;
#define INPUT_STATE (&active_keys)
#define INPUT_QUEUE keyboard_q
static void dd_press_or_release(uint8_t pos, uint16_t action, bool down, uint8_t *report);
static bool dd_trigger_program(uint16_t code){return false;}
static bool dd_cancel_press(unsigned pos,bool down){return false;}
static void keys_get_report_from_event(dd_layer *layer, keys_event_struct_t event, uint8_t *report)
{
    ++delivered;
    dd_press_or_release(event.key_pos, event.key_pos + 4, event.event == KEY_PRESSED, report);
}
#include "input.inc"

static keys_config_struct_t config = {.long_time = 500, .interval_time = 150};
static uint8_t report[REPORT_LEN];
static void scan(uint16_t pressed)
{
    physical = pressed;
    now += 10000;
    scan_keys(&config);
}
static void sample(uint16_t pressed)
{
    scan(pressed); // Edge.
    scan(pressed); // Stable sample.
    process_key_events(report);
}
static unsigned held(void)
{
    unsigned mask = 0;
    for (unsigned i = 0; i < 16; ++i) if (active_keys.slot[i].length) mask |= 1u << i;
    return mask;
}
static void assert_neutral(void)
{
    assert(!held() && keyboard.count);
    assert(!memcmp(keyboard.items[keyboard.count - 1], (uint8_t[REPORT_LEN]){0}, REPORT_LEN));
}
static void fill_keys(void)
{
    for (unsigned i = 0; i < KEYS_Q_SIZE; ++i)
        key_event_to_queue((keys_event_struct_t){.event = i % 2 ? KEY_RELEASED : KEY_PRESSED});
}
int main(void)
{
    // Previously a consumer taking one edge per pass still had 14 presses
    // queued after two passes, leaving room for just six releases.
    scan(0xffff);
    assert(!keys.count);
    scan(0xffff);
    assert(keys.count == 16);
    process_key_events(report);
    assert(delivered == 16 && held() == 0xffff && !keys.count);
    sample(0);
    assert(delivered == 32 && !keys.count);
    assert_neutral();

    xQueueReset(keyboard_q);
    fill_keys();
    process_key_events(report);
    assert(keys.count == KEYS_Q_SIZE - 16);
    process_key_events(report);
    assert(!keys.count);
    assert_neutral();

    // Force an overrun on a release. Invalidate the backlog, send a neutral
    // report, and keep the surviving contact suppressed until lifted.
    sample(3);
    assert(held() == 3);
    fill_keys();
    unsigned before = delivered;
    sample(2);
    assert(!keys.count && delivered == before);
    assert_neutral();
    sample(6);
    assert(held() == 4);
    sample(0);
    sample(2);
    assert(held() == 2);
    sample(0);

    // A stale press may be pending while disconnect and auth both arrive.
    fill_keys();
    before = delivered;
    dd_request_release();
    dd_request_release();
    sample(4);
    assert(held() == 4 && delivered == before + 1);
    sample(0);
    dd_request_release();
    process_key_events(report);
    sample(1);
    assert(held() == 1);
    sample(0);

    deepdeck_status = S_SETTINGS;
    dd_request_release();
    sample(1);
    assert_neutral();
    sample(0);
    dd_request_release();
    deepdeck_status = 0;
    sample(2);
    assert(held()==2);
    sample(0);

    // Exiting diagnostics discards queued input and resets deferred actions.
    dd_test_begin(true);
    sample(8);
    assert((last_input & 63) == 4);
    assert_neutral();
    sample(0);
    config.mode_vector[0] = MODE_V_MODTAP_ENABLE;
    sample(1);
    sample(0);
    scan(2); scan(2);
    before = delivered;
    dd_test_begin(false);
    now += 200000;
    sample(2);
    assert_neutral();
    assert(delivered == before);
    sample(0);
    config.mode_vector[0] = 0;

    // No input during the test. The first new press after timeout is real.
    dd_test_begin(true);
    now += 60000000;
    sample(1);
    assert(held() == 1 && delivered == before + 1);
    sample(0);

    // Congestion on the outgoing BLE queue must not strand a pressed key.
    keyboard.count = keyboard.capacity;
    sample(4);
    assert_neutral();
    sample(0);
    sample(4);
    assert(held() == 4);
    puts("PASS matrix bursts, overflow recovery, BLE reconnect, diagnostic exit and timeout");
}
