// Copyright 2020 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
#include <stdlib.h>
#include <string.h>
#include <sys/cdefs.h>
#include "esp_compiler.h"
#include "esp_log.h"
#include "menu.h"
#include "keyboard_config.h"
#include "nvs_funcs.h"
#include "server_nvs.h"
#include "deepdeck_tasks.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "ble_hosts.h"
#include "wifi_setup.h"
#include "setup_qr.inc"

#define true 1
#define false 0

// The screensaver task only exists when both are set (see deepdeck_tasks.c),
// so the menu that drives it must follow the same condition.
#if defined(SCREENSAVER_SECS) && defined(OLED_ENABLE)
#define SCREENSAVER_MENU_ENABLED 1
#endif

#define MAIN_MENU_TITLE "Main Menu " FIRMWARE_VERSION

/* The title is copied into menu_titles[][MENU_CHAR_NUM]. C lets a string that
 * exactly fills a char array drop its terminator without complaint, so a longer
 * FIRMWARE_VERSION would silently ship a menu title that reads off the end of
 * the array. sizeof includes the NUL, so this fails the build instead.
 * As of 0.5.7+fork.1 the title is 22 characters in a 23 byte array - it fits,
 * with exactly one byte to spare. */
_Static_assert(sizeof(MAIN_MENU_TITLE) <= MENU_CHAR_NUM,
			   "MAIN_MENU_TITLE (\"Main Menu \" + FIRMWARE_VERSION) does not fit in "
			   "MENU_CHAR_NUM. Shorten FIRMWARE_VERSION or raise MENU_CHAR_NUM.");
#define MY_BORDER_SIZE 1
// #define U8G2_REF_MAN_PIC
// static const char *TAG = "menu";



// typedef struct menu_item_str_t{
//     char * description; //String of the menu item
//     menu_item_action action;        //Action if the item. It can take to a new menu or run a function
//     menu_t * next_menu;               // Pointer of the next menu
//     void (*function_pointer)(void); // Pointer of a function

// } menu_item_t;

// struct menu_str_t{
//     char * title;
//     char * subtitle;
// 	menu_item_t * menu_item_array;
// };

enum
{
  NONE = -1,
  MAIN_MENU = 0,
  // BLUETOOTH_MENU,
  LED_MODE_MENU,
  LED_BRIGHTNESS_MENU,
#ifdef SCREENSAVER_MENU_ENABLED
  SCREENSAVER_MENU,
#endif
  FORGET_MENU,
  WIFI_SETUP_MENU,
  menu_num

} menu_list;

// Titles array
char menu_titles[menu_num][MENU_CHAR_NUM] =
    {
        MAIN_MENU_TITLE,
        // "Bluetooth",
        "LED modes",
        "LED brightness",
#ifdef SCREENSAVER_MENU_ENABLED
        "Screensaver",
#endif
        "Forget browsers?",
        "Wi-Fi setup?",
};

char menu_subtitles[menu_num][MENU_CHAR_NUM] =
    {
        "DeepSea",
        // "DeepDeck",
        "DeepDeck",
        "Dim the keys",
#ifdef SCREENSAVER_MENU_ENABLED
        "Blank screen after",
#endif
        "Sign out everywhere",
        "Temporary hotspot",
};

// --------------------Main Menu!-------------------------------
static menu_ret menu_disconnect_ble(void);
static menu_ret menu_pair(void) { dd_pair_start(); return mret_exit; }
static menu_ret menu_setup_wifi(void);
static menu_ret menu_stop_wifi(void);
static menu_item_t m_wifi_array[] = {
    {"Cancel", MA_FUNCTION, NONE, &menu_goto_main},
    {"Start setup", MA_FUNCTION, NONE, &menu_setup_wifi},
    {"Stop setup", MA_FUNCTION, NONE, &menu_stop_wifi},
    {0, MA_END, 0, 0}
};
static menu_ret menu_forget(void) { return dd_forget_browsers() ? mret_exit : mret_none; }
static menu_item_t m_forget_array[] = {
    {"Cancel", MA_FUNCTION, NONE, &menu_goto_main},
    {"Forget all", MA_FUNCTION, NONE, &menu_forget},
    {0, MA_END, 0, 0}
};
char menu_main_description[7][MENU_CHAR_NUM] =
    {
        //"Bluetooth",
        "LED configuration",
        "LED brightness",
        "Screensaver",
        "Dancing Berlin",
        //"Go to Sleep",
        "Exit",
        "Disconnect BLE", "Edit code"};
