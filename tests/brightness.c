// Drive the actual brightness callbacks with simulated storage and OLED output.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef enum {MENU_NONE,MENU_SELECT,MENU_HOME,MENU_UP,MENU_DOWN,MENU_NEXT,MENU_PREV} menu_event_t;
typedef enum {mret_none,mret_goto_main_menu} menu_ret;
typedef struct {unsigned brightness;} rgb_mode_t;
typedef unsigned TickType_t;
enum {ESP_OK=0};
static int preview,contrast,led,published,fail,draws;
static bool leaving;
static char last[30];
static unsigned ticks;
static menu_event_t input[8];
static int pos;
static menu_event_t next_event(void){
    ticks+=40;
    assert(ticks<3000);
    return pos<8?input[pos++]:MENU_NONE;
}
static unsigned xTaskGetTickCount(void){return ticks;}
#define pdMS_TO_TICKS(n) (n)
#define heading(a,b) ((void)0)
#define u8g2_SetFont(...) ((void)0)
#define draw_level(u,title,value,saved) do{assert((value)>=1 && (value)<=100);draws++;}while(0)
#define xQueueReset(...) ((void)0)
#define u8g2_SendBuffer(...) ((void)0)
#define u8g2_DrawStr(a,x,y,text) do{assert(strlen(text)<sizeof last);strcpy(last,text);draws++;}while(0)
static void oled_contrast_preview(int v){preview=v;}
static int profile_display_contrast(void){return contrast;}
static int profile_display_save_contrast(int v){if(fail)return -1;contrast=v;return ESP_OK;}
static uint32_t profile_revision(void){return 42;}
static void rgb_mode_defaults(rgb_mode_t *v){v->brightness=1;}
static void nvs_load_led_mode(rgb_mode_t *v){v->brightness=led;}
static int profile_led_at(rgb_mode_t v,uint32_t revision){
    assert(revision==42);
    if(fail)return -1;
    led=v.brightness;
    return ESP_OK;
}
static void rgb_publish(rgb_mode_t *v,bool save){assert(v->brightness==led && !save);published++;}
static void preview_level(int value){assert(value>=1 && value<=100);}
#include "brightness.inc"
static void reset(void){
    ticks=pos=fail=draws=0;
    memset(input,0,sizeof input);
}
int main(void){
    reset();input[0]=MENU_NEXT;input[1]=MENU_DOWN;input[2]=MENU_SELECT;
    assert(pick_led_level(21,90)==22 && draws==3 && !published);
    reset();input[0]=MENU_PREV;input[1]=MENU_UP;input[2]=MENU_SELECT;
    assert(pick_led_level(1,2)==0 && draws==3 && !published);
    reset();input[0]=MENU_DOWN;input[1]=MENU_HOME;
    assert(pick_led_level(5,6)==-1 && !published);
    for(int i=90;i<=100;i+=10){
        reset();
        assert(menu_set_brightness(i)==mret_goto_main_menu && led==i);
        assert(!strcmp(last,i==90?"Saved   90%":"Saved   100%") && ticks>=1100);
    }
    reset();fail=1;input[0]=MENU_SELECT;
    assert(menu_set_brightness(5)==mret_none && published==2 && led==100);
    assert(!strcmp(last,"Save failed"));
    reset();contrast=85;input[0]=MENU_DOWN;input[1]=MENU_SELECT;
    assert(menu_contrast()==mret_none && contrast==90 && !preview && ticks>=1100);
    assert(!strcmp(last,"Saved   90%"));
    reset();input[0]=MENU_NEXT;input[1]=MENU_HOME;
    assert(menu_contrast()==mret_none && contrast==90 && !preview && draws==2);
    reset();fail=1;input[0]=MENU_UP;input[1]=MENU_SELECT;input[2]=MENU_HOME;
    assert(menu_contrast()==mret_none && contrast==90 && !preview && !strcmp(last,"Save failed"));
    puts("PASS LED/OLED save, timed confirmation, cancellation and storage errors");
}
