#pragma once
#include <stdbool.h>
#include <stdint.h>

// APDS directions 1..6 are Up, Down, Left, Right, Near, Far.
typedef struct {
    bool compound, feedback;
    uint8_t sensitivity;
    uint16_t window, cooldown;
} dd_wave_options;
#define DD_WAVE_TAG UINT32_C(0x57410000)
static inline dd_wave_options dd_wave_default(bool fresh)
{
    return (dd_wave_options){fresh,true,1,800,500};
}
static inline uint32_t dd_wave_pack(dd_wave_options v)
{
    return DD_WAVE_TAG | v.compound | (v.feedback<<1) | (v.sensitivity<<2) |
           ((v.window/100)<<4) | ((v.cooldown/100)<<9);
}
static inline dd_wave_options dd_wave_unpack(uint32_t n)
{
    if(!n)return dd_wave_default(false);
    return (dd_wave_options){n&1,n&2,(n>>2)&3,((n>>4)&31)*100,((n>>9)&15)*100};
}
static inline bool dd_wave_valid(uint32_t n)
{
    if(!n)return true;
    dd_wave_options v=dd_wave_unpack(n);
    return n==dd_wave_pack(v) && v.sensitivity<=2 && v.window>=300 &&
           v.window<=2000 && v.cooldown>=100;
}
typedef struct {
    uint32_t started, ended;
    uint8_t first, clear;
    bool cooling;
} dd_wave_state;
enum {
    WAVE_IDLE, WAVE_FIRST, WAVE_OK, WAVE_WRONG, WAVE_TIMEOUT,
    WAVE_CANCEL, WAVE_INACTIVE, WAVE_WAIT, WAVE_SIMPLE
};
typedef struct { uint8_t status, first, last; } dd_wave_event;

static inline uint8_t dd_opposite(uint8_t d) {return ((d-1)^1)+1;}
static inline dd_wave_event dd_wave_finish(dd_wave_state *s,uint32_t now,uint8_t status,uint8_t last)
{
    dd_wave_event out={status,s->first,last};
    *s=(dd_wave_state){.cooling=true,.ended=now};
    return out;
}
static inline dd_wave_event dd_wave_tick(dd_wave_state *s,dd_wave_options cfg,uint32_t now,bool clear)
{
    if(s->first && now-s->started>=cfg.window)
        return dd_wave_finish(s,now,WAVE_TIMEOUT,0);
    if(s->cooling){
        if(!clear)s->clear=0;
        else if(s->clear<2)s->clear++;
        if(s->clear==2 && now-s->ended>=cfg.cooldown)s->cooling=false;
    }
    return (dd_wave_event){0};
}
static inline dd_wave_event dd_wave_pass(dd_wave_state *s,dd_wave_options cfg,uint32_t now,uint8_t d)
{
    if(!d || d>6)return (dd_wave_event){0};
    if(!cfg.compound)return (dd_wave_event){WAVE_SIMPLE,d,d};
    if(s->cooling){
        s->clear=0;
        return (dd_wave_event){WAVE_WAIT,0,d};
    }
    if(s->first){
        if(now-s->started>=cfg.window)return dd_wave_finish(s,now,WAVE_TIMEOUT,d);
        return dd_wave_finish(s,now,dd_opposite(s->first)==d?WAVE_OK:WAVE_WRONG,d);
    }
    if(d>4)return (dd_wave_event){WAVE_INACTIVE,0,d};
    s->first=d;
    s->started=now;
    return (dd_wave_event){WAVE_FIRST,d,0};
}