static menu_ret menu_contrast(void);
menu_item_t m_main_array[] =
    {
        // Descripción                 //Acción             //Siguiente menu      ó     //Función
        //  {menu_main_description[0],    MA_MENU,                BLUETOOTH_MENU,             0},
        {menu_main_description[6], MA_FUNCTION, NONE, &menu_pair},
        {menu_main_description[0], MA_MENU, LED_MODE_MENU, 0},
        {menu_main_description[1], MA_MENU, LED_BRIGHTNESS_MENU, 0},
        {"OLED brightness", MA_FUNCTION, NONE, &menu_contrast},
#ifdef SCREENSAVER_MENU_ENABLED
        {menu_main_description[2], MA_MENU, SCREENSAVER_MENU, 0},
#endif
        {menu_main_description[3], MA_FUNCTION, NONE, &menu_berlin_dance},
        {"Bluetooth", MA_HOSTS, NONE, NULL},
        {"Device info", MA_INFO, NONE, NULL},
        {menu_main_description[5], MA_FUNCTION, NONE, &menu_disconnect_ble},
        {"Forget browsers", MA_MENU, FORGET_MENU, 0},
        {"Wi-Fi setup", MA_MENU, WIFI_SETUP_MENU, 0},
        {menu_main_description[4], MA_FUNCTION, NONE, &menu_exit},
        {0, MA_END, 0, 0}};
// ------------------Bluetooth Menu-------------------------------
// char menu_bt_description[2][MENU_CHAR_NUM] =
// {
//     "Bluetooth 1",
//     "Bluetooth 2"
// };
// menu_item_t m_bluetooth_array[] =
// {
//     //Descripción                 //Acción             //Siguiente menu      ó     //Función
//     {menu_bt_description[0],      MA_FUNCTION,            NONE,                       &splashScreen},
//     {menu_bt_description[1],      MA_FUNCTION,            NONE,                       &splashScreen},
//     {0,                           MA_END,                 0,                          0}
// };

// ------------------LED modes -------------------------------
static menu_ret menu_reactive(void){return menu_send_rgb_mode(RGB_MODE_REACTIVE);}
static menu_ret menu_ripple(void){return menu_send_rgb_mode(RGB_MODE_RIPPLE);}
static menu_ret menu_breathing(void){return menu_send_rgb_mode(RGB_MODE_BREATHING);}
static menu_ret menu_wave(void){return menu_send_rgb_mode(RGB_MODE_WAVE);}
static menu_ret menu_heatmap(void){return menu_send_rgb_mode(RGB_MODE_HEATMAP);}
char menu_led_mode[13][MENU_CHAR_NUM] =
    {
        "Off",
        "Pulsating",
        "Progressive",
        "Rainbow",
        "Solid",
        "Layer color",
        "Key colors",
        "Reactive",
        "Ripple",
        "Breathing",
        "Wave",
        "Heatmap",
        "Back"};
/* Mode number behind each row above, so menu_rgb_mode_current() can map the
   stored mode back to a row. Kept in the same order, Back excluded. */
static const uint8_t menu_led_mode_values[] = {
    RGB_MODE_OFF,
    RGB_MODE_PULSATING,
    RGB_MODE_PROGRESSIVE,
    RGB_MODE_SPARKS,
    RGB_MODE_SOLID,
    RGB_MODE_LAYER_COLOR,
    RGB_MODE_KEY_COLOR,
    RGB_MODE_REACTIVE, RGB_MODE_RIPPLE, RGB_MODE_BREATHING,
    RGB_MODE_WAVE, RGB_MODE_HEATMAP,
};

menu_item_t m_led_array[] =
    {
        // Descripción                 //Acción             //Siguiente menu      ó     //Función
        {menu_led_mode[0], MA_FUNCTION, NONE, &menu_rgb_mode_0},
        {menu_led_mode[1], MA_FUNCTION, NONE, &menu_rgb_mode_1},
        {menu_led_mode[2], MA_FUNCTION, NONE, &menu_rgb_mode_2},
        {menu_led_mode[3], MA_FUNCTION, NONE, &menu_rgb_mode_3},
        {menu_led_mode[4], MA_FUNCTION, NONE, &menu_rgb_mode_4},
        {menu_led_mode[5], MA_FUNCTION, NONE, &menu_rgb_mode_layer_color},
        {menu_led_mode[6], MA_FUNCTION, NONE, &menu_rgb_mode_key_color},
        {menu_led_mode[7], MA_FUNCTION, NONE, &menu_reactive},
        {menu_led_mode[8], MA_FUNCTION, NONE, &menu_ripple},
        {menu_led_mode[9], MA_FUNCTION, NONE, &menu_breathing},
        {menu_led_mode[10], MA_FUNCTION, NONE, &menu_wave},
        {menu_led_mode[11], MA_FUNCTION, NONE, &menu_heatmap},
        {menu_led_mode[12], MA_FUNCTION, NONE, &menu_goto_main},
        {0, MA_END, 0, 0}};

