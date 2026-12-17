// Host failure injection for the ESP-IDF calls beneath both I2C devices.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
#include <stdio.h>

typedef int esp_err_t, i2c_port_t;
typedef unsigned TickType_t;
typedef bool *SemaphoreHandle_t;
typedef struct {
    int mode, sda_io_num, scl_io_num, sda_pullup_en, scl_pullup_en;
    struct { unsigned clk_speed; } master;
} i2c_config_t;
enum {
    ESP_FAIL=-1, ESP_OK=0, ESP_ERR_TIMEOUT, ESP_ERR_INVALID_ARG, ESP_ERR_NO_MEM, ESP_ERR_INVALID_STATE,
    I2C_NUM_0=0, I2C_NUM_MAX=2, I2C_MODE_MASTER=1, I2C_MASTER_LAST_NACK=2,
    I2C_MASTER_READ=1, I2C_MASTER_WRITE=0, CONFIG_I2C_MS_TO_WAIT=50, portTICK_PERIOD_MS=1,
    I2C_MASTER_FREQ_HZ=400000
};
#define CONFIG_I2C_BUS_DYNAMIC_CONFIG 1
#define ESP_LOGE(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGD(...) ((void)0)
#define pdMS_TO_TICKS(ms) (ms)
static unsigned ticks;
static unsigned xTaskGetTickCount(void) {return ticks;}
static void vTaskDelay(unsigned amount) {ticks+=amount;}

typedef void *i2c_cmd_handle_t;
#include "apds9960.h"

static bool held, contention, no_memory;
static unsigned live, sends, building, fail_at, oled_fault, sensor_fault;
static SemaphoreHandle_t xSemaphoreCreateMutex(void) {return &held;}
static bool xSemaphoreTake(SemaphoreHandle_t mutex, unsigned timeout)
{
    if (!timeout) {
        assert(mutex!=&held);
        bool pending=*mutex;
        *mutex=false;
        return pending;
    }
    assert(mutex==&held && !held && timeout==50);
    if (contention) return false;
    return held=true;
}
static bool xSemaphoreGive(SemaphoreHandle_t mutex)
{
    if (mutex!=&held) return *mutex=true;
    assert(held);
    held=false;
    return true;
}
#define vSemaphoreDelete(mutex) assert(!held)
#define i2c_param_config(...) ESP_OK
#define i2c_driver_install(...) ESP_OK
#define i2c_driver_delete(...) ((void)0)

typedef struct {
    unsigned address, len;
    uint8_t bytes[32], *data;
    size_t count;
} command;
static command request;
static i2c_cmd_handle_t i2c_cmd_link_create(void)
{
    assert(!live);
    if (no_memory) return NULL;
    ++live;
    building=0;
    request=(command){0};
    return &request;
}
static void i2c_cmd_link_delete(command *cmd)
{
    assert(cmd==&request && live==1 && !held);
    --live;
}
static esp_err_t stage(void) {return ++building==fail_at ? ESP_ERR_NO_MEM : ESP_OK;}
#define i2c_master_start(cmd) stage()
#define i2c_master_stop(cmd) stage()
static esp_err_t i2c_master_write_byte(command *cmd, uint8_t value, bool ack)
{
    assert(ack);
    cmd->address=value>>1;
    return stage();
}
static esp_err_t i2c_master_write(command *cmd, const uint8_t *buf, size_t n, bool ack)
{
    assert(ack && cmd->len+n<=sizeof(cmd->bytes));
    memcpy(cmd->bytes+cmd->len,buf,n);
    cmd->len+=n;
    return stage();
}
static esp_err_t i2c_master_read(command *cmd, uint8_t *buf, size_t n, int ack)
{
    assert(ack==I2C_MASTER_LAST_NACK && n<=128);
    cmd->data=buf;
    cmd->count=n;
    return stage();
}

