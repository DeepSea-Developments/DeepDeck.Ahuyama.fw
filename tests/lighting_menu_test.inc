// Drive the OLED lighting workflow with real profile, effect and RGB queues.
#define MENU_CHAR_NUM 23
#include "effect_names.inc"
typedef enum {MENU_NONE,MENU_SELECT,MENU_HOME,MENU_UP,MENU_DOWN,MENU_PREV,MENU_NEXT} menu_event_t;
typedef enum {mret_none} menu_ret;
typedef unsigned TickType_t;
static bool leaving;
static unsigned selected_key;
static const menu_event_t *dial;
static int dial_pos;
#define events shortcut_q
#define pdMS_TO_TICKS(n) (n)
#define xTaskGetTickCount() (unsigned)(now_us/1000)
#define heading(...) ((void)0)
#define u8g2_SetFont(...) ((void)0)
#define u8g2_DrawStr(...) ((void)0)
#define u8g2_DrawFrame(...) ((void)0)
#define u8g2_DrawBox(...) ((void)0)
#define u8g2_SendBuffer(...) ((void)0)
#define draw_level(u,t,n,s) assert((n)>=0 && (n)<=100)
#define draw_menu_list(u,t,items,count,row,saved,root) assert(strlen(t)<=13 && (saved)>=0 && (saved)<(count) && (row)<(count) && strlen(items[row])<=14)
#define TURN(...) dial=(menu_event_t[]){__VA_ARGS__,MENU_NONE};dial_pos=0
static void refresh_lights(void);
static void end_preview(void);
static menu_event_t next_event(void){
    now_us+=1100000;
    refresh_lights();
    assert(dial[dial_pos]!=MENU_NONE);
    return dial[dial_pos++];
}
static int pick_item(const char *title,const char *const *items,int count,int current){
    assert(strlen(title)<=13);
    for(int i=0;i<count;i++)assert(strlen(items[i])<=17);
    while(1){
        menu_event_t e=next_event();
        if(e==MENU_HOME)return -1;
        if(e==MENU_SELECT)return current;
        current=(current+(e==MENU_DOWN?1:-1)+count)%count;
    }
}
#ifndef DD_TEST_BEHAVIOR_API
static bool preview_on;
static void rgb_energy_preview(const dd_energy_settings *v,uint32_t rev){preview_on=v!=NULL;}
#endif
static bool sampling;
static uint8_t sample[3];
static void rgb_color_sample(const uint8_t *rgb,uint32_t revision){
    sampling=rgb!=NULL;
    if(rgb){
        assert(revision==profile_revision());
        memcpy(sample,rgb,3);
    }
}
#define draw_mix(u,h,s) assert((h)>=0 && (h)<360 && (s)>=0 && (s)<=100)
#include "../components/menu/src/lighting_menu.inc"

