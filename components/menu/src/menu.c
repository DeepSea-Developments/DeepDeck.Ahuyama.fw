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

#include "menu_list.h"

enum {
    NONE=-1, MAIN_MENU, LIGHT_MENU, DISPLAY_MENU, DEVICE_MENU,
    LED_MODE_MENU, LED_BRIGHTNESS_MENU,
#ifdef SCREENSAVER_MENU_ENABLED
    SCREENSAVER_MENU,
#endif
    FORGET_MENU, WIFI_SETUP_MENU, menu_num
};

// --------------------Main Menu!-------------------------------
static menu_ret menu_pair(void) { dd_pair_start(); return mret_exit; }
static menu_ret menu_setup_wifi(void);
static menu_ret menu_stop_wifi(void);
static menu_ret menu_contrast(void);
static menu_ret menu_forget(void) { return dd_forget_browsers() ? mret_exit : mret_none; }
#define BACK_ROW {"Back", MA_FUNCTION, NONE, &menu_goto_main}
#define END_ROW {NULL, MA_END, NONE, NULL}

static menu_item_t m_wifi_array[] = {
    {"Start setup", MA_FUNCTION, NONE, &menu_setup_wifi},
    {"Stop setup", MA_FUNCTION, NONE, &menu_stop_wifi},
    BACK_ROW, END_ROW
};
static menu_item_t m_forget_array[] = {
    {"Cancel", MA_FUNCTION, NONE, &menu_goto_main},
    {"Sign out all", MA_FUNCTION, NONE, &menu_forget},
    END_ROW
};
static menu_item_t m_light_array[] = {
    {"Brightness", MA_MENU, LED_BRIGHTNESS_MENU, NULL},
    {"Effect", MA_MENU, LED_MODE_MENU, NULL},
    BACK_ROW, END_ROW
};
static menu_item_t m_display_array[] = {
    {"Brightness", MA_FUNCTION, NONE, &menu_contrast},
#ifdef SCREENSAVER_MENU_ENABLED
    {"Screen timeout", MA_MENU, SCREENSAVER_MENU, NULL},
#endif
    BACK_ROW, END_ROW
};
static menu_item_t m_device_array[] = {
    {"Device info", MA_INFO, NONE, NULL},
    {"Forget browsers", MA_MENU, FORGET_MENU, NULL},
    BACK_ROW, END_ROW
};
menu_item_t m_main_array[] = {
    {"Lighting", MA_MENU, LIGHT_MENU, NULL},
    {"Display", MA_MENU, DISPLAY_MENU, NULL},
    {"Bluetooth", MA_HOSTS, NONE, NULL},
    {"Wi-Fi", MA_MENU, WIFI_SETUP_MENU, NULL},
    {"Device", MA_MENU, DEVICE_MENU, NULL},
    {"Berlin", MA_FUNCTION, NONE, &menu_berlin_dance},
    {"Exit", MA_FUNCTION, NONE, &menu_exit},
    {"Edit code", MA_FUNCTION, NONE, &menu_pair},
    END_ROW
};
_Static_assert(sizeof(m_main_array)/sizeof(*m_main_array)==MENU_ICONS+1,"One icon per main row");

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