// ------------------LED brightness -------------------------------
/* The levels, finest first. Everything below is generated from this one list -
   the row label, the function behind the row, and the table that maps a stored
   brightness back to a row - so a label can never drift from the value it
   sets. Menu items take a menu_ret (*)(void), so each level needs its own
   function; that is what the X macro is spelling out.

   Fine steps at the bottom because that is where the difference shows: the
   LEDs are far from linear, and everything above about 50% looks much the
   same. menu_selection2() scrolls, and menu_brightness_current() opens the
   menu on the level already set, so the length costs little in practice. */
#define BRIGHTNESS_LEVELS       \
    X(1) X(2) X(3) X(4) X(5)    \
    X(6) X(7) X(8) X(9) X(10)   \
    X(15) X(20) X(25) X(30)     \
    X(35) X(40) X(45) X(50)     \
    X(60) X(70) X(80) X(90)     \
    X(100)

#define X(pct) static menu_ret menu_brightness_##pct(void);
BRIGHTNESS_LEVELS
#undef X

// Same order as the menu items below - menu_brightness_current() maps the
// stored brightness back to a row using this.
#define X(pct) pct,
static const uint8_t menu_brightness_values[] = {BRIGHTNESS_LEVELS};
#undef X

static uint8_t menu_brightness_current(void);

menu_item_t m_led_brightness_array[] =
    {
        // Descripción                 //Acción             //Siguiente menu      ó     //Función
#define X(pct) {#pct " %", MA_FUNCTION, NONE, &menu_brightness_##pct},
        BRIGHTNESS_LEVELS
#undef X
        {"Back", MA_FUNCTION, NONE, &menu_goto_main},
        {0, MA_END, 0, 0}};

// ------------------Screensaver timeout -----------------------
#ifdef SCREENSAVER_MENU_ENABLED
char menu_screensaver_timeout[6][MENU_CHAR_NUM] =
    {
        "Off",
        "30 sec",
        "1 min",
        "10 min",
        "30 min",
        "Back"};
// Same order as the menu items above - menu_screensaver_current() maps the
// stored timeout back to a row using this.
static const uint16_t screensaver_menu_seconds[] = {0, 30, 60, 600, 1800};

menu_item_t m_screensaver_array[] =
    {
        // Descripción                 //Acción             //Siguiente menu      ó     //Función
        {menu_screensaver_timeout[0], MA_FUNCTION, NONE, &menu_screensaver_off},
        {menu_screensaver_timeout[1], MA_FUNCTION, NONE, &menu_screensaver_30sec},
        {menu_screensaver_timeout[2], MA_FUNCTION, NONE, &menu_screensaver_1min},
        {menu_screensaver_timeout[3], MA_FUNCTION, NONE, &menu_screensaver_10min},
        {menu_screensaver_timeout[4], MA_FUNCTION, NONE, &menu_screensaver_30min},
        {menu_screensaver_timeout[5], MA_FUNCTION, NONE, &menu_goto_main},
        {0, MA_END, 0, 0}};
#endif

// ----------------------------------- Menu Array ------------------------------------------

menu_t menu_array[menu_num] =
    {
        // Title                      //Subtitle                      //Item array
        {menu_titles[MAIN_MENU], menu_subtitles[MAIN_MENU], m_main_array},
        //{menu_titles[BLUETOOTH_MENU], menu_subtitles[BLUETOOTH_MENU], &m_bluetooth_array},
        {menu_titles[LED_MODE_MENU], menu_subtitles[LED_MODE_MENU], m_led_array, menu_rgb_mode_current},
        {menu_titles[LED_BRIGHTNESS_MENU], menu_subtitles[LED_BRIGHTNESS_MENU], m_led_brightness_array, menu_brightness_current},
#ifdef SCREENSAVER_MENU_ENABLED
        {menu_titles[SCREENSAVER_MENU], menu_subtitles[SCREENSAVER_MENU], m_screensaver_array, menu_screensaver_current},
#endif
        {menu_titles[FORGET_MENU], menu_subtitles[FORGET_MENU], m_forget_array, NULL},
        {menu_titles[WIFI_SETUP_MENU], menu_subtitles[WIFI_SETUP_MENU], m_wifi_array, NULL},
};

