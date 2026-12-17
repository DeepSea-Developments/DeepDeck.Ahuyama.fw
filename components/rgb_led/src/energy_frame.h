#pragma once
#include "energy_prefs.h"

// The RGB task is the sole owner. Overlay time is independent of animation
// phase, mode speed, and palette changes. Every repaint starts with a new base.
typedef struct {
    dd_energy_settings prefs;
    uint16_t remaining[16];
    int64_t active_us;
    uint8_t level;
} dd_energy_frame;

static inline unsigned dd_idle_level(const dd_energy_settings *v,int64_t idle_us)
{
    if(v->off_seconds && idle_us>=(int64_t)v->off_seconds*1000000)return 0;
    if(v->dim_seconds && idle_us>=(int64_t)v->dim_seconds*1000000)return v->dim_percent;
    return 100;
}

static inline bool dd_energy_step(dd_energy_frame *f,const dd_energy_settings *v,
    int64_t now,unsigned dt_ms,uint16_t hits,bool activity,bool enabled)
{
    bool changed=memcmp(&f->prefs,v,sizeof *v)!=0;
    if(changed || activity || hits)f->active_us=now;
    unsigned level=dd_idle_level(v,now-f->active_us);
    bool repaint=changed || f->level!=level;
    f->level=level;
    f->prefs=*v;
    for(unsigned i=0;i<16;i++){
        unsigned left=f->remaining[i];
        if(left)repaint=true; // Include the first unblended frame after decay.
        if(!enabled || !level || !v->highlight)left=0;
        else if(hits&(1u<<i)){
            left=v->fade_ms;
            repaint=true;
        }else{
            left=left>dt_ms?left-dt_ms:0;
            if(left>v->fade_ms)left=v->fade_ms;
        }
        f->remaining[i]=left;
    }
    return repaint;
}

static inline void dd_energy_overlay(const dd_energy_frame *f,unsigned index,
                                     uint32_t *r,uint32_t *g,uint32_t *b)
{
    unsigned weight=f->remaining[index];
    if(!weight)return;
    unsigned full=f->prefs.fade_ms, base=full-weight;
    *r=(*r*base+f->prefs.color[0]*weight+full/2)/full;
    *g=(*g*base+f->prefs.color[1]*weight+full/2)/full;
    *b=(*b*base+f->prefs.color[2]*weight+full/2)/full;
}