static const menu_t menu_array[menu_num] = {
    [MAIN_MENU]={"Settings",NULL,m_main_array,NULL},
    [LIGHT_MENU]={"Lighting",NULL,m_light_array,NULL},
    [DISPLAY_MENU]={"Display",NULL,m_display_array,NULL},
    [DEVICE_MENU]={"Device",NULL,m_device_array,NULL},
    [LED_MODE_MENU]={"LED effect",NULL,m_led_array,menu_rgb_mode_current},
    [LED_BRIGHTNESS_MENU]={"LED level",NULL,m_led_brightness_array,menu_brightness_current},
#ifdef SCREENSAVER_MENU_ENABLED
    [SCREENSAVER_MENU]={"Timeout",NULL,m_screensaver_array,menu_screensaver_current},
#endif
    [FORGET_MENU]={"Sign out all?",NULL,m_forget_array,NULL},
    [WIFI_SETUP_MENU]={"Wi-Fi",NULL,m_wifi_array,NULL}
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

static int pick_led_level(int current,int saved)
{
    const int last=sizeof menu_brightness_values/sizeof *menu_brightness_values-1;
    xQueueReset(events);
    while(!leaving){
        draw_level(&u8g2,"LED level",menu_brightness_values[current],saved);
        u8g2_SendBuffer(&u8g2);
        menu_event_t e;
        do e=next_event();while(e==MENU_NONE);
        if(e==MENU_HOME)return -1;
        if(e==MENU_SELECT)return current;
        current+=e==MENU_DOWN?1:e==MENU_UP?-1:e==MENU_NEXT?3:-3;
        if(current<0)current=0;
        if(current>last)current=last;
    }
    return -1;
}

static void heading(const char *title,const char *hint)
{
    u8g2_ClearBuffer(&u8g2);
    u8g2_SetFont(&u8g2,u8g2_font_5x7_tf);
    u8g2_DrawStr(&u8g2,1,10,title);
    u8g2_DrawHLine(&u8g2,0,14,128);
    u8g2_DrawStr(&u8g2,1,62,hint);
}

static int pick_list(const char *title,const char *const *names,int count,int current,int saved,bool root,
                     const dd_hosts *snapshot)
{
    if(current<0 || current>=count)current=0;
    xQueueReset(events);
    while(!leaving){
        draw_menu_list(&u8g2,title,names,count,current,saved,root);
        u8g2_SendBuffer(&u8g2);
        menu_event_t e;
        do {
            e=next_event();
            if(snapshot && e!=MENU_HOME){
                dd_hosts now;
                dd_hosts_read(&now);
                if(now.connected!=snapshot->connected || now.mode!=snapshot->mode ||
                   now.count!=snapshot->count || !same_host(now.active,snapshot->active))
                    return -2; // rebuild Bluetooth rows after a background reconnect
            }
        }while(e==MENU_NONE);
        if(e==MENU_HOME)return -1;
        if(e==MENU_SELECT)return current;
        int step=count>4?3:1;
        int change=e==MENU_DOWN?1:e==MENU_UP?-1:e==MENU_NEXT?step:-step;
        current=(current+change+count)%count;
    }
    return -1;
}

static int pick_item(const char *title,const char *const *names,int count,int current)
{
    return pick_list(title,names,count,current,-1,false,NULL);
}

static void message(const char *text)
{
    heading("Bluetooth","");
    u8g2_SetFont(&u8g2,u8g2_font_7x13B_tf);
    u8g2_DrawStr(&u8g2,1,39,text);
    u8g2_SendBuffer(&u8g2);
    TickType_t start=xTaskGetTickCount();
    while(xTaskGetTickCount()-start<pdMS_TO_TICKS(1900) && next_event()==MENU_NONE){}
}

static void brightness_feedback(const char *title,int value,bool saved)
{
    heading(title,saved?"":"Press to return");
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

static void host_text(char *text,const dd_hosts *s,dd_peer peer,const char *prefix)
{
    int idx=host_index(s,peer);
    uint8_t name=idx>=0?s->names[idx]:0;
    if(name && name<dd_host_name_count)
        snprintf(text,MENU_CHAR_NUM,"%s%s",prefix,dd_host_names[name]);
    else snprintf(text,MENU_CHAR_NUM,"%s%02X%02X%02X",prefix,peer.id[3],peer.id[4],peer.id[5]);
}

static void rename_host(const dd_hosts *s,dd_peer peer)
{
    int idx=host_index(s,peer);
    if(idx<0)return;
    char title[16];
    snprintf(title,sizeof title,"Name %02X%02X%02X",peer.id[3],peer.id[4],peer.id[5]);
    const char *items[32];
    uint8_t ids[32];
    int n=0,current=0;
    for(unsigned i=0;i<dd_host_name_count;i++){
        if(!host_name_available(s,peer,i))continue;
        if(s->names[idx]==i)current=n;
        ids[n]=i;
        items[n++]=dd_host_names[i];
    }
    items[n]="Back";
    // A radio reconnect does not change the identity being named.
    int pick=pick_list(title,items,n+1,current,current,false,NULL);
    if(pick<0 || pick==n || pick==current)return;
    if(!dd_host_rename(peer,ids[pick])){message("Save failed");return;}
    char result[20];
    snprintf(result,sizeof result,"Saved  %s",ids[pick]?items[pick]:"ID");
    message(result);
}

static void wait_for_host(const dd_peer *host)
{
    if(!dd_host_wait(host)){message("Cannot start");return;}
    dd_hosts state;
    uint32_t last=0;
    while(!leaving){
        dd_hosts_read(&state);
        if(state.mode!=DD_SWITCH && state.mode!=DD_PAIR){
            dd_host_cancel();
            if(state.connected && (!host || same_host(state.active,*host)))message("Connected");
            else if(host && state.mode==DD_WAITING)message("Still listening");
            else message(host?"Not connected":"Pairing ended");
            return;
        }
        int32_t remaining=(int32_t)(state.until-(uint32_t)(esp_timer_get_time()/1000));
        uint32_t seconds=remaining>0?(remaining+999)/1000:0;
        if(seconds!=last){
            heading(host?"Saved device":"Pair new","Press to cancel");
            char text[24];
            u8g2_SetFont(&u8g2,u8g2_font_7x13B_tf);
            if(host){
                char name[MENU_CHAR_NUM];
                host_text(name,&state,*host,"");
                snprintf(text,sizeof text,"%.8s   %lu s",name,(unsigned long)seconds);
            }
            else snprintf(text,sizeof text,"Waiting  %lu s",(unsigned long)seconds);
            u8g2_DrawStr(&u8g2,1,26,text);
            u8g2_DrawStr(&u8g2,1,42,host?"Select DeepDeck":"Find DeepDeck");
            u8g2_SendBuffer(&u8g2);
            last=seconds;
        }
        menu_event_t e=next_event();
        if(e==MENU_HOME || e==MENU_SELECT)break;
    }
    dd_host_cancel();
}

// Hold the selected identity through confirmation, even if the roster changes.
static void bluetooth_menu(void)
{
    dd_hosts s;
    static char labels[DD_HOSTS][MENU_CHAR_NUM];
    const char *items[DD_HOSTS+5];
    while(!leaving){
        dd_hosts_read(&s);
        if(s.mode==DD_OFF){
            const char *off[]={"Turn on","Back"};
            if(pick_item("Bluetooth off",off,2,0)!=0)return;
            message(dd_host_power(true)?"Bluetooth on":"Save failed");
            continue;
        }
        bool waiting=s.mode==DD_WAITING;
        int n=0;
        if(s.count)items[n++]=s.connected?"Disconnect":waiting?"Stop waiting":
            s.mode==DD_PAUSED?"Reconnect":"Pause";
        int first=n;
        for(int i=0;i<s.count;i++){
            const char *status=s.connected && same_host(s.hosts[i],s.active)?"Active ":
                waiting && same_host(s.hosts[i],s.target)?"Waiting ":"Saved ";
            host_text(labels[i],&s,s.hosts[i],status);
            items[n++]=labels[i];
        }
        int pair=n;
        if(s.count<DD_HOSTS)items[n++]="Pair new";
        int power=n;
        items[n++]="Turn off";
        int forget=n;
        if(s.count)items[n++]="Forget all";
        items[n]="Back";
        const char *title=s.mode==DD_PAUSED?"BT on / idle":waiting?"BT waiting":"Bluetooth on";
        int choice=pick_list(title,items,n+1,0,-1,false,&s);
        if(choice==-2)continue;
        if(choice<0 || choice==n)return;
        if(choice==power){
            message(dd_host_power(false)?"Bluetooth off":"Still on");
            continue;
        }
        if(choice==pair){wait_for_host(NULL);continue;}
        if(choice<first){
            if(s.mode==DD_PAUSED)
                wait_for_host(host_index(&s,s.active)>=0?&s.active:&s.hosts[0]);
            else message(dd_host_pause()?"BT on / idle":"Try again");
            continue;
        }
        bool all=choice==forget;
        dd_peer peer=s.hosts[all?0:choice-first];
        char device[MENU_CHAR_NUM];
        host_text(device,&s,peer,"");
        if(!all){
            bool active=s.connected&&same_host(peer,s.active);
            const char *options[]={active?"Disconnect":"Connect","Rename","Forget device","Back"};
            int op=pick_list(device,options,4,0,-1,false,&s);
            if(!op){
                if(active)message(dd_host_pause()?"BT on / idle":"Try again");
                else wait_for_host(&peer);
                continue;
            }
            if(op==1){rename_host(&s,peer);continue;}
            if(op!=2)continue;
        }
        const char *confirm[]={"Cancel",all?"Forget all":"Forget device"};
        if(pick_item(all?"Clear hosts?":device,confirm,2,0)!=1)continue;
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
        if(!ok){message("Check hosts");continue;}
        heading("Host forgotten","");
        u8g2_SetFont(&u8g2,u8g2_font_7x13B_tf);
        u8g2_DrawStr(&u8g2,2,28,"Unpair DeepDeck");
        u8g2_DrawStr(&u8g2,2,44,"on device, then");
        u8g2_DrawStr(&u8g2,2,60,"choose Pair new.");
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
    const char *actions[]={"Cancel",dd_setup_available()?"Use saved Wi-Fi":"Turn off Wi-Fi"};
    if (pick_item("Stop setup?",actions,2,0)==1 && dd_setup_control(false)) return mret_exit;
    return mret_none;
}

static menu_ret menu_contrast(void)
{
    int original=profile_display_contrast(),value=original;
    while(!leaving){
        draw_level(&u8g2,"Display",value,original);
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
            if(state.connected)host_text(first,&state,state.active,"Active ");
            else if(state.mode==DD_WAITING)host_text(first,&state,state.target,"Waiting ");
            else strcpy(first,state.mode==DD_OFF?"Off":state.mode==DD_PAUSED?"On / idle":"On / available");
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
    // Root, group and optional value picker. Remember the cursor per level.
    unsigned path[3]={MAIN_MENU}, cursor[3]={0}, depth=0;
    while(!leaving){
        unsigned menu=path[depth];
        const menu_t *m=&menu_array[menu];
        const char *names[32];
        int count=0;
        while(count<32 && m->menu_item_array[count].action!=MA_END){
            names[count]=m->menu_item_array[count].description;
            count++;
        }
        if(!count || count==32)return;
        if(menu==WIFI_SETUP_MENU){
            if(dd_setup_active())names[0]="Show setup QR";
            else {names[1]="Back";count=2;}
        }
        int saved=m->current_selection?m->current_selection():-1;
        int initial=saved>=0?saved:(int)cursor[depth];
        // Show the actual saved percentage even between preset levels.
        if(menu==LED_BRIGHTNESS_MENU){
            rgb_mode_t led;
            saved=nvs_load_led_mode(&led)==ESP_OK?led.brightness:menu_brightness_values[initial];
        }
#ifdef SCREENSAVER_MENU_ENABLED
        if(menu==SCREENSAVER_MENU && screensaver_get_timeout_sec()!=screensaver_menu_seconds[initial])saved=-1;
#endif
        int row=menu==LED_BRIGHTNESS_MENU?pick_led_level(initial,saved):
            pick_list(m->title,names,count,initial,saved,depth==0,NULL);
        if(row<0 || (menu==WIFI_SETUP_MENU && count==2 && row==1)){
            if(!depth)return;
            depth--;
            continue;
        }
        cursor[depth]=row;
        menu_item_t item=m->menu_item_array[row];
        if(item.action==MA_MENU){
            if(depth+1>=sizeof path/sizeof *path)return;
            path[++depth]=item.next_menu;
            cursor[depth]=0;
        }else if(item.action==MA_HOSTS)bluetooth_menu();
        else if(item.action==MA_INFO)info_menu();
        else if(item.action==MA_FUNCTION){
            menu_ret result=item.function_pointer();
            if(result==mret_exit)return;
            if(result==mret_goto_main_menu && depth)depth--;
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