// The OLED task exclusively owns the menu. Input producers only queue events.
static QueueHandle_t events;
static bool leaving;
static TickType_t activity;
static menu_event_t next_event(void)
{
    menu_event_t event;
    if(!events || dd_testing() || !oled_service(false) ||
       xTaskGetTickCount()-activity>=pdMS_TO_TICKS(60000)){
        leaving=true;
        return MENU_HOME;
    }
    if(xQueueReceive(events,&event,pdMS_TO_TICKS(40))!=pdTRUE)return MENU_NONE;
    activity=xTaskGetTickCount();
    return event;
}

static void heading(const char *title,const char *hint)
{
    u8g2_ClearBuffer(&u8g2);
    u8g2_SetFont(&u8g2,u8g2_font_5x7_tf);
    u8g2_DrawStr(&u8g2,1,10,title);
    u8g2_DrawHLine(&u8g2,0,14,128);
    u8g2_DrawStr(&u8g2,1,62,hint);
}

static int pick_item(const char *title,const char *const *names,int count,int current)
{
    if(current<0 || current>=count)current=0;
    xQueueReset(events);
    while(!leaving){
        heading(title,count>4?"L select   R page/back":"L select     R back");
        int first=current>=2 ? current-1 : 0;
        if(first+3>count)first=count>3?count-3:0;
        for(int i=first;i<count && i<first+3;i++){
            int y=24+(i-first)*12;
            if(current==i)u8g2_DrawBox(&u8g2,0,y-7,128,10);
            u8g2_SetDrawColor(&u8g2,current!=i);
            u8g2_DrawUTF8(&u8g2,4,y,names[i]);
            u8g2_SetDrawColor(&u8g2,1);
        }
        u8g2_SendBuffer(&u8g2);
        menu_event_t e;
        do e=next_event();while(e==MENU_NONE);
        if(e==MENU_HOME)return -1;
        if(e==MENU_SELECT)return current;
        int step=count>4?3:1;
        int change=e==MENU_DOWN?1:e==MENU_UP?-1:e==MENU_NEXT?step:-step;
        current=(current+change+count)%count;
    }
    return -1;
}

static void message(const char *text)
{
    heading("Bluetooth","Press to return");
    u8g2_DrawStr(&u8g2,1,33,text);
    u8g2_SendBuffer(&u8g2);
    TickType_t start=xTaskGetTickCount();
    while(xTaskGetTickCount()-start<pdMS_TO_TICKS(1900) && next_event()==MENU_NONE){}
}

static void brightness_feedback(const char *title,int value,bool saved)
{
    heading(title,saved?"Returning to menu":"Press to return");
    char text[20];
    if(saved)snprintf(text,sizeof text,"Saved   %d%%",value);
    else strcpy(text,"Save failed");
    u8g2_SetFont(&u8g2,u8g2_font_7x13B_tf);
    u8g2_DrawStr(&u8g2,(128-u8g2_GetStrWidth(&u8g2,text))/2,40,text);
    u8g2_SendBuffer(&u8g2);
    TickType_t start=xTaskGetTickCount();
    while(!leaving && (!saved || xTaskGetTickCount()-start<pdMS_TO_TICKS(1100))){
        menu_event_t e=next_event();
        if(e==MENU_SELECT || e==MENU_HOME)break;
    }
}

static void wait_for_host(const dd_peer *host)
{
    if(!dd_host_wait(host)){message("Cannot start");return;}
    dd_hosts state;
    uint32_t last=0;
    while(!leaving){
        dd_hosts_read(&state);
        if(state.mode==DD_PAUSED){
            dd_host_cancel();
            message("Paused - try Pair new");
            return;
        }
        if(state.mode==DD_AUTO){
            message(state.connected?"Connected":"Timed out");
            return;
        }
        uint32_t seconds=(state.until-(uint32_t)(esp_timer_get_time()/1000)+999)/1000;
        if(seconds!=last){
            heading(host?"Switch Bluetooth":"Pair new host","Press to cancel");
            char text[24];
            snprintf(text,sizeof text,"Waiting   %lu s",(unsigned long)seconds);
            u8g2_DrawStr(&u8g2,1,26,text);
            u8g2_DrawStr(&u8g2,1,42,host?"Reconnect on that host":"Find DeepDeck on host");
            u8g2_SendBuffer(&u8g2);
            last=seconds;
        }
        menu_event_t e=next_event();
        if(e==MENU_HOME || e==MENU_SELECT)break;
    }
    dd_host_cancel();
}

static menu_ret menu_disconnect_ble(void)
{
    dd_hosts state;
    dd_hosts_read(&state);
    if(!state.connected && state.mode==DD_PAUSED){
        if(!state.count)wait_for_host(NULL);
        else wait_for_host(host_index(&state,state.active)>=0?&state.active:&state.hosts[0]);
    }else message(dd_host_pause()?"Paused - pairing kept":"Could not disconnect");
    return mret_none;
}

