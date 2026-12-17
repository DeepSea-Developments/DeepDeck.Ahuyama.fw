#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { DD_OLED_ICONS=10, DD_OLED_DEFAULT=80, DD_OLED_BYTES=128*64/8 };
typedef struct {
    uint8_t contrast; // A zero from an older profile means the default.
    uint8_t compact;
    uint8_t icons[10];
    uint8_t reserved[36];
} dd_display_settings;
_Static_assert(sizeof(dd_display_settings)==48,"Keep the display record fixed");

static inline bool dd_display_contrast_ok(unsigned n){return n>=10 && n<=100;}
static inline uint8_t dd_display_percent(const dd_display_settings *s)
{
    return s->contrast?s->contrast:DD_OLED_DEFAULT;
}
static inline bool dd_display_valid(const dd_display_settings *s)
{
    if(s->compact>1 || (s->contrast && !dd_display_contrast_ok(s->contrast)))return false;
    for(unsigned i=0;i<sizeof s->icons;i++)if(s->icons[i]>DD_OLED_ICONS)return false;
    for(unsigned i=0;i<sizeof s->reserved;i++)if(s->reserved[i])return false;
    return true;
}
static inline void dd_display_create(dd_display_settings *s,unsigned i,int source)
{
    if(i<10)s->icons[i]=source>=0 && source<10?s->icons[source]:0;
}
static inline void dd_display_move(dd_display_settings *s,int from,int to)
{
    if(from<0 || from>=10 || to<0 || to>=10 || from==to)return;
    uint8_t icon=s->icons[from];
    if(from<to)memmove(s->icons+from,s->icons+from+1,to-from);
    else memmove(s->icons+to+1,s->icons+to,from-to);
    s->icons[to]=icon;
}
static inline void dd_display_remove(dd_display_settings *s,unsigned i)
{
    if(i>=10)return;
    memmove(s->icons+i,s->icons+i+1,9-i);
    s->icons[9]=0;
}
static inline bool dd_art_visible(const uint8_t *data)
{
    bool light=false,dark=false;
    for(unsigned i=0;i<DD_OLED_BYTES;i++){
        if(data[i])light=true;
        if(data[i]!=255)dark=true;
    }
    return light && dark;
}
static inline bool dd_art_decode(const char *hex,uint8_t *data)
{
    if(!hex || strlen(hex)!=DD_OLED_BYTES*2)return false;
    for(unsigned i=0;i<DD_OLED_BYTES*2;i++){
        char c=hex[i];
        unsigned value;
        if(c>='0' && c<='9')value=c-'0';
        else if(c>='a' && c<='f')value=c-'a'+10;
        else return false;
        if(i&1)data[i/2]|=value;
        else data[i/2]=value<<4;
    }
    return dd_art_visible(data);
}
