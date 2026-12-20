#pragma once
#include <stdbool.h>
#include <stdio.h>
#include "u8g2.h"

// Left-to-right row masks for the main menu. One 11 px glyph per action.
static const uint16_t menu_glyphs[][11]={
    {0,0,0x380,0x440,0x440,0x47f,0x445,0x445,0x380,0,0}, // key
    {0x020,0x222,0x104,0x070,0x0f8,0x5fd,0x0f8,0x070,0x104,0x222,0x020},
    {0,0x3fe,0x401,0x401,0x401,0x401,0x401,0x3fe,0x020,0x0f8,0},
    {0x020,0x030,0x228,0x124,0x068,0x030,0x068,0x124,0x228,0x030,0x020},
    {0,0x0f8,0x306,0x401,0x0f8,0x104,0,0x070,0x020,0,0},
    {0x0f8,0x104,0x222,0x401,0x471,0x421,0x421,0x471,0x202,0x104,0x0f8},
    {0,0x0d8,0x0d8,0x603,0x623,0x070,0x0f8,0x1fc,0x1dc,0,0},
    {0x3c0,0x200,0x208,0x204,0x202,0x2ff,0x202,0x204,0x208,0x200,0x3c0},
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
        if(i==current)u8g2_DrawRBox(u,0,y,128,16,3);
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
        if(root && i==current && i+1<count){
            u8g2_DrawLine(u,116,y+4,120,y+8);
            u8g2_DrawLine(u,120,y+8,116,y+12);
        }
        u8g2_SetDrawColor(u,1);
    }
    u8g2_SetFontMode(u,0);
}
