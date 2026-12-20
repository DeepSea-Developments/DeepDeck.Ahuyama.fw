// Factory fixture only, excluded from user images. No free-form keycodes,
// macros, system keys, modifiers, saved profiles or network command path.
// One request per action. Window closes after 15 minutes or DD STOP.
#include "esp_wifi.h"
#include "ble_hosts.h"
extern void bench_start_hotspot(void);
extern void bench_net_fault(bool lease);
#include <stdatomic.h>
#include "esp_attr.h"
#include "esp_system.h"
static _Atomic(TaskHandle_t) bench_rgb_task;

// Test-only transfer faults, scoped to the selected peripheral. No NVS writes.
// The next-boot request is consumed once, even if this firmware is restarted.
static RTC_NOINIT_ATTR uint32_t boot_i2c;
#define BENCH_I2C_MAGIC 0x1c2c2a30u
static atomic_uint i2c_fault_mask;
static atomic_uint i2c_started;

static void bench_i2c_set(unsigned mask)
{
    atomic_store(&i2c_started,xTaskGetTickCount());
    atomic_store(&i2c_fault_mask,mask);
}

void bench_i2c_start(void)
{
    if (esp_reset_reason()==ESP_RST_SW && (boot_i2c & ~3u)==BENCH_I2C_MAGIC)
        bench_i2c_set(boot_i2c & 3u);
    boot_i2c=0;
}

// Called while holding the bus lock, in place of submitting to ESP-IDF.
esp_err_t dd_bench_i2c_fault(uint8_t address)
{
    unsigned mask=atomic_load(&i2c_fault_mask);
    if (!mask) return ESP_OK;
    if (xTaskGetTickCount()-atomic_load(&i2c_started)>=pdMS_TO_TICKS(45000)) {
        atomic_store(&i2c_fault_mask,0);
        return ESP_OK;
    }
    if (address==0x3c && (mask & 1u)) {
        vTaskDelay(pdMS_TO_TICKS(20));
        return ESP_ERR_TIMEOUT;
    }
    if (address==APDS9960_I2C_ADDRESS && (mask & 2u)) return ESP_FAIL;
    return ESP_OK;
}

// Fixed readback of the 16 LED transmit words on the original ESP32.
// Each GRB pixel consists of 24 pulses, a one has a longer high interval.
static void bench_led_frame(void)
{
    extern volatile uint32_t RMTMEM[];
    char data[97];
    const char *hex="0123456789abcdef";
    for(int i=0;i<96;i++){
        unsigned nibble=0;
        for(int bit=0;bit<4;bit++){
            unsigned ticks=RMTMEM[4*i+bit]&0x7fff;
            if(!ticks){printf("DD FRAME invalid\n");return;}
            nibble=nibble*2+(ticks>22);
        }
        data[i]=hex[nibble];
    }
    data[96]=0;
    printf("DD FRAME %s %u\n",data,(unsigned)(RMTMEM[384]&0x7fff));
}

static void bench_run(int id)
{
    dd_layer fixture = {0};
    uint8_t report[REPORT_LEN] = {0};
    uint16_t left[5] = {20,21,22,23,24};
    uint16_t right[5] = {25,26,27,28,29};
    uint16_t gestures[6] = {30,31,32,33,34,35};
    if (id==33) { screensaver_set_timeout_sec(4); return; }
    screensaver_wake();
    if (id<16 || id==32) {
        int pos = id==32 ? 0 : id;
        fixture.key_map[pos / MATRIX_COLS][pos % MATRIX_COLS] = 4 + pos;
#ifdef RGB_LEDS
        rgb_key_led_press(pos / MATRIX_COLS,pos % MATRIX_COLS);
#endif
        dd_press_or_release(pos,fixture.key_map[pos / MATRIX_COLS][pos % MATRIX_COLS],true,report);
        vTaskDelay(pdMS_TO_TICKS(65));
        if (id==32) {
            encoder_command(ENC_CW,left);
            vTaskDelay(pdMS_TO_TICKS(80));
        }
        dd_press_or_release(pos,0,false,report);
    } else if (id<21) encoder_command(id-15,left);
    else if (id<26) encoder_command(id-20,right);
    else gesture_command(id-25,gestures);
}