static void host_label(char *text,dd_peer peer,bool connected)
{
    snprintf(text,MENU_CHAR_NUM,"%s %02X%02X%02X",connected?"Active":"Host",
             peer.id[3],peer.id[4],peer.id[5]);
}

// Use a snapshot of the chosen address through confirmation. A change in
// list order during an asynchronous removal must not affect another peer.
static void bluetooth_menu(void)
{
    dd_hosts s;
    static char labels[DD_HOSTS][MENU_CHAR_NUM];
    const char *items[DD_HOSTS+4];
    while(!leaving){
        dd_hosts_read(&s);
        items[0]=s.count<DD_HOSTS?"Pair new":"Full - forget a host";
        for(int i=0;i<s.count;i++){
            host_label(labels[i],s.hosts[i],s.connected&&same_host(s.active,s.hosts[i]));
            items[i+1]=labels[i];
        }
        items[s.count+1]=s.count?"Forget all hosts":"No saved hosts";
        items[s.count+2]="Back";
        int choice=pick_item(s.mode==DD_PAUSED?"Bluetooth paused":"Bluetooth",items,s.count+3,0);
        if(choice<0 || choice==s.count+2)return;
        if(!choice){
            if(s.count<DD_HOSTS)wait_for_host(NULL);
            continue;
        }
        bool all=choice==s.count+1;
        if(all&&!s.count)continue;
        dd_peer peer=s.hosts[all?0:choice-1];
        if(!all){
            bool active=s.connected&&same_host(peer,s.active);
            const char *options[]={active?"Disconnect":"Switch to host","Forget host","Back"};
            int op=pick_item(items[choice],options,3,0);
            if(!op){
                if(active){
                    dd_hosts current;dd_hosts_read(&current);
                    if(current.connected && same_host(peer,current.active))
                        message(dd_host_pause()?"Paused - pairing kept":"Could not disconnect");
                }else wait_for_host(&peer);
                continue;
            }
            if(op!=1)continue;
        }
        const char *confirm[]={"Cancel",all?"Forget all hosts":"Forget this host"};
        if(pick_item(all?"Forget all Bluetooth?":items[choice],confirm,2,0)!=1)continue;
        bool ok=true;
        for(int i=0;i<(all?s.count:1);i++){
            dd_peer selected=all?s.hosts[i]:peer;
            if(!dd_host_remove(selected)){ok=false;break;}
            dd_hosts check;
            for(int j=0;j<40;j++){
                vTaskDelay(pdMS_TO_TICKS(25));
                dd_hosts_read(&check);
                if(host_index(&check,selected)<0)break;
            }
            if(host_index(&check,selected)>=0){ok=false;break;}
        }
        if(!ok){message("Check saved hosts");continue;}
        heading("Host forgotten","Press to return");
        u8g2_DrawStr(&u8g2,1,25,"Remove DeepDeck from");
        u8g2_DrawStr(&u8g2,1,37,"Bluetooth on your PC,");
        u8g2_DrawStr(&u8g2,1,49,"then choose Pair new.");
        u8g2_SendBuffer(&u8g2);
        while(next_event()==MENU_NONE){}
    }
}

static menu_ret menu_setup_wifi(void)
{
    if (!dd_setup_active()) {
        if (!dd_setup_control(true)) return mret_none;
        heading("Starting setup","Please wait");
        u8g2_SendBuffer(&u8g2);
        for (int i=0;i<150 && !dd_setup_active() && !leaving;i++) next_event();
    }
    if (!dd_setup_active() || leaving) return mret_exit;
    dd_setup_activity();
    u8g2_ClearBuffer(&u8g2);
    u8g2_SetDrawColor(&u8g2,1);
    u8g2_DrawBox(&u8g2,0,0,64,64);
    u8g2_SetDrawColor(&u8g2,0);
    for (int y=0;y<25;y++) for (int x=0;x<25;x++)
        if ((setup_qr[y]>>x)&1) u8g2_DrawBox(&u8g2,7+2*x,7+2*y,2,2);
    u8g2_SetDrawColor(&u8g2,1);
    u8g2_SetFont(&u8g2,u8g2_font_5x7_tf);
    u8g2_DrawStr(&u8g2,67,8,"Scan to join");
    u8g2_DrawStr(&u8g2,67,19,EXAMPLE_ESP_WIFI_SSID);
    u8g2_DrawStr(&u8g2,67,28,"PW: " EXAMPLE_ESP_WIFI_PASS);
    u8g2_DrawStr(&u8g2,67,39,"192.168.4.1");
    u8g2_DrawStr(&u8g2,67,50,dd_setup_available()?"3m idle exit":"Setup stays");
    u8g2_DrawStr(&u8g2,67,62,"L: Edit code");
    u8g2_SendBuffer(&u8g2);
    while (!leaving && dd_setup_active()) {
        menu_event_t e=next_event();
        if (e==MENU_SELECT) { dd_setup_activity(); dd_pair_start(); return mret_exit; }
        if (e==MENU_HOME) break;
    }
    return mret_none;
}

