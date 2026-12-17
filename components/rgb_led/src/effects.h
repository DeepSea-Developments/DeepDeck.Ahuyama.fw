#pragma once
// One phase accumulator per deck and one decay clock per key. All durations
// are elapsed milliseconds, independent of the LED refresh and Wi-Fi traffic.
typedef struct {
    uint32_t phase;
    uint16_t heat[16]; // volatile, no timestamps or keycodes retained
    uint16_t age[16]; // zero is idle, otherwise milliseconds since press + 1
} dd_animation;

static inline bool dd_animated(unsigned mode)
{
    return mode==RGB_MODE_SPARKS || mode==RGB_MODE_PROGRESSIVE ||
           mode==RGB_MODE_PULSATING || mode==RGB_MODE_BREATHING ||
           mode==RGB_MODE_REACTIVE || mode==RGB_MODE_RIPPLE ||
           mode==RGB_MODE_WAVE || mode==RGB_MODE_HEATMAP;
}
static inline void dd_advance(dd_animation *a,const rgb_mode_t *v,uint16_t hits,unsigned dt)
{
    // Smaller legacy speed values mean shorter periods. Never stop at 0%.
    unsigned period=800u+v->speed*28u;
    a->phase=(a->phase+(uint64_t)dt*360000u/period)%360000u;
    for(unsigned i=0;i<16;i++) {
        if (v->mode==RGB_MODE_HEATMAP) {
            unsigned cool=(uint64_t)dt*10000u/(2000+v->speed*100u);
            unsigned heat=a->heat[i]>cool ? a->heat[i]-cool : 0;
            if(hits & (1u<<i)) heat+=2400;
            a->heat[i]=heat>10000?10000:heat;
            continue;
        }
        if(hits & (1u<<i)) a->age[i]=1;
        else if(a->age[i]) {
            if(dt>=4000u-a->age[i]) a->age[i]=0;
            else a->age[i]+=dt;
        }
    }
}
// Smooth rise/fall with zero slope at the ends.
static inline unsigned dd_ease(unsigned x)
{
    return x*x*(3000u-2u*x)/1000000u;
}
static inline unsigned dd_envelope(const dd_animation *a,const rgb_mode_t *v,unsigned i)
{
    if (v->mode==RGB_MODE_BREATHING) {
        unsigned t=a->phase/180;
        return dd_ease(t<=1000?t:2000-t);
    }
    unsigned duration=220u+v->speed*6u;
    if (v->mode==RGB_MODE_RIPPLE) {
        // Euclidean distance in hundredths of a key pitch on the 4x4 grid.
        static const uint16_t distance[4][4]={{0,100,200,300},{100,141,224,316},
                                              {200,224,283,361},{300,316,361,424}};
        unsigned peak=0;
        for(unsigned k=0;k<16;k++) {
            if(!a->age[k])continue;
            unsigned dx=i%4>k%4?i%4-k%4:k%4-i%4;
            unsigned dy=i/4>k/4?i/4-k/4:k/4-i/4;
            unsigned radius=(a->age[k]-1u)*500u/duration;
            unsigned d=distance[dy][dx];
            if(radius<d || radius-d>=160)continue;
            unsigned level=dd_ease(1000-(radius-d)*1000/160);
            if(level>peak)peak=level;
        }
        return peak;
    }
    if (!a->age[i] || a->age[i]>duration) return 0;
    unsigned t=(a->age[i]-1u)*1000u/duration;
    if (v->mode==RGB_MODE_PULSATING) {
        // Two diminishing beats on each tap. Reactive has one continuous decay.
        return t<500 ? dd_ease(1000-2*t) : dd_ease(2000-2*t)/2;
    }
    return dd_ease(1000-t);
}
static inline void dd_pixel(const dd_animation *a,const rgb_mode_t *v,unsigned i,
                            uint32_t *r,uint32_t *g,uint32_t *b)
{
    if (v->mode==RGB_MODE_HEATMAP) {
        unsigned heat=a->heat[i];
        hsv2rgb(240-heat*240/10000,100,heat<2400?heat/24:100,r,g,b);
        return;
    }
    if (v->mode==RGB_MODE_WAVE) {
        hsv2rgb(a->phase/1000+(i/4+i%4)*45,v->S,100,r,g,b);
        return;
    }
    if(v->mode==RGB_MODE_SPARKS || v->mode==RGB_MODE_PROGRESSIVE) {
        unsigned hue=a->phase/1000;
        if(v->mode==RGB_MODE_SPARKS) hue+=i*360/16;
        hsv2rgb(hue,v->S,100,r,g,b);
        if(v->mode==RGB_MODE_SPARKS) {
            // Crossfade the three original moving bands instead of blanking the
            // strip between them. Their combined weight stays constant.
            unsigned t=(a->phase*6u/120u+3000u-(i%3)*1000u)%3000u;
            unsigned weight=t<1000?1000-t:(t>2000?t-2000:0);
            *r=*r*weight/1000; *g=*g*weight/1000; *b=*b*weight/1000;
        }
        return;
    }
    unsigned level=dd_envelope(a,v,i);
    *r=v->rgb[0]*level/1000;
    *g=v->rgb[1]*level/1000;
    *b=v->rgb[2]*level/1000;
}
