// Check dashboard geometry and refresh policy without an OLED or RTOS.
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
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
static void profile_current(dd_layer *layer){
    strcpy(layer->name,"12345678901234");
    for(int i=0;i<4;i++)for(int j=0;j<4;j++)strcpy(layer->key_map_names[i][j],"123456");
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
    if(y==10)strcpy(x?link:bt,s);
    else if(y>30)labels++;
    else if(x==0)strcpy(middle,s);
    if(y!=10)assert(y-(width==7?10:6)>=16);
    mark(x,y-(width==7?10:6),width*strlen(s),width==7?13:8);
}
#define u8g2_DrawUTF8 u8g2_DrawStr
static void u8g2_SendBuffer(unsigned *g){assert(labels==16);frames++;}
#include "dashboard.inc"

int main(void){
    oled_dashboard(false,false);
    assert(!strcmp(bt,"BT off")&&!strcmp(link,"Wi-Fi offline"));
    wifi_connected_oled("AP 192.168.4.1");
    oled_dashboard(false,false);
    assert(!strcmp(link,"AP 192.168.4.1"));
    oled_dashboard(true,false);
    assert(!strcmp(bt,"BT on")&&frames==3);
    wifi_connected_oled("255.255.255.255");
    pending=3;
    oled_dashboard(false,false);
    assert(!strcmp(link,"255.255.255.255")&&!strcmp(bt,"BT off")&&!pending);
    oled_dashboard(false,false);
    assert(frames==4);
    now=UINT32_MAX-200;
    oled_feedback("Volume +",650);
    oled_dashboard(false,false);
    assert(!strcmp(middle,"Volume +"));
    now+=651;
    oled_dashboard(false,false);
    assert(!strcmp(middle,"12345678901234"));
    wifi_connected_oled("Wi-Fi connecting");
    oled_dashboard(false,true);
    assert(!strcmp(link,"Wi-Fi connecting")&&frames==7);
    puts("PASS independent Bluetooth and Wi-Fi, 16 labels, redraw, bounds and feedback expiry");
}