static menu_ret menu_stop_wifi(void)
{
    const char *actions[]={"Cancel",dd_setup_available()?"Return to saved Wi-Fi":"Off until menu/reboot"};
    if (pick_item("Stop setup?",actions,2,0)==1 && dd_setup_control(false)) return mret_exit;
    return mret_none;
}

static menu_ret menu_contrast(void)
{
    int value=profile_display_contrast();
    while(!leaving){
        char label[26];
        heading("OLED brightness","L save          R cancel");
        snprintf(label,sizeof label,"%d%%   L +/-5    R +/-20",value);
        u8g2_DrawStr(&u8g2,3,29,label);
        u8g2_DrawFrame(&u8g2,3,37,122,10);
        u8g2_DrawBox(&u8g2,4,38,value*120/100,8);
        u8g2_SendBuffer(&u8g2);
        oled_contrast_preview(value);
        menu_event_t e=MENU_NONE;
        // Renew the temporary preview only while the user is on this page.
        for(int j=0;j<250 && e==MENU_NONE;j++)e=next_event();
        if(e==MENU_HOME)break;
        if(e==MENU_SELECT){
            bool saved=profile_display_save_contrast(value)==ESP_OK;
            oled_contrast_preview(0);
            brightness_feedback("OLED brightness",value,saved);
            break;
        }
        if(e!=MENU_NONE)value+=e==MENU_DOWN?5:e==MENU_UP?-5:e==MENU_NEXT?20:-20;
        if(value<10)value=10;
        if(value>100)value=100;
    }
    oled_contrast_preview(0);
    return mret_none;
}

// Keep long names readable on the 25-column display, including the suffix
// assigned when two decks advertise the same local name.
static void info_line(char *out,const char *name,unsigned frame)
{
    unsigned n=strlen(name),start=0;
    if(n>25){
        unsigned pos=(frame*3)%(n-25+9);
        start=pos>3?pos-3:0;
        if(start>n-25)start=n-25;
    }
    snprintf(out,26,"%.25s",name+start);
}

static void info_menu(void)
{
    const char *titles[]={"Bluetooth  1/3","Wi-Fi  2/3","System  3/3"};
    int page=0;
    unsigned frame=0;
    while(!leaving){
        char first[26],second[26],third[26];
        heading(titles[page],"Turn page    Press back");
        if(page==0){
            dd_hosts state;dd_hosts_read(&state);
            if(state.connected)host_label(first,state.active,true);
            else strcpy(first,state.mode==DD_PAUSED?"Paused":"Disconnected");
            snprintf(second,sizeof second,"%u saved hosts",state.count);
            strcpy(third,"DeepDeck");
        }else if(page==1){
            extern void dd_wifi_display(char *,char *,char *);
            char name[32],ip[16],local[65];
            dd_wifi_display(name,ip,local);
            info_line(first,name,frame);
            strcpy(second,ip);
            if(local[0]){
                char address[72];
                snprintf(address,sizeof address,"%s.local",local);
                info_line(third,address,frame);
            }else strcpy(third,"Use IP address");
            wifi_ap_record_t ap;
            if(esp_wifi_sta_get_ap_info(&ap)==ESP_OK){
                char radio[26];
                snprintf(radio,sizeof radio,"Wi-Fi %d dBm  Ch %u  2/3",ap.rssi,ap.primary);
                heading(radio,"Turn page    Press back");
            }
            frame++;
        }else{
            snprintf(first,sizeof first,"FW %s",FIRMWARE_VERSION);
            snprintf(second,sizeof second,"Up %lu s",(unsigned long)(esp_timer_get_time()/1000000));
            snprintf(third,sizeof third,"Free %lu B",(unsigned long)esp_get_free_heap_size());
        }
        u8g2_DrawStr(&u8g2,1,24,first);
        u8g2_DrawStr(&u8g2,1,36,second);
        u8g2_DrawStr(&u8g2,1,48,third);
        u8g2_SendBuffer(&u8g2);
        menu_event_t e=MENU_NONE;
        for(int j=0;j<25 && e==MENU_NONE;j++)e=next_event();
        if(e==MENU_SELECT||e==MENU_HOME)return;
        if(e!=MENU_NONE){page=(page+((e==MENU_UP||e==MENU_PREV)?2:1))%3;frame=0;}
    }
}