static uint8_t registers[256];
static unsigned invalid_at, status_reads;
static bool reverse_wave;
static int fail_read=-1;
static esp_err_t i2c_master_cmd_begin(int port, command *cmd, unsigned limit)
{
    assert(held && port==0 && limit==50);
    sends++;
    if (cmd->address==0x3c) return oled_fault ? ESP_ERR_TIMEOUT : ESP_OK;
    assert(cmd->address==APDS9960_I2C_ADDRESS);
    if (sensor_fault) return ESP_FAIL;
    unsigned reg=cmd->bytes[0];
    if (cmd->data) {
        if (reg==fail_read) return ESP_FAIL;
        if (reg==APDS9960_GSTATUS && ++status_reads==invalid_at) registers[reg]=0;
        if (reg==APDS9960_GFIFO_U) {
            const uint8_t wave[]={150,60,80,80, 140,80,80,80, 95,100,80,80, 75,145,80,80, 60,150,80,80};
            assert(cmd->count==sizeof(wave));
            memcpy(cmd->data,wave,sizeof(wave));
            if(reverse_wave && status_reads+1==invalid_at){
                for(int i=0;i<5;i++)memcpy(cmd->data+i*4,wave+(4-i)*4,4);
            }
        } else {
            assert(cmd->count==1);
            *cmd->data=registers[reg];
        }
    } else if (cmd->len==2) registers[reg]=cmd->bytes[1];
    return ESP_OK;
}
#include "../components/bus/i2c_bus.c"
#include "../components/apds9960/apds9960.c"

enum {U8X8_MSG_BYTE_INIT,U8X8_MSG_BYTE_SET_DC,U8X8_MSG_BYTE_START_TRANSFER,U8X8_MSG_BYTE_SEND,
      U8X8_MSG_BYTE_END_TRANSFER,U8G2_ESP32_HAL_UNDEFINED=-1};
typedef int u8x8_t;
static struct {int dc;} u8g2_esp32_hal={-1};
#define gpio_set_level(...) ((void)0)
static void mock_frame(void);
#define u8g2_InitDisplay(...) mock_frame()
#define u8g2_SetPowerSave(...) mock_frame()
#define oled_update_contrast(blanked) ((void)0)
#include "panel.inc"
static SemaphoreHandle_t xSemaphore;
static bool pending, irq_low;
#define xSemaphoreCreateBinary() (&pending)
#define gpio_get_level(gpio) (!irq_low)
#define config_interrupt() true
#define DD_BENCH_USB 1
#include "sensor.inc"

#include "../main/waves.h"
enum { S_SETTINGS=1, GESTURE_SIZE=6, keyboard_q=1, joystick_q=1 };
typedef struct { uint16_t gesture_map[6]; } dd_layer;
static int deepdeck_status;
static unsigned gate, layer_epoch, events[24], num_events, commands, sent;
static bool testing;
static dd_wave_options settings;
static const char *prompt;
static void oled_feedback(const char *s,unsigned ms){prompt=s;}
static int64_t esp_timer_get_time(void){return (int64_t)ticks*1000;}
static void screensaver_wake(void){}
static void rgb_input_activity(void){}
static void dd_wave_log(unsigned event){assert(testing && num_events<24); events[num_events++]=event;}
static bool dd_testing(void){return testing;}
static unsigned dd_input_epoch(void){return gate;}
static bool dd_input_test(unsigned id){assert(id>26 && id<=32);return testing;}
static unsigned profile_waves(dd_wave_options *cfg){*cfg=settings;return layer_epoch;}
static void profile_current(dd_layer *l){*l=(dd_layer){.gesture_map={1,2,3,4,5,6}};}
static void gesture_command(uint8_t d,uint16_t *map){assert(!testing);commands++;sent=map[d-1];}
#include "wave_handlers.inc"

