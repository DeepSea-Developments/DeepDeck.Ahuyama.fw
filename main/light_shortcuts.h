#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// Outside HID, plugin, layer and macro ranges. Stored using existing 16-bit action fields.
enum {
    DD_LIGHT_TOGGLE=420, DD_LIGHT_NEXT, DD_LIGHT_PREV,
    DD_LIGHT_BRIGHTER, DD_LIGHT_DIMMER, DD_LIGHT_FASTER, DD_LIGHT_SLOWER
};
static inline bool dd_is_light(uint16_t action)
{
    return action>=DD_LIGHT_TOGGLE && action<=DD_LIGHT_SLOWER;
}
// Route a release using the press-time assignment, even across a layer change.
static inline bool dd_light_key(uint16_t *held,unsigned pos,uint16_t action,bool down)
{
    if(pos>=16)return false;
    uint16_t bit=1u<<pos;
    bool lighting=down ? dd_is_light(action) : (*held&bit)!=0;
    if(down && lighting)*held|=bit;
    else *held&=~bit;
    return lighting;
}

// Only the RGB task edits this working copy. Do not hold the profile lock during
// animation, input or NVS I/O. An unrelated profile change can safely coexist.
typedef struct {
    int64_t due;
    uint8_t initial,mode,previous;
    rgb_mode_t base[DD_EFFECTS],bank[DD_EFFECTS];
} dd_light_batch;

// The Off mode has no hue. Tag its H byte so old profiles with H=0 still
// load as before. Only nonzero, valid effect IDs are accepted as history.
static inline void dd_light_off(rgb_mode_t *v,unsigned previous)
{
    if(!v->mode && previous && dd_mode(previous))v->H=0xf0u|previous;
}
static inline void dd_light_begin(dd_light_batch *d,const dd_profile *p)
{
    d->initial=d->mode=p->led.mode;
    memcpy(d->base,p->effects,sizeof d->base);
    memcpy(d->bank,p->effects,sizeof d->bank);
    unsigned h=p->effects[RGB_MODE_OFF].H;
    unsigned last=h&15;
    d->previous=(h>>4)==15 && last && dd_mode(last) ? last : RGB_MODE_SPARKS;
    d->due=0;
}
static inline bool dd_light_matches(const dd_light_batch *d,const dd_profile *p)
{
    return d->initial==p->led.mode && !memcmp(d->base,p->effects,sizeof d->base);
}

static inline bool dd_light_step(dd_light_batch *d,uint16_t action,bool animated,int64_t now)
{
    // Cycle the public effects in the same order as the Lighting page.
    // Off is a separate toggle. Legacy Mapped and reserved slots are skipped.
    static const uint8_t order[]={
        RGB_MODE_SOLID,RGB_MODE_SPARKS,RGB_MODE_PROGRESSIVE,RGB_MODE_BREATHING,
        RGB_MODE_PULSATING,RGB_MODE_REACTIVE,RGB_MODE_RIPPLE,RGB_MODE_WAVE,
        RGB_MODE_HEATMAP,RGB_MODE_LAYER_COLOR,RGB_MODE_KEY_COLOR
    };
    rgb_mode_t *v=&d->bank[d->mode];
    if(action==DD_LIGHT_TOGGLE){
        if(d->mode){d->previous=d->mode;d->mode=RGB_MODE_OFF;}
        else d->mode=d->previous;
    }else if(action==DD_LIGHT_NEXT || action==DD_LIGHT_PREV){
        unsigned i=0,n=sizeof order/sizeof order[0];
        while(i<n && order[i]!=d->mode)i++;
        if(action==DD_LIGHT_NEXT)d->mode=order[i==n?0:(i+1)%n];
        else d->mode=order[(i+n-1)%n];
    }else if(!d->mode){
        return false;
    }else if(action==DD_LIGHT_BRIGHTER || action==DD_LIGHT_DIMMER){
        int b=v->brightness+(action==DD_LIGHT_BRIGHTER?5:-5);
        b=b<0?0:b>100?100:b;
        if(b==v->brightness)return false;
        v->brightness=b;
    }else if(animated && (action==DD_LIGHT_FASTER || action==DD_LIGHT_SLOWER)){
        // Smaller delay codes are faster. Thirteen ticks are about five percent.
        int speed=v->speed+(action==DD_LIGHT_FASTER?-13:13);
        speed=speed<1?1:speed>255?255:speed;
        if(speed==v->speed)return false;
        v->speed=speed;
    }else return false;
    d->due=now+600000;
    return true;
}