static void bench_loop(int id)
{
    if (!bench_reports) bench_reports=xQueueCreate(8,REPORT_LEN);
    if (!bench_reports) return;
    xQueueReset(bench_reports);
    memset(&bench_held,0,sizeof(bench_held));
    bench_owner=xTaskGetCurrentTaskHandle();
    bench_run(id);
    bench_owner=NULL;
    uint8_t report[REPORT_LEN];
    while (xQueueReceive(bench_reports,report,0)) {
        printf("DD REPORT %02d ",id);
        for(int i=0;i<REPORT_LEN;i++)printf("%02x",report[i]);
        printf("\n");
    }
    printf("DD LOOPED %02d\n",id);
}

// Exercise the real player through BLE, without exposing a command that
// could run an owner's macro. The receiver expects B, O, O, K and releases.
static bool bench_word(bool cancel)
{
    static const uint8_t sample[]={DD_DELAY,180,0,DD_TEXT,4,0,'b','o','o','k'};
    bool started=false;
    _lock_acquire(&held_lock);
    bool idle=!playback.data && !dd_testing() && halBLEIsConnected() && keyboard_q;
    for(unsigned i=0;i<16;i++)if(active_keys.slot[i].length)idle=false;
    if(idle){
        uint8_t *data=malloc(sizeof sample);
        if(data){
            memcpy(data,sample,sizeof sample);
            playback=(dd_player){.data=data,.size=sizeof sample,.epoch=dd_input_epoch(),.layer=current_layout};
            started=true;
        }
    }
    _lock_release(&held_lock);
    if(started && cancel){
        vTaskDelay(pdMS_TO_TICKS(60));
        dd_request_release();
    }
    return started;
}

