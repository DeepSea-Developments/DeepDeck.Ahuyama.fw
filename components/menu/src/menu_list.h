#pragma once
#include <stdbool.h>
#include <stdio.h>
#include "u8g2.h"

// Left-to-right row masks for the main menu. One 11 px glyph per action.
static const uint16_t menu_glyphs[][11]={
    {0x020,0x222,0x104,0x070,0x0f8,0x5fd,0x0f8,0x070,0x104,0x222,0x020},
    {0,0x3fe,0x401,0x401,0x401,0x401,0x401,0x3fe,0x020,0x0f8,0},
    {0x020,0x030,0x228,0x124,0x068,0x030,0x068,0x124,0x228,0x030,0x020},
    {0,0x0f8,0x306,0x401,0x0f8,0x104,0,0x070,0x020,0,0},
    {0x0f8,0x104,0x222,0x401,0x471,0x421,0x421,0x471,0x202,0x104,0x0f8},
    {0,0x0d8,0x0d8,0x603,0x623,0x070,0x0f8,0x1fc,0x1dc,0,0},
    {0x3c0,0x200,0x208,0x204,0x202,0x2ff,0x202,0x204,0x208,0x200,0x3c0}, // exit
    {0,0,0x380,0x440,0x440,0x47f,0x445,0x445,0x380,0,0}, // key
};
#define MENU_ICONS (sizeof menu_glyphs/sizeof *menu_glyphs)

static void draw_menu_list(u8g2_t *u,const char *title,const char *const *names,
                           int count,int current,int saved,bool root)
{
    // Keep the entire header above the physical yellow/blue boundary.
    char position[8];
    snprintf(position,sizeof position,"%u/%u",(unsigned)(current+1),(unsigned)count);
    u8g2_ClearBuffer(u);
    u8g2_SetDrawColor(u,1);
    u8g2_SetFont(u,u8g2_font_7x13B_tf);
    u8g2_SetFontMode(u,1);
    u8g2_DrawStr(u,3,11,title);
    u8g2_DrawStr(u,125-u8g2_GetStrWidth(u,position),11,position);

    int first=current>0?current-1:0;
    if(first+3>count)first=count>3?count-3:0;
    for(int i=first;i<count && i<first+3;i++){
        int y=16+(i-first)*16;
        if(i==current){
            if(root){
                // Crest at the leading edge of the navigation chevron.
                static const uint8_t edge[]={107,109,110,111,112,112,111,110,
                                              108,106,105,104,104,105,106,108};
                u8g2_DrawRBox(u,0,y,100,16,3);
                for(int j=0;j<16;j++)u8g2_DrawHLine(u,95,y+j,edge[j]-95);
            }else u8g2_DrawRBox(u,0,y,128,16,3);
        }
        u8g2_SetDrawColor(u,i!=current);
        if(root){
            for(int r=0;r<11;r++)
                for(int c=0;c<11;c++)
                    if(menu_glyphs[i][r]&(0x400>>c))u8g2_DrawPixel(u,c+5,r+y+2);
        }else if(i==saved){
            for(int k=0;k<2;k++){
                u8g2_DrawLine(u,5,y+8+k,8,y+11+k);
                u8g2_DrawLine(u,8,y+11+k,15,y+4+k);
            }
        }
        int x=root||saved>=0?22:5;
        u8g2_DrawStr(u,x,y+12,names[i]);
        // Exit precedes Edit code, the last row reached by wrapping up.
        if(root && i==current && i!=count-2){
            u8g2_SetDrawColor(u,1);
            u8g2_DrawLine(u,116,y+4,120,y+8);
            u8g2_DrawLine(u,120,y+8,116,y+12);
            u8g2_DrawLine(u,117,y+4,121,y+8);
            u8g2_DrawLine(u,121,y+8,117,y+12);
        }
        u8g2_SetDrawColor(u,1);
    }
    u8g2_SetFontMode(u,0);
}

