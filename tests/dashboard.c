// Check dashboard geometry and refresh policy without an OLED or RTOS.
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "display_prefs.h"
#define MATRIX_ROWS 4
#define MATRIX_COLS 4
#define portMUX_INITIALIZER_UNLOCKED 0
#define pdMS_TO_TICKS(n) (n)
#define portENTER_CRITICAL(m) assert(!(*(m))++)
#define portEXIT_CRITICAL(m) assert((*(m))--==1)
typedef uint32_t TickType_t;
typedef unsigned portMUX_TYPE;
typedef struct { char name[15]; char key_map_names[4][4][7]; } dd_layer;

static unsigned now,layer_recieve_q=1,led_recieve_q=2,pending,frames,labels;
static unsigned u8g2,width;
static const unsigned u8g2_font_5x7_tf=5,u8g2_font_7x13B_tf=7;
static char bt[24],link[24],middle[32];
static bool used[64][128];
static unsigned xTaskGetTickCount(void){return now;}
static void strlcpy(char *dest,const char *s,size_t n){snprintf(dest,n,"%s",s);}
static bool xQueueReceive(unsigned q,uint8_t *value,unsigned wait){
    if(!(pending&q))return false;
    pending&=~q;*value=7;return true;
}
static dd_display_settings prefs;
static unsigned contrast,contrast_calls,glyph_count,fallback;
static bool symbols;
static uint8_t profile_display_contrast(void){return dd_display_percent(&prefs);}
static unsigned profile_display(dd_display_settings *out,dd_layer *layer){
    *out=prefs;
    strcpy(layer->name,"12345678901234");
    for(int i=0;i<4;i++)for(int j=0;j<4;j++)strcpy(layer->key_map_names[i][j],"123456");
    if(symbols){strcpy(layer->key_map_names[0][0],"⌘⇧");strcpy(layer->key_map_names[1][2],"🦀");}
    return 0;
}
static void u8g2_ClearBuffer(unsigned *g){memset(used,0,sizeof used);labels=0;}
static void u8g2_SetFont(unsigned *g,unsigned font){width=font;}
static void mark(int x,int y,int w,int h){
    assert(x>=0&&y>=0&&x+w<=128&&y+h<=64);
    for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++){
        assert(!used[j][i]);used[j][i]=true;
    }
}
static void u8g2_DrawHLine(unsigned *g,int x,int y,int w){mark(x,y,w,1);}
static void u8g2_DrawStr(unsigned *g,int x,int y,const char *s){
    if(!strcmp(s,"?"))fallback++;
    if(y==10)strcpy(x?link:bt,s);
    else if(y>30)labels++;
    else if(x==0)strcpy(middle,s);
    if(y!=10)assert(y-(width==7?10:6)>=16);
    mark(x,y-(width==7?10:6),width*strlen(s),width==7?13:8);
}
#define u8g2_DrawUTF8 u8g2_DrawStr
static void u8g2_DrawBitmap(unsigned *g,int x,int y,int w,int h,const uint8_t *data){
    assert(data && w==1 && h==7);
    mark(x,y,w*8,h);glyph_count++;
}
static void u8g2_SetContrast(unsigned *g,unsigned n){contrast=n;contrast_calls++;}
static void u8g2_SendBuffer(unsigned *g){if(!symbols)assert(labels==16);frames++;}
#include "dashboard.inc"

int main(void){
    oled_dashboard("BT off",false);
    assert(!strcmp(bt,"BT off")&&!strcmp(link,"Wi-Fi offline"));
    wifi_connected_oled("AP 192.168.4.1");
    oled_dashboard("BT off",false);
    assert(!strcmp(link,"AP 192.168.4.1"));
    oled_dashboard("BT on",false);
    assert(!strcmp(bt,"BT on")&&frames==3);
    wifi_connected_oled("255.255.255.255");
    pending=3;
    oled_dashboard("BT off",false);
    assert(!strcmp(link,"255.255.255.255")&&!strcmp(bt,"BT off")&&!pending);
    oled_dashboard("BT off",false);
    assert(frames==4);
    now=UINT32_MAX-200;
    oled_feedback("Volume +",650);
    oled_dashboard("BT off",false);
    assert(!strcmp(middle,"Volume +"));
    now+=651;
    oled_dashboard("BT off",false);
    assert(!strcmp(middle,"12345678901234"));
    wifi_connected_oled("Wi-Fi connecting");
    oled_dashboard("BT off",true);
    assert(!strcmp(link,"Wi-Fi connecting")&&frames==7);
    prefs.icons[0]=1;
    symbols=true;
    oled_dashboard("BT off",true);
    assert(glyph_count==3 && fallback==1);
    prefs.compact=1;
    oled_dashboard("BT on",true);
    assert(glyph_count==4 && labels<16);
    oled_feedback("Return Right",600);
    oled_dashboard("BT on",false);
    assert(!strcmp(middle,"Return Right") && glyph_count==4);
    oled_update_contrast(false);
    assert(contrast>=200 && contrast_calls==1);
    oled_update_contrast(false);
    assert(contrast_calls==1);
    oled_contrast_preview(10);
    oled_update_contrast(false);
    assert(contrast==32);
    oled_contrast_preview(0);
    oled_update_contrast(false);
    assert(contrast>=200);
    now=UINT32_MAX-200;
    oled_contrast_preview(100);
    oled_update_contrast(false);
    assert(contrast==255);
    now+=20001;
    oled_update_contrast(false);
    assert(contrast<255);
    unsigned count=contrast_calls;
    oled_update_contrast(true);
    oled_update_contrast(false);
    assert(contrast_calls==count+1);
    wifi_connected_oled("AP 255.255.255.255");
    oled_dashboard("BT idle",false);
    unsigned before=frames;
    oled_dashboard("BT wait",false);
    assert(frames==before+1 && !strcmp(bt,"BT wait"));
    oled_dashboard("BT wait",false);
    assert(frames==before+1);
    oled_dashboard("BT pair",false);
    assert(frames==before+2 && !strcmp(bt,"BT pair"));
    puts("PASS compact dashboard, glyphs, fallback, contrast cancel, rollover and wake");
    puts("PASS independent Bluetooth and Wi-Fi, 16 labels, redraw, bounds and feedback expiry");
}