void menu_screen(void)
{
    if(!events)return;
    leaving=false;
    activity=xTaskGetTickCount();
    unsigned menu=MAIN_MENU,main_row=0;
    while(!leaving){
        menu_t *m=&menu_array[menu];
        const char *names[32];
        unsigned count=0;
        while(m->menu_item_array[count].action!=MA_END){
            if(count>=32)return;
            names[count]=m->menu_item_array[count].description;
            count++;
        }
        if(menu==MAIN_MENU){
            dd_hosts state;dd_hosts_read(&state);
            for(unsigned i=0;i<count;i++)
                if(m->menu_item_array[i].function_pointer==menu_disconnect_ble)
                    names[i]=state.mode==DD_PAUSED?(state.count?"Reconnect BLE":"Pair Bluetooth"):
                             state.connected?"Disconnect BLE":"Pause Bluetooth";
        }
        if (menu==WIFI_SETUP_MENU) {
            if (dd_setup_active()) names[1]="Show setup QR";
            else count=2;
        }
        unsigned initial=m->current_selection?m->current_selection():menu==MAIN_MENU?main_row:0;
        int row=pick_item(m->title,names,count,initial);
        if(row<0){
            if(menu==MAIN_MENU)return;
            menu=MAIN_MENU;
            continue;
        }
        if(menu==MAIN_MENU)main_row=row;
        menu_item_t item=m->menu_item_array[row];
        if(item.action==MA_MENU)menu=item.next_menu;
        else if(item.action==MA_HOSTS)bluetooth_menu();
        else if(item.action==MA_INFO)info_menu();
        else if(item.action==MA_FUNCTION){
            menu_ret result=item.function_pointer();
            if(result==mret_exit)return;
            if(result==mret_goto_main_menu)menu=MAIN_MENU;
        }
    }
}
void menu_command(encoder_state_t action,bool right)
{
    menu_event_t e;
    if(action==ENC_CW)e=right?MENU_NEXT:MENU_DOWN;
    else if(action==ENC_CCW)e=right?MENU_PREV:MENU_UP;
    else if(action==ENC_BUT_SHORT_PRESS)e=right?MENU_HOME:MENU_SELECT;
    else if(action==ENC_BUT_LONG_PRESS)e=MENU_HOME;
    else return;
    if(events)xQueueSend(events,&e,0);
}
void menu_init(void)
{
    if(!events)events=xQueueCreate(12,sizeof(menu_event_t));
    if(events)xQueueReset(events);
}
uint8_t goto_sleep = false;
menu_ret menu_goto_sleep(void)
{
  ESP_LOGI("menu_goto_sleep", "True!");
  goto_sleep = true;
  while (true)
    ; // To avoid the function to try to render anything on the screen. it works. believe me. If you dont, write me to nick@dsd.dev :)
  return mret_none;
}

menu_ret menu_exit(void)
{
  return mret_exit;
}

// berlinDance() returns void, so it cannot sit in a menu_ret(*)(void) slot directly.
menu_ret menu_berlin_dance(void)
{
  berlinDance();
  return mret_none;
}

menu_ret menu_goto_main(void) 
{
  return mret_goto_main_menu;
}

// ------------------ Screensaver ------------------------------
#ifdef SCREENSAVER_MENU_ENABLED
static menu_ret menu_set_screensaver(uint16_t seconds)
{
  esp_err_t error;

  screensaver_set_timeout_sec(seconds);

  error = nvs_save_screensaver_secs(seconds);
  if (error != ESP_OK)
  {
    ESP_LOGE("MENU_SCREENSAVER", "could not save timeout: %s", esp_err_to_name(error));
  }
  else
  {
    ESP_LOGI("MENU_SCREENSAVER", "timeout set to %d sec", seconds);
  }

  return mret_goto_main_menu;
}

/* Row the cursor should land on when the screensaver menu opens. Picks the
   closest listed value, so a timeout that is not on the list - carried over
   from the older minutes-based NVS key, say - still highlights sensibly. */
