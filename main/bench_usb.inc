// Factory fixture only, excluded from user images. No free-form keycodes,
// macros, system keys, modifiers, saved profiles or network command path.
// One request per action. Window closes after 15 minutes or DD STOP.
#include "esp_wifi.h"
extern void bench_start_hotspot(void);
extern void bench_net_fault(bool lease);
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
        keys_event_struct_t e={.key_pos=pos,.event=KEY_PRESSED};
        keys_get_report_from_event(&fixture,e,report);
        vTaskDelay(pdMS_TO_TICKS(65));
        if (id==32) {
            encoder_command(ENC_CW,left);
            vTaskDelay(pdMS_TO_TICKS(80));
        }
        e.event=KEY_RELEASED;
        keys_get_report_from_event(&fixture,e,report);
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
        if(!strcmp(line,"DD FRAME"))bench_led_frame();
        if(!strcmp(line,"DD BLE")){
            disconnect_ble();printf("DD BLE %d\n",1);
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
    vTaskDelete(NULL);
}
