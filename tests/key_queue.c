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
#define rgb_input_activity() ((void)0)
static int deepdeck_status;
#define S_SETTINGS 1
#define RGB_LEDS 1
static unsigned lit, presses_seen, menu_hits;
static void rgb_key_led_press(unsigned row,unsigned col){
    lit |= 1u << (row * MATRIX_COLS + col);
    ++presses_seen;
}
static void menu_key_press(unsigned key){menu_hits |= 1u << key;}
#define mouse_reset() ((void)0)
#include "behavior_engine.h"
#include "key_definitions.h"
#define LAYER_ADJUST_MIN 400
#define LAYER_ADJUST_MAX 410
#include "light_inputs.inc"
#define dd_mouse_tap(code) assert(false)
#define vTaskDelay(ticks) ((void)0)
#define rgb_shortcut(code) ((void)0)
#define mouse_action(pos,code) ((void)0)
#define layer_adjust(code) ((void)0)
static unsigned uxQueueSpacesAvailable(queue *q){return q->capacity-q->count;}
static void media_control_send(uint16_t k){assert(false);}
static void media_control_release(void){assert(false);}
static char notice[19];
static void oled_feedback(const char *text,unsigned ms){snprintf(notice,sizeof notice,"%s",text?text:"");}
static uint32_t profile_epoch=1;
static dd_behavior_bank bank;
static uint16_t actions[16];
static uint32_t profile_waves(void *unused){return profile_epoch;}
static uint32_t profile_behaviors(uint32_t prev,dd_behavior_bank *b,unsigned pos,uint16_t *code)
{
    if(prev!=profile_epoch)*b=bank;
    if(code)*code=actions[pos];
    return profile_epoch;
}
static bool advanced;
static void behavior_reset(void);
static void dispatch_key(dd_layer *layer,keys_event_struct_t e,uint8_t *report);
#define profile_read_begin() ((void)0)
#define profile_read_end() ((void)0)
#define profile_current(x) memset((x),0,sizeof *(x))
static dd_macros_lst_t saved_macros;
#define nvs_get_macros_lst() saved_macros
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
    if(advanced){dispatch_key(layer,event,report);return;}
    ++delivered;
    dd_press_or_release(event.key_pos, event.key_pos + 4, event.event == KEY_PRESSED, report);
}
#include "input.inc"
#include "dispatch.inc"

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
    before = delivered;
    lit = presses_seen = menu_hits = 0;
    sample(1);
    assert_neutral();
    sample(0);
    assert(lit == 1 && menu_hits == 1 && presses_seen == 1);
    sample(0xffff);
    sample(0xffff);
    sample(0);
    assert(lit == 0xffff && menu_hits == lit && presses_seen == 17);
    assert(delivered == before);
    assert_neutral();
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
    sample(0);
    dd_request_release();
    sample(0);
    xQueueReset(keyboard_q);
    advanced=true;
    bank=(dd_behavior_bank){
        .tag=DD_BEHAVIOR_TAG,.timeout=1500,
        .dual={{.id=1,.ms=200,.tap=41,.hold=224}},
        .dance={{.id=1,.ms=150,.count={1,2},.action={5,6}}},
        .leader={{.len=2,.path={0x31},.action=7}}
    };
    // Use reordered macro IDs. A layer move must not turn Copy or Paste
    // into a layer key. The same saved IDs are used by both knobs.
    uint16_t paste[]={224,25},copy[]={224,6};
    dd_macros macros[]={{.keycode=501,.key=paste,.key_len=2},{.keycode=500,.key=copy,.key_len=2}};
    saved_macros=(dd_macros_lst_t){macros,2};
    actions[0]=500;
    sample(1);
    assert(keyboard.count==1 && keyboard.items[0][0]==1 && keyboard.items[0][2]==6);
    actions[0]=501;profile_epoch++;
    sample(0);
    assert_neutral();
    xQueueReset(keyboard_q);
    sample(1);sample(0);
    assert(keyboard.count==2 && keyboard.items[0][0]==1 && keyboard.items[0][2]==25);
    assert_neutral();
    xQueueReset(keyboard_q);
    copy[1]=27;
    uint16_t left[ENCODER_SIZE]={500,501,500,501,500};
    uint16_t right[ENCODER_SIZE]={501,500,501,500,501};
    for(int i=1;i<=ENCODER_SIZE;i++){
        encoder_command(i,left);
        encoder_command(i,right);
        assert(keyboard.count==4 && keyboard.items[0][0]==1 && keyboard.items[2][0]==1);
        assert(keyboard.items[0][2]==(i%2?27:25) && keyboard.items[2][2]==(i%2?25:27));
        assert_neutral();
        xQueueReset(keyboard_q);
    }
    encoder_command(ENC_CW,left);
    encoder_command(ENC_CW,left);
    assert(keyboard.count==4 && keyboard.items[0][2]==27 && keyboard.items[2][2]==27);
    assert_neutral();
    xQueueReset(keyboard_q);
    puts("PASS reordered Copy/Paste, release across layers and consecutive remapped knob taps");
    actions[0]=651;actions[1]=4;actions[2]=224;actions[3]=601;actions[4]=701;
    sample(1);sample(0);
    assert(keyboard.count==2 && keyboard.items[0][2]==41);
    assert_neutral();
    sample(1);sample(3);
    assert(held()==3 && keyboard.items[keyboard.count-1][0]==1 && keyboard.items[keyboard.count-1][2]==4);
    sample(1);sample(0);assert_neutral();
    sample(5); // Mod-Tap and separately held Ctrl
    assert(held()==5);
    profile_epoch++;
    behavior_idle(report);
    assert(held()==4 && keyboard.items[keyboard.count-1][0]==1);
    sample(4);sample(0);assert_neutral();
    xQueueReset(keyboard_q);
    sample(8);sample(0);
    sample(8);sample(0);
    now+=149000;
    behavior_idle(report);
    assert(!keyboard.count);
    now+=1000;
    behavior_idle(report);
    assert(keyboard.count==2 && keyboard.items[0][2]==6);
    assert_neutral();
    sample(16);sample(0);
    assert(strstr(notice,"02"));
    sample(2);sample(0);
    assert(strstr(notice,"04"));
    sample(8);sample(0);
    assert(!notice[0] && keyboard.count==4 && keyboard.items[2][2]==7);
    assert_neutral();
    sample(8);sample(0);
    dd_test_begin(true);
    sample(1);sample(0);
    dd_test_begin(false);
    sample(0);
    now+=1000000;
    behavior_idle(report);
    assert(keyboard.count==1);
    assert_neutral();
    sample(1);now+=200000;
    behavior_idle(report);
    assert(held()==1);
    dd_request_release();
    sample(1);sample(0);
    assert(keyboard.count==1);
    assert_neutral();
    for(unsigned i=0;i<7;i++)bank.leader[i]=(dd_sequence){.len=1,.path={i+5},.action=10+i};
    profile_epoch++;
    sample(16);sample(0);
    assert(!strcmp(notice,"Leader 06 07 08 09"));
    now+=420000;behavior_idle(report);
    assert(!strcmp(notice,"Leader 10 11 12"));
    sample(16);sample(0);
    assert(!notice[0]);
    puts("PASS physical scan to reports for Tap Dance, Mod-Tap, Leader, distinct Ctrl, test entry and disconnect");
}