uint8_t menu_screensaver_current(void)
{
  uint16_t current = screensaver_get_timeout_sec();
  uint8_t best = 0;
  uint32_t best_delta = 0xFFFFFFFFu;
  uint8_t i;

  for (i = 0; i < sizeof(screensaver_menu_seconds) / sizeof(screensaver_menu_seconds[0]); i++)
  {
    uint32_t delta = (current > screensaver_menu_seconds[i])
                         ? (uint32_t)(current - screensaver_menu_seconds[i])
                         : (uint32_t)(screensaver_menu_seconds[i] - current);
    if (delta < best_delta)
    {
      best_delta = delta;
      best = i;
    }
  }

  return best;
}

menu_ret menu_screensaver_off(void)
{
  return menu_set_screensaver(0);
}

menu_ret menu_screensaver_30sec(void)
{
  return menu_set_screensaver(30);
}

menu_ret menu_screensaver_1min(void)
{
  return menu_set_screensaver(60);
}

menu_ret menu_screensaver_10min(void)
{
  return menu_set_screensaver(600);
}

menu_ret menu_screensaver_30min(void)
{
  return menu_set_screensaver(1800);
}
#endif /* SCREENSAVER_MENU_ENABLED */

menu_ret menu_get_goto_sleep(void)
{
  if (goto_sleep)
  {
    goto_sleep = false;
    ESP_LOGI("menu_get_goto_sleep", "True!");
    return true;
  }
  return goto_sleep;
}

menu_ret menu_send_rgb_mode(uint8_t mode)
{
  rgb_mode_t led_mode;

  if (profile_effect(mode, &led_mode)!=ESP_OK) return mret_none;
  if (nvs_save_led_mode(led_mode)!=ESP_OK) return mret_none;
  rgb_publish(&led_mode, false);

  return mret_none;
}

/* Row the cursor should land on when the LED mode menu opens, so it shows the
   mode that is actually running. Kept in the same order as m_led_array. */
uint8_t menu_rgb_mode_current(void)
{
  rgb_mode_t led_mode;
  uint8_t i;

  rgb_mode_defaults(&led_mode);
  nvs_load_led_mode(&led_mode);

  for (i = 0; i < sizeof(menu_led_mode_values) / sizeof(menu_led_mode_values[0]); i++)
  {
    if (menu_led_mode_values[i] == led_mode.mode)
    {
      return i;
    }
  }

  return 0;
}

/* ------------------ LED brightness ------------------------------ */

static menu_ret menu_set_brightness(uint8_t percent)
{
  rgb_mode_t led_mode;

  uint32_t revision=profile_revision();
  rgb_mode_defaults(&led_mode);
  nvs_load_led_mode(&led_mode);

  led_mode.brightness = percent;
  bool saved=profile_led_at(led_mode,revision)==ESP_OK;
  if(saved)rgb_publish(&led_mode,false);
  brightness_feedback("LED brightness",percent,saved);
  return saved?mret_goto_main_menu:mret_none;
}

/* Closest listed value, so a brightness set over the API to something that is
   not on the list still highlights the nearest row. */
static uint8_t menu_brightness_current(void)
{
  rgb_mode_t led_mode;
  uint8_t best = 0;
  uint16_t best_delta = 0xFFFFu;
  uint8_t i;

  rgb_mode_defaults(&led_mode);
  nvs_load_led_mode(&led_mode);

  for (i = 0; i < sizeof(menu_brightness_values) / sizeof(menu_brightness_values[0]); i++)
  {
    uint16_t delta = (led_mode.brightness > menu_brightness_values[i])
                         ? (uint16_t)(led_mode.brightness - menu_brightness_values[i])
                         : (uint16_t)(menu_brightness_values[i] - led_mode.brightness);
    if (delta < best_delta)
    {
      best_delta = delta;
      best = i;
    }
  }

  return best;
}

#define X(pct)                            \
  static menu_ret menu_brightness_##pct(void) \
  {                                       \
    return menu_set_brightness(pct);      \
  }
BRIGHTNESS_LEVELS
#undef X

// ToDo: Optimize this
menu_ret menu_rgb_mode_0(void)
{
  return menu_send_rgb_mode(0);
}

menu_ret menu_rgb_mode_1(void)
{
  return menu_send_rgb_mode(1);
}

menu_ret menu_rgb_mode_2(void)
{
  return menu_send_rgb_mode(2);
}

menu_ret menu_rgb_mode_3(void)
{
  return menu_send_rgb_mode(3);
}

menu_ret menu_rgb_mode_4(void)
{
  return menu_send_rgb_mode(4);
}

menu_ret menu_rgb_mode_layer_color(void)
{
  return menu_send_rgb_mode(RGB_MODE_LAYER_COLOR);
}

menu_ret menu_rgb_mode_key_color(void)
{
  return menu_send_rgb_mode(RGB_MODE_KEY_COLOR);
}