static void exercise_lighting_menu(void)
{
    keyled_q=1;shortcut_q=2;
    // Keep the scripted turns alive until the containing block ends.
    uint32_t rev=profile_revision();
    TURN(MENU_DOWN,MENU_NEXT,MENU_UP,MENU_PREV,MENU_HOME);
    menu_effects();
    assert(!previewing && profile_revision()==rev && update.profile_sync);
    preview_level(28);
    assert(update.mode.brightness==28 && update.expires && profile_revision()==rev);
    end_preview();
    for(int i=0;i<13;i++){
        unsigned m=menu_led_mode_values[i];
        assert(nvs_save_led_mode(live->effects[m])==ESP_OK);
        rev=profile_revision();
        TURN(MENU_SELECT,MENU_HOME,MENU_HOME);
        menu_effects();
        assert(!previewing && profile_revision()==rev && live->led.mode==m);
    }
    assert(!nvs_save_led_mode(live->effects[RGB_MODE_RIPPLE]));
    light_edit v=active_light();
    for(int n=0;n<=100;n++){
        set_field(&v,SPEED,n);
        assert(field_value(&v,SPEED)==n && v.led.speed);
    }
    v.led.speed=128;
    assert(!nvs_save_led_mode(v.led));
    rev=profile_revision();
    TURN(MENU_SELECT,MENU_SELECT,MENU_NEXT,MENU_HOME,MENU_HOME,MENU_HOME);
    menu_effects();
    assert(live->led.speed==128 && profile_revision()==rev);
    TURN(MENU_SELECT,MENU_SELECT,MENU_NEXT,MENU_SELECT,MENU_HOME,MENU_HOME);
    menu_effects();
    reboot();
    v=active_light();
    assert(field_value(&v,SPEED)==60 && profile_revision()==rev+1);
    assert(live->effects[RGB_MODE_RIPPLE].speed==v.led.speed);
    TURN(MENU_DOWN,MENU_SELECT);
    assert(adjust(&v,SATURATION));
    TURN(MENU_UP,MENU_SELECT);
    assert(adjust(&v,LEVEL));
    uint8_t col[]={17,34,51};
    memcpy(v.led.rgb,col,3);
    TURN(MENU_SELECT,MENU_DOWN,MENU_SELECT,MENU_SELECT,MENU_NEXT,MENU_SELECT,MENU_DOWN,MENU_SELECT,MENU_DOWN,
         MENU_SELECT,MENU_DOWN,MENU_SELECT,MENU_PREV,MENU_SELECT,MENU_DOWN,MENU_SELECT);
    assert(choose_color(&v));
    assert(v.led.rgb[0]==33 && v.led.rgb[1]==35 && v.led.rgb[2]==35);
    end_preview();
    TURN(MENU_DOWN,MENU_SELECT);
    assert(choose_color(&v) && !memcmp(v.led.rgb,swatches[0].rgb,3));
    end_preview();
    TURN(MENU_HOME);
    assert(!choose_color(&v));
    end_preview();
    rev=profile_revision();
    memcpy(v.led.rgb,col,3);
    // Cancel a channel edit, then switch methods without carrying the draft over.
    TURN(MENU_SELECT,MENU_DOWN,MENU_SELECT,MENU_SELECT,MENU_NEXT,MENU_SELECT,MENU_HOME,
         MENU_UP,MENU_SELECT,MENU_SELECT);
    assert(choose_color(&v) && !memcmp(v.led.rgb,col,3) && !memcmp(sample,col,3));
    end_preview();
    TURN(MENU_SELECT,MENU_UP,MENU_SELECT,MENU_UP,MENU_SELECT);
    assert(!choose_color(&v) && !memcmp(v.led.rgb,col,3));
    end_preview();
    TURN(MENU_SELECT,MENU_SELECT,MENU_DOWN,MENU_UP,MENU_NEXT,MENU_PREV,MENU_SELECT);
    assert(choose_color(&v) && sampling && !memcmp(sample,col,3));
    assert(!memcmp(v.led.rgb,col,3) && profile_revision()==rev);
    end_preview();
    assert(!sampling);
    // Hue wraps in both directions. Right turns change saturation only.
    memcpy(v.led.rgb,(uint8_t[]){255,0,0},3);
    TURN(MENU_SELECT,MENU_SELECT,MENU_UP,MENU_PREV,MENU_SELECT);
    assert(choose_color(&v) && sample[0]==255 && sample[1]==12 && sample[2]==37);
    end_preview();
    TURN(MENU_SELECT,MENU_SELECT,MENU_DOWN,MENU_NEXT,MENU_NEXT,MENU_HOME,MENU_HOME,MENU_HOME);
    assert(!choose_color(&v) && v.led.rgb[1]==12);
    end_preview();
    memset(v.led.rgb,0,3);
    TURN(MENU_SELECT,MENU_SELECT,MENU_DOWN,MENU_SELECT);
    assert(choose_color(&v) && sample[0]==255 && sample[1]==25 && sample[2]==0);
    end_preview();
    memset(v.led.rgb,255,3);
    TURN(MENU_SELECT,MENU_SELECT,MENU_NEXT,MENU_PREV,MENU_PREV,MENU_SELECT);
    assert(choose_color(&v) && sample[0]==255 && sample[1]==255 && sample[2]==255);
    end_preview();
    for(int h=0;h<360;h++){
        uint32_t r,g,b;
        hsv2rgb(h,100,100,&r,&g,&b);
        int hue,sat,peak;
        mix_origin((uint8_t[]){r,g,b},&hue,&sat,&peak);
        assert(hue==h && sat==100 && peak==255);
    }
    assert(profile_revision()==rev && !sampling);
    // Exercise the full Color -> Custom color -> Hue & saturation -> Save path and reboot.
    v=active_light();
    rgb_mode_t old=v.led;
    TURN(MENU_SELECT,MENU_DOWN,MENU_SELECT,MENU_SELECT,MENU_SELECT,MENU_DOWN,MENU_PREV,
         MENU_SELECT,MENU_HOME,MENU_HOME);
    menu_effects();
    assert(!sampling && !previewing && profile_revision()==rev+1);
    rgb_mode_t mixed=live->led;
    assert(memcmp(old.rgb,mixed.rgb,3) && mixed.brightness==old.brightness);
    reboot();
    assert(!memcmp(&live->led,&mixed,sizeof mixed));
    v=active_light();
    v.slot=1;
    memcpy(v.fallback,col,3);
    TURN(MENU_SELECT,MENU_SELECT,MENU_SELECT);
    assert(choose_color(&v) && !memcmp(sample,col,3));
    end_preview();
    v=active_light();
    assert(select_palette(&v,false));
    memcpy(v.color,col,3);
    preview(&v);
    assert(update.slot==17 && !memcmp(update.color,col,3));
    assert(save_light(&v));
    reboot();
    assert(!memcmp(&live->palette[current_layout].layer_color,col,3));
    v=active_light();
    v.slot=1;
    memcpy(v.color,col,3);
    preview(&v);
    assert(update.slot==1 && save_light(&v));
    assert(!memcmp(&live->palette[current_layout].key_map_colors[0][0],col,3));
    // A newer edit in another client wins, even after preview renewal.
    preview(&v);
    assert(!previewing);
    TURN(MENU_SELECT);
    assert(!save_light(&v));
    TURN(MENU_SELECT,MENU_HOME);
    menu_highlight();
    assert(live->energy.highlight);
    TURN(MENU_DOWN,MENU_SELECT,MENU_NEXT,MENU_SELECT,MENU_HOME);
    menu_highlight();
    assert(live->energy.fade_ms==500 && !preview_on);
    TURN(MENU_SELECT,MENU_NEXT,MENU_SELECT,MENU_DOWN,MENU_SELECT,MENU_DOWN,MENU_SELECT,
         MENU_DOWN,MENU_SELECT,MENU_DOWN,MENU_SELECT,MENU_HOME);
    menu_idle();
    assert(live->energy.dim_seconds==60 && live->energy.dim_percent==21 && live->energy.off_seconds==61);
    TURN(MENU_DOWN,MENU_DOWN,MENU_SELECT,MENU_UP,MENU_SELECT,MENU_HOME);
    menu_idle();
    assert(!live->energy.off_seconds && !previewing && !preview_on);
    puts("PASS lighting menus, preview expiry, cancellation, speed, RGB, palettes, stale edits, idle and persistence");
}