static void hand_away(void)
{
    irq_low=false;
    ticks+=settings.cooldown;
    gesture_tick();
    ticks+=40;
    gesture_tick();
}
static void check_wave_dispatch(void)
{
    // A first pass is followed by a sideways turn and then a reversal.
    // Stop at the wrong turn even if a valid opposite appears later.
    const uint8_t path[][4]={{150,60,80,80},{60,150,80,80},{80,80,150,60},{150,60,80,80}};
    wave_trace trace={0};
    for(unsigned i=0;i<4;i++)for(unsigned k=0;k<2;k++)wave_sample(&trace,path[i],50,i*30);
    assert(trace.first==APDS9960_UP && trace.second==APDS9960_RIGHT);
    irq_low=false;
    settings=dd_wave_default(true);
    gesture_tick();
    registers[APDS9960_GSTATUS]=1;
    invalid_at=status_reads+4;
    read_gesture();
    assert(commands==1 && sent==APDS9960_UP && !prompt);
    assert(!gesture_simulate(3));
    for(int i=0;i<3;i++){
        hand_away();
        accept_pass(3,ticks,false);
        assert(prompt && !strcmp(prompt,"Return Right"));
        if(i==0)layer_epoch++;
        else if(i==1)gate++;
        else gesture_knob();
        gesture_tick();
        accept_pass(4,ticks,false);
        assert(!prompt && commands==1);
    }
    testing=true;gate++;
    assert(gesture_simulate(3) && !gesture_simulate(4));
    gesture_tick();
    assert(gesture_simulate(4));
    gesture_tick();
    assert(commands==1 && num_events==2 && events[0]==130 && events[1]==234);
    hand_away();
    assert(gesture_simulate(2));
    gesture_tick();
    assert(prompt && gesture_simulate(1));
    testing=false;gate++;
    gesture_tick();
    assert(!prompt && !wave.first && commands==1);
    accept_pass(1,ticks,false);
    assert(commands==1);
    settings.compound=false;
    layer_epoch++;
    gesture_tick();
    // Old IRQ pending at the end of a test must be drained, including in Simple mode.
    irq_low=true;
    gate++;
    gesture_tick();
    registers[APDS9960_GSTATUS]=1;
    invalid_at=status_reads+4;
    read_gesture();
    assert(commands==1);
    accept_pass(6,ticks,false);
    assert(commands==2 && sent==6);
    puts("PASS wave dispatch, layer, knob and input cancellation, bench capture and expiry");
}

#define SEND(msg,len,data) u8g2_esp32_i2c_byte_cb(NULL,U8X8_MSG_BYTE_##msg,len,data)
static void mock_frame(void)
{
    uint8_t dc=0x40, bytes[24]={1};
    assert(SEND(START_TRANSFER,0,NULL));
    assert(SEND(SEND,1,&dc));
    assert(SEND(SEND,24,bytes));
    SEND(END_TRANSFER,0,NULL);
}