// Half an elliptical dial, mirrored left to right. Each spoke runs from
// the outside to the inside. No floating point or extra framebuffer.
static void draw_level(u8g2_t *u,const char *title,int value,int saved)
{
    static const uint8_t spokes[][4]={
        {49,2,40,2},{48,7,39,6},{45,12,37,10},{42,17,34,14},{37,21,30,17},
        {32,25,26,20},{26,28,21,22},{19,30,16,24},{12,32,10,25},{4,33,3,26}
    };
    char digits[8];
    u8g2_ClearBuffer(u);
    u8g2_SetDrawColor(u,1);
    u8g2_SetFont(u,u8g2_font_7x13B_tf);
    u8g2_DrawStr(u,3,11,title);
    u8g2_SetFont(u,u8g2_font_5x7_tf);
    snprintf(digits,sizeof digits,"%d%%",saved);
    int x=124-u8g2_GetStrWidth(u,digits);
    u8g2_DrawStr(u,x,10,digits);
    u8g2_DrawLine(u,x-10,7,x-8,9);
    u8g2_DrawLine(u,x-8,9,x-4,5);
    u8g2_DrawStr(u,3,62,"L Save");
    u8g2_DrawStr(u,85,62,"R Cancel");

    for(int i=0;i<20;i++){
        const uint8_t *p=spokes[i<10?i:19-i];
        int side=i<10?-1:1;
        int x0=64+side*p[0],y0=51-p[1],x1=64+side*p[2],y1=51-p[3];
        bool lit=i*5<value;
        int width=lit?1:0;
        if(!lit){x1=x0+(x1-x0)/3;y1=y0+(y1-y0)/3;}
        for(int t=-width;t<=width;t++){
            int dx=p[1]>17?t:0,dy=p[1]>17?0:t;
            u8g2_DrawLine(u,x0+dx,y0+dy,x1+dx,y1+dy);
        }
    }
    // Two suns mark the dim and bright ends of the dial.
    u8g2_DrawCircle(u,6,47,2,U8G2_DRAW_ALL);
    u8g2_DrawDisc(u,121,47,2,U8G2_DRAW_ALL);
    for(int k=-1;k<=1;k++){
        u8g2_DrawPixel(u,121+4*k,47-4);
        u8g2_DrawPixel(u,121+4*k,47+4);
    }
    u8g2_DrawPixel(u,117,47);
    u8g2_DrawPixel(u,125,47);

    snprintf(digits,sizeof digits,"%d",value);
    u8g2_SetFont(u,u8g2_font_helvB18_tn);
    int w=u8g2_GetStrWidth(u,digits);
    int left=(128-w-10)/2;
    u8g2_DrawStr(u,left,49,digits);
    u8g2_SetFont(u,u8g2_font_7x13B_tf);
    u8g2_DrawStr(u,left+w+3,48,"%");
}

// Horizontal hue wraps, vertical saturation runs from white to vivid.
// Keep the two labels above the OLED's yellow/blue boundary.
static void draw_mix(u8g2_t *u,unsigned hue,unsigned sat)
{
    char label[16];
    u8g2_ClearBuffer(u);
    u8g2_SetDrawColor(u,1);
    u8g2_SetFont(u,u8g2_font_7x13B_tf);
    snprintf(label,sizeof label,"L Hue %u",hue);
    u8g2_DrawStr(u,0,11,label);
    snprintf(label,sizeof label,"R Sat %u",sat);
    u8g2_DrawStr(u,128-u8g2_GetStrWidth(u,label),11,label);
    u8g2_DrawRFrame(u,1,16,126,34,4);
    for(int x=7;x<=121;x+=19)
        for(int y=21;y<=45;y+=6)u8g2_DrawPixel(u,x,y);
    int x=7+(hue*114+180)/360,y=45-(sat*24+50)/100;
    u8g2_DrawLine(u,x,16,x,18);
    u8g2_DrawLine(u,1,y,3,y);
    u8g2_DrawDisc(u,x,y,3,U8G2_DRAW_ALL);
    u8g2_SetDrawColor(u,0);
    u8g2_DrawDisc(u,x,y,1,U8G2_DRAW_ALL);
    u8g2_SetDrawColor(u,1);
    u8g2_DrawStr(u,1,63,"L Save");
    u8g2_DrawStr(u,71,63,"R Cancel");
}
