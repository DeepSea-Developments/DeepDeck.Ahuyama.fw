// Host preview with the same font, driver geometry and draw routine as the board.
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "menu_list.h"

int main(int argc,char **argv)
{
    static u8g2_t panel;
    assert(argc>=5);
    u8g2_Setup_ssd1306_i2c_128x64_noname_f(&panel,U8G2_R0,NULL,NULL);
    const char *title=argv[1];
    int count=argc-4,current=atoi(argv[2]),saved=atoi(argv[3]);
    bool root=!strcmp(title,"Settings");
    assert(current>=0 && current<count && count<=32);
    assert(!root || count==MENU_ICONS);
    const char *names[32];
    u8g2_SetFont(&panel,u8g2_font_7x13B_tf);
    for(int i=0;i<count;i++){
        names[i]=argv[4+i];
        int end=(root || saved>=0 ? 22 : 5)+u8g2_GetStrWidth(&panel,names[i]);
        assert(end<=(root?114:126));
    }
    char pos[24];
    snprintf(pos,sizeof pos,"%d/%d",current+1,count);
    if(count>1)assert(u8g2_GetStrWidth(&panel,title)+u8g2_GetStrWidth(&panel,pos)<119);
    if(!strcmp(title,"Hue / Sat")){
        int h=atoi(names[0]),sat=atoi(names[1]);
        assert(h>=0 && h<360 && sat>=0 && sat<=100);
        draw_mix(&panel,h,sat);
    }else if(count==1 && saved>=0){
        draw_level(&panel,title,atoi(names[0]),saved);
    }else if(count==1){
        u8g2_ClearBuffer(&panel);
        u8g2_SetFont(&panel,u8g2_font_5x7_tf);
        u8g2_DrawStr(&panel,1,10,title);
        u8g2_DrawHLine(&panel,0,14,128);
        u8g2_SetFont(&panel,u8g2_font_7x13B_tf);
        u8g2_DrawStr(&panel,(128-u8g2_GetStrWidth(&panel,names[0]))/2,40,names[0]);
    }else draw_menu_list(&panel,title,names,count,current,saved,root);
    assert(fwrite(u8g2_GetBufferPtr(&panel),1,1024,stdout)==1024);
}