int main(void)
{
    const i2c_config_t conf={.master.clk_speed=I2C_MASTER_FREQ_HZ,.mode=I2C_MODE_MASTER};
    panel_bus=i2c_bus_create(0,&conf);
    assert(panel_bus);
    oled_fault=1;
    panel_start(false);
    assert(!oled_online() && sends==1);
    for(int i=0;i<70;i++) mock_frame();
    assert(sends==1 && !held && !live);

    sensor_fault=1;
    apds9960_init(&panel_bus);
    assert(!gesture_online() && sends==2);
    sensor_fault=0;
    apds9960_handle_t sensor=apds9960;
    assert(sensor);
    ticks=999;
    oled_fault=0;
    assert(!oled_service(false) && !gesture_service() && sends==2);
    ticks++;
    assert(gesture_service());
    assert(oled_service(false));
    assert(request.len==25 && request.bytes[0]==0x40 && request.bytes[1]==1);
    uint8_t large[26]={0};
    assert(SEND(START_TRANSFER,0,NULL) && !SEND(SEND,26,large) && !SEND(END_TRANSFER,0,NULL));

    // Commands must be deleted on allocation, enqueue, contention and transfer failures.
    unsigned start=sends;
    for (fail_at=1;fail_at<=7;fail_at++) {
        assert(!apds9960_gesture_ready(sensor));
        assert(!held && !live && sends==start);
    }
    fail_at=0;
    contention=true;
    assert(!apds9960_gesture_ready(sensor) && !held && !live);
    contention=false;
    no_memory=true;
    assert(!apds9960_gesture_ready(sensor) && !held && !live);
    no_memory=false;
    sensor_fault=1;
    uint8_t result=99;
    assert(apds9960_gesture_init(sensor)!=ESP_OK && sends==start+1);
    assert(apds9960_try_proximity(sensor,&result)!=ESP_OK && result==99);
    assert(apds9960_try_gesture(sensor,&result)!=ESP_OK && !result && !live && !held);
    ticks+=1000;
    assert(oled_service(true));
    assert(!gesture_service() && !held && !live);
    sensor_fault=0;
    ticks+=1000;
    irq_low=true;
    assert(gesture_service() && pending);
    registers[APDS9960_GSTATUS]=1;
    registers[APDS9960_GFLVL]=5;
    invalid_at=status_reads+3;
    assert(apds9960_try_gesture(sensor,&result)==ESP_OK && !result);
    assert(i2c_bus_get_created_device_num(panel_bus)==2);
    oled_fault=1;
    ticks+=1000;
    assert(!oled_service(true) && !held && !live);
    assert(apds9960_gesture_ready(sensor));
    oled_fault=0;
    ticks+=1000;
    assert(oled_service(true));

    registers[APDS9960_GSTATUS]=3;
    assert(apds9960_try_gesture(sensor,&result)!=ESP_OK && !result);
    registers[APDS9960_GSTATUS]=1;
    registers[APDS9960_GFLVL]=33;
    assert(apds9960_try_gesture(sensor,&result)!=ESP_OK && !result);
    registers[APDS9960_GFLVL]=5;
    fail_read=APDS9960_GFIFO_U;
    assert(apds9960_try_gesture(sensor,&result)!=ESP_OK && !result);
    fail_read=-1;
    apds9960_suppress_next_gesture();
    start=ticks;
    assert(apds9960_try_gesture(sensor,&result)==ESP_ERR_TIMEOUT && !result && ticks-start<2050);
    invalid_at=status_reads+3;
    assert(apds9960_try_gesture(sensor,&result)==ESP_OK && result==APDS9960_UP);

    registers[APDS9960_GSTATUS]=1;
    reverse_wave=true;
    invalid_at=status_reads+4;
    apds_wave pair;
    assert(apds9960_try_wave(sensor,&pair,50,true)==ESP_OK);
    assert(pair.first==APDS9960_UP && pair.second==APDS9960_DOWN && pair.elapsed==30);
    registers[APDS9960_GSTATUS]=1;
    invalid_at=status_reads+4;
    apds9960_suppress_next_gesture();
    assert(apds9960_try_wave(sensor,&pair,50,true)==ESP_OK && !pair.first && !pair.second);
    puts("PASS ordered FIFO direction reversal and suppression");
    check_wave_dispatch();
    registers[APDS9960_GSTATUS]=1;
    registers[APDS9960_PDATA]=100;
    invalid_at=0;
    read_gesture();
    assert(gesture_online() && gesture_blocked() && !gesture_service());
    registers[APDS9960_PDATA]=1;
    assert(!gesture_service() && gesture_blocked());
    registers[APDS9960_GSTATUS]=0;
    irq_low=false;
    assert(!gesture_service() && !gesture_blocked() && gesture_service());
    assert(commands==2);
    puts("PASS sustained gesture occupancy, hand clearance and automatic rearm");
    assert(apds9960_delete(&sensor)==ESP_OK);
    assert(i2c_bus_device_delete(&panel)==ESP_OK);
    assert(i2c_bus_delete(&panel_bus)==ESP_OK && !held && !live);
    puts("PASS shared I2C lock, command cleanup, OLED and sensor faults, recovery and gesture FIFO checks");
}