static void bench_task(void *unused)
{
    char line[24]={0};
    size_t len=0;
    int64_t end=esp_timer_get_time()+900000000LL;
    while (esp_timer_get_time()<end) {
        int c=fgetc(stdin);
        if(c==EOF) {clearerr(stdin);vTaskDelay(pdMS_TO_TICKS(15));continue;}
        if(c=='\r') continue;
        if(c!='\n') {
            if(len<sizeof(line)-1) line[len++]=c;
            continue;
        }
        line[len]=0;
        if(!strcmp(line,"DD STOP")) break;
        if(len==9 && !memcmp(line,"DD WAVE ",8) && line[8]>='1' && line[8]<='6'){
            unsigned d=line[8]-'0';
            printf("DD WAVE %u\n",gesture_simulate(d)?d:0);
        }
        if(len==8 && !memcmp(line,"DD I2C ",7) && line[7]>='0' && line[7]<='3'){
            bench_i2c_set(line[7]-'0');
            printf("DD I2C %c\n",line[7]);
        }
        if(len==12 && !memcmp(line,"DD I2CBOOT ",11) && line[11]>='0' && line[11]<='3'){
            boot_i2c=BENCH_I2C_MAGIC | (line[11]-'0');
            printf("DD I2CBOOT %c\n",line[11]);
            fflush(stdout);
            vTaskDelay(pdMS_TO_TICKS(80));
            esp_restart();
        }
        if(!strcmp(line,"DD NOIP") || !strcmp(line,"DD REJECT")){
            printf("DD NET TEST\n");
            fflush(stdout);
            vTaskDelay(pdMS_TO_TICKS(80));
            bench_net_fault(!strcmp(line,"DD NOIP"));
        }
        if(!strcmp(line,"DD AP")){
            printf("DD HOTSPOT 1\n");
            fflush(stdout);
            vTaskDelay(pdMS_TO_TICKS(80));
            bench_start_hotspot();
        }
        if(!strcmp(line,"DD FORGET"))printf("DD FORGOT %u\n",dd_forget_browsers()?1u:0u);
        if(!strcmp(line,"DD PAIR")){
            dd_pair_start();
            printf("DD CODE %06u\n",dd_pair_code());
        }
        if(!strcmp(line,"DD SENSOR"))printf("DD SENSOR %u\n",gesture_probe());
        if(!strcmp(line,"DD FRAME"))bench_led_frame();
        if(len==10 && !memcmp(line,"DD LIGHT ",9) && line[9]>='0' && line[9]<='6' && rgb_shortcuts_available()){
            rgb_shortcut(DD_LIGHT_TOGGLE+line[9]-'0');
            printf("DD LIGHT %c\n",line[9]);
        }
        if(!strcmp(line,"DD STACK")){
            TaskHandle_t rgb=atomic_load(&bench_rgb_task);
            printf("DD STACK %u\n",rgb?(unsigned)uxTaskGetStackHighWaterMark(rgb):0u);
        }
        if(!strcmp(line,"DD BLE")){
            printf("DD BLE %d\n",dd_host_pause());
        }
        if(strlen(line)==8 && !memcmp(line,"DD ID ",6) && line[6]>='0' && line[6]<='3' && line[7]>='0' && line[7]<='9'){
            unsigned id=10*(line[6]-'0')+line[7]-'0';
            if(id>0 && id<=32 && dd_input_test(id))printf("DD ID %u\n",id);
        }
        if(!strcmp(line,"DD NEXT")){
            profile_step(1);
            printf("DD SELECTED %u\n",current_layout);
        }
        if(!strcmp(line,"DD LINK") && esp_wifi_disconnect()==ESP_OK) printf("DD LINK REQUEST\n");
        if(!strcmp(line,"DD HOSTS") || !strcmp(line,"DD REJOIN")){
            dd_hosts state;
            dd_hosts_read(&state);
            int current=state.connected?host_index(&state,state.active)+1:0;
            if(!strcmp(line,"DD HOSTS"))
                printf("DD HOSTS %u %d %d\n",state.count,current,state.mode);
            else printf("DD REJOIN %d\n",(current || state.mode==DD_PAUSED) && dd_host_wait(&state.active));
        }
        if(!strcmp(line,"DD BOOK") || !strcmp(line,"DD ABORT")){
            screensaver_wake();
            printf("DD WORD %d\n",deepdeck_status==S_NORMAL && bench_word(!strcmp(line,"DD ABORT")));
        }
        if(!strcmp(line,"DD MENU")){
            screensaver_wake();
            if(deepdeck_status==S_NORMAL && !dd_testing()){
                deepdeck_status=S_SETTINGS;
                dd_request_release();
            }
            printf("DD MENU %d\n",deepdeck_status==S_SETTINGS);
        }
        if(!strcmp(line,"DD BACK")){
            bool active=deepdeck_status==S_SETTINGS;
            if(active)menu_command(ENC_BUT_SHORT_PRESS,true);
            printf("DD BACK %d\n",active);
        }
        if(!strcmp(line,"DD PING")) printf("DD FIXTURE 1\n");
        if(len==9 && !memcmp(line,"DD SIM ",7) && line[7]>='0' && line[7]<='3' && line[8]>='0' && line[8]<='9') {
            int id=10*(line[7]-'0')+line[8]-'0';
            if(id<=33 && deepdeck_status!=S_SETTINGS) bench_loop(id);
        }
        if(len==9 && !memcmp(line,"DD RUN ",7) && line[7]>='0' && line[7]<='3' && line[8]>='0' && line[8]<='9') {
            int id=10*(line[7]-'0')+line[8]-'0';
            if(id<=33 && !dd_testing() && halBLEIsConnected() && deepdeck_status!=S_SETTINGS) {
                bench_run(id);
                printf("DD DONE %02d\n",id);
            }
        }
        fflush(stdout);
        len=0;
    }
    bench_i2c_set(0);
    vTaskDelete(NULL);
}
